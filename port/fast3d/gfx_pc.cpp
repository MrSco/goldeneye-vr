#if (defined(ANDROID) && !defined(GEVR_MOBILE)) || defined(GEVR_PCVR)   /* the headset build: the Quest, PC VR */
#include "../vr/gevr_pause_menu.h"
#endif
#define NOMINMAX
// gfx_pc.cpp

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <cerrno>
#include <cassert>
#include <chrono>
#include <thread>
#include <cstdio>

#include <map>
#include <set>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <list>
#include <stack>
#include <string>
#include <iostream>
#include <memory>
#include <limits>
#include <algorithm>

#ifndef _LANGUAGE_C
#define _LANGUAGE_C
#endif
#include <PR/gbi.h>

#include "platform.h"

#include "gfx_pc.h"
#include "gevr_control.h"
#include "gevr_frame_timing.h"
#include "gevr_screen_fit.h"
#include "gfx_cc.h"
#include "gfx_window_manager_api.h"
#include "gfx_rendering_api.h"
#include "gfx_screen_config.h"

#include "../port/vr/vr_openxr.h"
#include "glad/glad.h"

#include <atomic>
#include <mutex>
extern "C" void gfx_opengl_set_mr_room_pass(int active);
extern "C" void gfx_opengl_set_painter_reach(float reach);   // GEVR_ZMODE_PAINTER's push
extern "C" void gfx_opengl_set_portal(int mode);   // a house breach's slice kept to its hole
extern "C" int gfx_opengl_env_depth_running(void);   // gfx_opengl.cpp: the house's room depth is on
#include <menuimage.h>

#include "../vr/vr_log.h"
#include "../vr/vr_screen.h"
extern "C" {
#include "ext_tex.h"
}
#include "gevr_texpack.h"
#include "gevr_texpack_preload.h"
#include "gevr_surface_probe.h"
#include "gevr_surface_math.h"
#include "gevr_static_mesh.h"
#include "gevr_mesh_visibility.h"
#include "gevr_interp.h"
#include "gevr_bean_room_state.h"
extern "C" int32_t g_GlobalTimer;
static bool s_beanNormalTex1, s_beanReflectDiffuse;
static const uint8_t *s_beanVertexTint;
static unsigned s_beanVertexTintStride;
static bool s_beanRoomFogLinear;
static bool s_beanAlphaCore;   /* GEVR_NODE_CORE: a soft cut-out's core (gfx_bean_node_state) */
static bool s_beanRoomFogRadial;   /* GEVR_ROOM_RADIAL: by the vertex's distance from the eye */
static uint8_t s_depthPullArmed, s_depthPullList, s_depthPull;   /* VR_DEPTH_PULL_NEXT, see gfx_sp_set_other_mode */
static const void *s_depthPullFirstPicture;
/* VR_PAINTER_ALLOW and VR_PAINTER_* (gevr_model.h): a first-person model is being drawn
 * (model.c subdraw), and its list is in a painter's section of this reach, in model units */
static bool s_painterAllowed;
static uint16_t s_painterReachUnits;
static float s_painterReachSet = -1.0f;
/* G_GEVR_BEAN_FADE: a fading chr's Bean draws (chrRenderProp's PropType 8). The
 * game's own lists fade through their render mode (modelApplyRenderModeType3:
 * env alpha, G_RM_AA_ZB_XLU_SURF2); Bean's set theirs, so the renderer applies
 * it: shade alpha scaled, blended without depth writes, on the CPU path. */
static uint8_t s_beanFadeAlpha = 255;
/* G_GEVR_BEAN_VIEW: the view being played's Bean fog and cull, as its player
 * saw them while the game built it (gevrBeanWorldViewMark); none before the
 * frame's first view, when they are read live */
static const struct gevrBeanViewState *s_beanView;
/* the frame's views' fog ends (clip w, -1 none), logged every 2 s with two or
 * more (split screen; test_bean_split_fog.py) */
static int s_beanViewCount;
static float s_beanViewEnds[4];
static uint64_t s_beanViewLogUs;
extern "C" int gevrBeanRoomFog(float line[2], uint8_t rgb[3]);   /* gevr_bean.h, included below */
static bool beanViewRoomFog(float line[2], uint8_t rgb[3]) {
    if (!s_beanView) return gevrBeanRoomFog(line, rgb) != 0;
    if (!s_beanView->fog) return false;
    line[0] = s_beanView->line[0]; line[1] = s_beanView->line[1];
    rgb[0] = s_beanView->rgb[0]; rgb[1] = s_beanView->rgb[1]; rgb[2] = s_beanView->rgb[2];
    return true;
}
extern "C" int gevrBeanWorldCullsBackFaces(void);
static bool beanViewCullsBackFaces(void) {
    return s_beanView ? s_beanView->cullOutside != 0 : gevrBeanWorldCullsBackFaces() != 0;
}
extern uint8_t gevrFadeDepthAlpha;   /* gfx_opengl.cpp: VR_FADE_DEPTH, the fading prop's fade */
extern int gevrDlSetId;              /* gfx_opengl.cpp: dynamic lights (#386), the view's staged set */
extern uint8_t gevrDlMask;           /* ... and the lights the room being drawn lets in */
/* G_GEVR_NODE_STATE: a Bean model list under the state the game set for the
 * node it replaces (DAB xblaMeshApplyNodeMode, xblaMeshSetSpanMode). ON while
 * the game asks; a list SAVEs that state at its start, APPLYs it per batch
 * (the node's combiner, its blender's first cycle) and restores it at END. */
static bool s_beanNodeOn, s_beanNodeSaved, s_beanNodePrimTouched;
static bool s_beanModelCull;   /* GEVR_NODE_CULL: a Bean prop with GoldenEye's camera inside it */
static bool s_beanBackPush;    /* GEVR_ROOM_BACKS: a level face's back, pushed away (DAB markFights()) */
/* GEVR_NODE_PASS: a prop's list split over GoldenEye's opaque and translucent
 * passes (1 its solid batches, 2 its XLU ones); the batches the pass leaves out
 * are skipped (s_beanPassSkip), their vertices and triangles both. */
static uint8_t s_beanPass;
static bool s_beanBatchXlu, s_beanPassSkip;
static uint64_t s_beanNodeCombine;
static uint32_t s_beanNodeMode, s_beanNodeFog, s_beanNodeLod;
static uint8_t s_beanNodePrimA;   // prim alpha before a cut-out batch zeroed it
static float s_beanRoomFogLine[2];
static unsigned s_beanPaintUploads, s_beanPaintHits;
extern "C" int gevrStatsPicture(const void *addr, const uint8_t **rgba, int *w, int *h);   // bondview2.c
extern "C" int gevrPhotoPicture(const void *addr, const uint8_t **rgba, int *w, int *h, uint32_t *version);   // gevr_photo.c
#include "gevr_bean.h"
#include "gevr_romlayout.h"
#include "gevr_oddjobhat.h"
extern "C" int VrCampaign; /* vr_settings: the launcher's campaign */

#include "../vr/vr_hub.h"

uintptr_t gfxFramebuffer;

#define ALIGN(x, a) (((x) + (a - 1)) & ~(a - 1))

#define SUPPORT_CHECK(x) assert(x)

// SCALE_M_N: upscale/downscale M-bit integer to N-bit
#define SCALE_5_8(VAL_) (((VAL_)*0xFF) / 0x1F)
#define SCALE_8_5(VAL_) ((((VAL_) + 4) * 0x1F) / 0xFF)
#define SCALE_4_8(VAL_) ((VAL_)*0x11)
#define SCALE_8_4(VAL_) ((VAL_) / 0x11)
#define SCALE_3_8(VAL_) ((VAL_)*0x24)
#define SCALE_8_3(VAL_) ((VAL_) / 0x24)

// SCREEN_WIDTH and SCREEN_HEIGHT are defined in the headerfile
#define HALF_SCREEN_WIDTH (SCREEN_WIDTH / 2.f)
#define HALF_SCREEN_HEIGHT (SCREEN_HEIGHT / 2.f)

#define RATIO_X (gfx_current_dimensions.width / (float)SCREEN_WIDTH)
#define RATIO_Y (gfx_current_dimensions.height / (float)SCREEN_HEIGHT)


#ifdef ANDROID
/* 64 suited the original glBufferData-per-draw path. With the persistent
 * vertex ring a batch is a memcpy, and every split is one more draw call.
 * 1024 as on the desktop: Bean's large material groups were split every 256
 * triangles. A full batch (1024 x 3 vertices x 32 floats, 384 KiB) still fits
 * one of the ring's 4 MiB segments (gfx_opengl.cpp gevr_pm_next_segment). */
#define MAX_BUFFERED 1024
#else
#define MAX_BUFFERED 1024
#endif

#define MAX_LIGHTS 4
#define MAX_VERTICES 128
#define MAX_VERTEX_COLORS 64

/*
 * GoldenEye: 1024 was full on a multiplayer stage (texcache log, 2026-10-02:
 * 1024 entries, every load an eviction, 30 to 60 a second). An evicted
 * texture drawn again shows the game's own image until the pack's goes in
 * at a later frame's start (gevr_texpack_frame), so with the HD pack the
 * walls kept flashing to the low-res originals (user). 4096 holds a
 * stage's working set; the GL textures are the cost (a 4x pack texture is
 * 64 KB to 1 MB each).
 */
#define TEXTURE_CACHE_MAX_SIZE 4096

#define C0(pos, width) ((cmd->words.w0 >> (pos)) & ((1U << width) - 1))
#define C1(pos, width) ((cmd->words.w1 >> (pos)) & ((1U << width) - 1))


// ============================================================================
// VR STEREO Global
// ============================================================================

extern "C" bool   vr_is_initialized();
bool   vr_begin_eye_render();
void   vr_end_eye_render();
float* vr_get_eye_proj_mtx(int eye);
void   vr_get_eye_view_offset(int eye, float* out_tx, float* out_ty, float* out_tz, float *out_tx_HUD);
bool vr_dl_is_pause_or_menu = false;
int VrIsPaused = 0;
static float s_vr_proj_col_major[16] = {};
extern "C" int vr_get_internal_render_width();
extern "C" int vr_get_internal_render_height();
extern "C" bool vr_end_frame_and_submit();
//static int s_debug_fb_shader = -1;
extern float vr_get_horizontal_fov_offset_ratio(int eye);
static float g_vr_internal_scale = 1.0f;
static unsigned gevr_head_hud_depth;

/*
 * Virtual screen (port/vr/vr_screen.h). While gevrVrScreenMode is set the
 * display list is rendered into a target of the game's own aspect and shown on
 * a world-locked quad, so the game keeps its N64 camera and the headset only
 * decides where the screen hangs. gevr_target_w/h is whichever target the
 * display list currently maps into: the screen target during that pass, the
 * eye buffers otherwise.
 */
int gevrVrScreenMode = 1;
static bool gevr_screen_pass = false;
extern "C" int VrFog;   // Graphics -> Fog: 1 Original (default), 0 Off (vr_settings)
/* A flat screen's spectator Diorama (docs/spectator.md) sees the arena from far off at
 * its own size: the level's fog, measured from that eye, would grey all of it. Fog Off
 * for those frames, the setting left alone (bondview2.c sets it each frame). */
static bool s_gevrFogSuppressed;
extern "C" void gfx_set_fog_suppressed(int on) { s_gevrFogSuppressed = on != 0; }
static inline bool gevr_fog_on(void) { return VrFog && !s_gevrFogSuppressed; }
/* The flat PC game (docs/pc-platforms.md): a window and no headset session.
 * PCVR (P2) answers false while its session runs. */
#ifdef GEVR_FLAT
static inline bool gevr_pc_flat(void) { return true; }
#else
static inline bool gevr_pc_flat(void) { return false; }
#endif
static uint32_t gevr_target_w = 0, gevr_target_h = 0;
static inline float gevr_target_width(void) { return gevr_target_w ? (float)gevr_target_w : (float)vr_get_internal_render_width(); }
static inline float gevr_target_height(void) { return gevr_target_h ? (float)gevr_target_h : (float)vr_get_internal_render_height(); }
extern bool gVrFlatPass; // gfx_opengl.cpp
bool is_weapon_hud = false;
/* inside VR_WEAPON_PANEL_CAPTURE: its rectangles (the wheel's text) span the target as its triangles do */
static bool s_gevrWeaponPanelCapture = false;
extern "C" void vr_get_eye_view_proj_gl(int eye, float outVP[16]);
extern "C" void gevrVrMarkEyesRendered(int stereo); // vr_openxr.cpp
void gfx_vr_hud_H_new_frame(void);                  // gfx_opengl.cpp
void gfx_opengl_draw_vignette(float strength, float blink);   // gfx_opengl.cpp
void gfx_opengl_draw_volumetric(int batchId);                 // gfx_opengl.cpp (issue #249)
extern "C" float gevrStereoVignette(void);          // bondview2.c
extern "C" float gevrTeleportBlink(void);           // gevr_teleport.c: the teleport's blink, 0..1
void gfx_vr_scope_record(bool on, bool invert_y);   // gfx_opengl.cpp (issue #40)
void gfx_vr_scope_only(int hand);                   // GUNRIGHT 0 / GUNLEFT 1, -1 ends
void gfx_vr_scope_skip(bool on);                    // the eyes' draws alone, not the scopes'
void gfx_vr_scope_render(void);
void gfx_vr_eye_record(bool on, const float* proj, bool invert_y, const float* presentation);
void gfx_vr_eye_hand(int ctrl);
bool gfx_vr_eye_replay_ready(void);
bool gfx_vr_eye_record_possible(const float* proj, bool invert_y);
void gfx_vr_eye_record_only(bool on);
void gfx_vr_eye_replay(const float* delta, const float* hand0, const float* hand1, const float* body);
extern "C" int gevrVrFrameDeferred(void);         // gevr_engine_shim.c: the early tick's frame not begun
extern "C" int gevrVrBeginDeferredFrame(void);    // ... begin it now; 1 if it did
extern "C" void vr_relocate_on_begin(void);       // vr_openxr.cpp: the replay corrects the early poses
extern "C" int vr_eye_multisampled(void);         // vr_openxr.cpp: the eye images are multisampled
extern "C" int gevrMvEmuActive;                   // gevr_mv_emu.cpp: multiview emulated (Vision Pro)
extern "C" int gevr_mv_emu_view_pass(int view);   // ... one eye at a time
static int gevr_vr_replay_frame(bool fresh);
#ifdef GEVR_FLAT
// a flat game's frames between game frames, on a screen faster than the game (#274)
void gfx_flat_record(bool on, const float* proj, bool invert_y, const float* presentation);   // gfx_opengl.cpp
extern "C" int flatHighRefreshWanted(void);                         // flat_window.cpp
extern "C" int flatRedrawFrame(void);                               // flat_headset.c
extern "C" void flatInterpFrameBegin(int keep);                     // flat_headset.c
extern "C" void gfx_opengl_staged_ring_want(bool want);               // gfx_opengl.cpp
extern "C" { int g_gevrFlatPresentRedraw; }                         // flat_render.cpp's test burst
extern "C" void flatLookDelta(float yaw, float pitch, float out[16]);
extern "C" int flatPresentationDelta(float out[16]);                // flat_headset.c
extern "C" int flatInterpViewMoves(int redraw, float out[8 * 16]);  // flat_headset.c: a views frame's camera moves
void gfx_flat_view_moves(const float* moves, unsigned mask);        // gfx_opengl.cpp
bool gfx_flat_view_mode(void);                                      // gfx_opengl.cpp
static bool gfx_flat_redraw_draw(const float* delta);
static uint32_t s_flatRedrawW, s_flatRedrawH;
#endif
extern "C" int gevrVrRedrawDelta(float out[16]);   // vr_openxr.cpp
extern "C" int gevrVrInterpClock(int64_t* now, int64_t* period, int64_t* latestPose);   // vr_openxr.cpp

/* A stereo game frame's picture begins: what moves on its own is shown on the head's
 * delayed timeline (gevr_interp.h), when the headset shows frames between ticks */
static void gevr_vr_interp_begin(void) {
    static int off = -1;   // GEVR_INTERP_OFF: only the head moves between ticks
    if (off < 0) off = getenv("GEVR_INTERP_OFF") != NULL;
    int64_t now = 0, period = 0, pose = 0;
    const bool clock = gevrVrInterpClock(&now, &period, &pose) != 0;
    if (clock && pose) gevrInterpAlignLatest(pose);
    // the game frame before this one: how many of its slots paired (read before the reset)
    static unsigned frames, slots, matched;
    unsigned s = 0, m = 0, moving = 0;
    gevrInterpStats(&s, &m, &moving);
    slots += s;
    matched += m;
    const bool on = clock && !off && period < GEVR_INTERP_TICK_NS * 95 / 100;
    static int was = -1;
    if ((int)on != was) {   // the headset's rate decides: 72 Hz and up draw between ticks
        was = on;
        sysLogPrintf(LOG_NOTE, "interp: VR frames between ticks %s (display period %.2f ms)",
                     on ? "on" : "off", (double)period / 1e6);
    }
    if (++frames >= 1800) {   // every 30 s of game frames
        sysLogPrintf(LOG_NOTE, "interp: VR %u slots a frame, %.1f%% paired", slots / frames,
                     slots ? 100.0 * matched / slots : 0.0);
        frames = slots = matched = 0;
    }
    gevrInterpFrameBegin(now, period, on);
}
extern "C" int gevrVrRedrawHandDelta(int hand, float out[16]);
extern "C" int gevrVrRedrawBodyDelta(float out[16]);
extern "C" int vr_spacewarp_begin(void);            // vr_openxr.cpp: SpaceWarp's images bound, or 0
extern "C" void vr_spacewarp_end(void);
extern "C" int gevrVrMotionPrevDelta(float out[16]);
extern "C" int gevrVrMotionPrevHandDelta(int hand, float out[16]);
extern "C" void gevrVrMotionRemember(void);
extern float vr_world_scale;                         // vr_openxr.cpp: game units per metre
void gfx_vr_motion_pass(const float* const cur[4], const float* const prev[4], bool havePrev, float unitsPerMetre);
void gfx_vr_motion_forget(void);
extern "C" void gevrVrMarkRedrawn(void);
extern "C" float g_viProjectionMatrixF[4][4];     // fr.c: the game's projection
extern "C" int VrShowStats;                       // vr_input.cpp: the stats readout is on
static float s_gevrLastVignette;                  // the eye pass's, for its redraws
#include "gevr_locomotion.h"
static bool s_gevrPresentationOn;
static float s_gevrPresentationDelta[16];
static int s_gevrPresentationHand = -1;
int VrPauseHub = false;

// --- VR: culling has to account for the per-eye clip-space shear -------------
//
// Vertices are transformed on the CPU with the game's projection, which is a
// single symmetric frustum built from the mean of the two eyes' tangent extents.
// The multiview vertex shader then shears clip space per eye:
//
//     x' = x - ex - ey * w        ex = IPD offset, ey = horizontal lens asymmetry
//     y' = y - ew * w             ew = vertical lens asymmetry
//
// So the frustum the CPU culls against matches neither eye. Two tests below are
// corrected with the values the shader itself is given, rather than a guess.
// All of these stay zero outside VR, where the corrections reduce to identities.

// Trivial reject: how far beyond the unsheared frustum a vertex may sit and
// still be visible to one of the eyes. The constant term is the IPD offset; the
// w-scaled term covers the lens asymmetry and the HUD branch's own shear.
static float vr_clip_margin_x_const = 0.0f;
static float vr_clip_margin_x_w = 0.0f;
static float vr_clip_margin_y_w = 0.0f;

// Backface winding: only ex survives the differencing of the cross product (ey
// and ew are constant per vertex and cancel), so this is all the cull test needs.
static float vr_cull_eye_dx[2] = { 0.0f, 0.0f };
static bool vr_cull_stereo = false;

static void vr_set_cull_offsets(const float offsets[8]) {
    // Layout per eye, from gfx_opengl_set_eye_offsets: { ipd, asym_x, hud, asym_y }.
    const float exL = offsets[0], eyL = offsets[1], ezL = offsets[2], ewL = offsets[3];
    const float exR = offsets[4], eyR = offsets[5], ezR = offsets[6], ewR = offsets[7];

    vr_clip_margin_x_const = std::max(std::fabs(exL), std::fabs(exR));
    vr_clip_margin_x_w = std::max(std::max(std::fabs(eyL), std::fabs(eyR)),
                                  std::max(std::fabs(ezL), std::fabs(ezR)));
    vr_clip_margin_y_w = std::max(std::fabs(ewL), std::fabs(ewR));

    vr_cull_eye_dx[0] = exL;
    vr_cull_eye_dx[1] = exR;
    vr_cull_stereo = (exL != exR);

    // The margins are only as good as the asymmetry the runtime reports, and that
    // differs per headset. Log them once so they can be read back rather than
    // assumed.
    static bool logged = false;
    if (!logged) {
        logged = true;
        vr_log("VR cull offsets: L ipd=%.4f asym_x=%.4f hud=%.4f asym_y=%.4f", exL, eyL, ezL, ewL);
        vr_log("VR cull offsets: R ipd=%.4f asym_x=%.4f hud=%.4f asym_y=%.4f", exR, eyR, ezR, ewR);
        vr_log("VR clip margins: x_const=%.4f x_w=%.4f y_w=%.4f",
               vr_clip_margin_x_const, vr_clip_margin_x_w, vr_clip_margin_y_w);
    }
}

//------------------------------------------------------------------------------

struct RGBA {
    uint8_t r, g, b, a;
};

struct NormalColor {
    union {
        struct { uint8_t r, g, b, a; };
        struct { int8_t x, y, z, w; };
    };
};

struct LoadedVertex {
    float x, y, z, w;
    float u, v;
    struct RGBA color;
    float fog;   // 0..255; Bean's linear fog on the flat screen may run past either end (the fragment clamps)
    uint8_t clip_rej;
    float normal_uv[2];
    uint16_t slot;   // what moves on its own that it belongs to (gevr_interp.h), 0 nothing
};

static struct {
    TextureCacheMap map;
    std::list<TextureCacheMapIter> lru;
    std::vector<uint32_t> free_texture_ids;
} gfx_texture_cache;

struct ColorCombiner {
    uint64_t shader_id0;
    uint32_t shader_id1;
    bool used_textures[2];
    struct ShaderProgram* prg[16];
    uint8_t shader_input_mapping[2][7];
};

static std::map<ColorCombinerKey, struct ColorCombiner> color_combiner_pool;
static std::map<ColorCombinerKey, struct ColorCombiner>::iterator prev_combiner = color_combiner_pool.end();

static uint8_t* tex_upload_buffer = nullptr;

static struct RSP {
    float modelview_matrix_stack[11][4][4];
    bool  modelview_hidden_stack[11]; //VR
    uint8_t modelview_matrix_stack_size;

    float MP_matrix[4][4];
    float P_matrix[4][4];

    Light_t lookat[2];
    bool lookat_enabled;

    Light_t current_lights[MAX_LIGHTS + 1];
    float current_lights_coeffs[MAX_LIGHTS][3];
    float current_lookat_coeffs[2][3]; // lookat_x, lookat_y
    uint8_t current_num_lights;        // includes ambient light
    bool lights_changed;

    uint32_t geometry_mode;
    int16_t fog_mul, fog_offset;

    uint32_t extra_geometry_mode;

    uint32_t aspect_mode;
    float aspect_ofs;
    float aspect_scale;

    struct {
        // U0.16
        uint16_t s, t;
    } texture_scaling_factor;

    struct LoadedVertex loaded_vertices[MAX_VERTICES + 4];

    const struct NormalColor *vertex_colors; //[MAX_VERTEX_COLORS];
} rsp;

struct RawTexMetadata {
    uint16_t width, height;
    float h_byte_scale = 1, v_pixel_scale = 1;
};

struct LoadedTexture {
    const uint8_t* addr;
    uint32_t orig_size_bytes;
    uint32_t full_size_bytes; // full_image_line_size_bytes * height
    uint32_t size_bytes; // line_size_bytes * height
    uint32_t full_image_line_size_bytes;
    uint32_t line_size_bytes;
    uint32_t tex_flags;
    bool loaded_by_tile = false;
    bool tmem_swizzled = false; /* loaded with dxt 0: odd rows are already in TMEM's word-swapped layout */
    uint8_t src_fmt = 0xFF;     /* gepc-ref D229: G_IM_FMT_* of the load that last wrote this slot */
	uint32_t width;
	uint32_t height;
	uint64_t ext_key;
	uint8_t type;
	uint16_t id;
	uint16_t id_mask;
	uint32_t texnum;
    struct RawTexMetadata raw_tex_metadata;
    /* issue #25: where the load came from, for the texture-pack checksum */
    uint8_t load_type = 0;                /* 1 LOADBLOCK, 2 LOADTILE */
    const uint8_t* img_addr = nullptr;    /* SETTEXTUREIMAGE's address */
    uint32_t img_width = 0;               /* its width in texels (LOADTILE) */
    uint8_t img_siz = 0;
    uint16_t load_uls = 0, load_ult = 0;  /* LOADTILE's corner and size, in texels */
    uint16_t load_w = 0, load_h = 0;
    uint8_t load_masks = 0, load_maskt = 0;
    uint32_t dxt = 0;                     /* LOADBLOCK */
};

static struct RDP {
    uint16_t palette[256];
    const uint8_t* palette_addrs[2];
    uint32_t palette_fmt;
    uint32_t palette_hash;
    struct {
        const uint8_t* addr;
        uint8_t fmt; /* gepc-ref D229 */
        uint8_t siz;
        uint32_t width;
        uint32_t tex_flags;
		uint8_t type;
		uint16_t id;
		uint16_t id_mask;
		uint32_t texnum;
        struct RawTexMetadata raw_tex_metadata;
    } texture_to_load;
    struct {
        uint8_t fmt;
        uint8_t siz;
        uint8_t cms, cmt;
        uint8_t shifts, shiftt;
        uint16_t uls, ult, lrs, lrt; // U10.2
        uint16_t width, height;      // in texels
        bool from_block;             // width/height resized to the loaded block (import_texture)
        uint16_t clamp_w, clamp_h;   // the window a padded block clamps at, 0 if none (import_texture)
        uint16_t tmem;               // 0-511, in 64-bit word units
        uint32_t line_size_bytes;
        uint8_t palette;
        /* issue #25: as SETTILE gave them, for the texture-pack checksum */
        uint8_t masks, maskt;
        uint8_t orig_fmt, orig_siz, orig_cms, orig_cmt;
    } texture_tile[8];
    LoadedTexture loaded_texture[512]; // for each tmem location
    bool textures_changed[2];

    uint8_t first_tile_index;
    uint8_t tex_min_lod;
    uint8_t tex_max_lod;

    uint32_t other_mode_l, other_mode_h;
    uint64_t combine_mode;
    bool grayscale;
    bool tex_lod;
    bool tex_detail;

    uint8_t prim_lod_fraction;
    struct RGBA env_color, prim_color, fog_color, fill_color, grayscale_color;
    struct XYWidthHeight viewport, scissor;
    bool viewport_or_scissor_changed;
    void* z_buf_address;
    void* color_image_address;

    int16_t subpixel_ofs_x;
    int16_t subpixel_ofs_y;
} rdp;

#ifdef GEVR
/*
 * The Apple Watch's 3D items (docs/apple-watch.md, gevr_companion_game.c
 * gevrCompanionModelDraw): a model drawn between the tags 0x5743SSII (begin:
 * serial SS, item II) and 0x57440000 (end) is recorded, not drawn - its
 * triangles as the RSP leaves them (positions in the capture's own view
 * space, the shade colour with the game's lighting in it, the UVs normalised
 * as gfx_sp_tri1 does) and each texture decoded natively. The RSP and RDP
 * state is put back at the end, so the frame goes on as if the model were
 * never there. A replay of the same serial (an interpolated frame) records
 * nothing again but still draws nothing.
 */
struct GevrCapTex { uint32_t hash; uint16_t w, h; uint8_t flags; std::vector<uint8_t> rgba; };
struct GevrCapVert { float x, y, z, u, v; uint8_t c[4]; int16_t tex; uint8_t ch; };
static bool s_gevrCapture;          // between the tags: nothing is drawn
static bool s_gevrCapRecord;        // ... and this serial is new: record it
static bool s_gevrCapDecode;        // a capture's texture decode: uploads come here instead
static int s_gevrCapSerial = -1, s_gevrCapItem;
static bool s_gevrCapIcon;          // an ammo icon's, a picture's, a portrait's or a font's capture: its textured rectangles
static int s_gevrCapKind;           // the ask's kind (gevr_companion.h GEVR_COMP_ASK_*): the begin tag's
static uint8_t s_gevrCapChar;       // a font's capture: the glyph drawn next (tag 0x5748)
static bool s_gevrCapWait;          // ... whose pack picture is still decoding: nothing sent, the watch asks again
static int s_gevrCapTexNow = -1;    // the texture the decode just gave
static uint8_t s_gevrCapTexFlags;
static std::vector<GevrCapTex> s_gevrCapTex;
static std::vector<GevrCapVert> s_gevrCapVerts;
static struct RSP s_gevrCapRsp;
static struct RDP s_gevrCapRdp;
static float s_gevrCapDecalZ;      // gfx_decal_proj_z: the model's own P may set it
#define GEVR_CAP_MAX_VERTS (3 * 6000)
#define GEVR_CAP_MAX_TEXTURES 32
#define GEVR_CAP_TEX_SIDE 64        // bigger pictures are shrunk to this on their longer side

static void gevr_capture_texture(const uint8_t *rgba, uint32_t w, uint32_t h) {
    s_gevrCapTexNow = -1;
    if (rgba == nullptr || w == 0 || h == 0) return;
    // a picture's or a font's keeps more (up to the format's 255); the box under each texel averaged
    // (a portrait's four parts to 128: the HD pack's would not fit GEVR_COMP_MODEL_MAX)
    const uint32_t side = s_gevrCapKind == 3 ? 128u : s_gevrCapIcon ? 255u : (uint32_t)GEVR_CAP_TEX_SIDE;
    uint32_t step = 1;
    while (w / step > side || h / step > side) step++;
    const uint32_t ow = std::max(1u, w / step), oh = std::max(1u, h / step);
    std::vector<uint8_t> px((size_t)ow * oh * 4);
    for (uint32_t y = 0; y < oh; y++)
        for (uint32_t x = 0; x < ow; x++) {
            if (!s_gevrCapIcon || step == 1) {
                memcpy(&px[((size_t)y * ow + x) * 4], rgba + ((size_t)(y * step) * w + x * step) * 4, 4);
                continue;
            }
            uint32_t sum[4] = { 0, 0, 0, 0 };
            for (uint32_t by = 0; by < step; by++)
                for (uint32_t bx = 0; bx < step; bx++) {
                    const uint8_t *p = rgba + ((size_t)(y * step + by) * w + x * step + bx) * 4;
                    for (int k = 0; k < 4; k++) sum[k] += p[k];
                }
            for (int k = 0; k < 4; k++) px[((size_t)y * ow + x) * 4 + k] = (uint8_t)(sum[k] / (step * step));
        }
    uint32_t hash = 2166136261u ^ (ow << 16) ^ oh ^ ((uint32_t)s_gevrCapTexFlags << 24);
    for (uint8_t b : px) hash = (hash ^ b) * 16777619u;
    for (size_t i = 0; i < s_gevrCapTex.size(); i++) {
        if (s_gevrCapTex[i].hash == hash) { s_gevrCapTexNow = (int)i; return; }
    }
    if (s_gevrCapTex.size() >= (s_gevrCapKind == 2 ? 128u : (size_t)GEVR_CAP_MAX_TEXTURES)) return;   // a font: a glyph each
    s_gevrCapTex.push_back({ hash, (uint16_t)ow, (uint16_t)oh, s_gevrCapTexFlags, std::move(px) });
    s_gevrCapTexNow = (int)s_gevrCapTex.size() - 1;
}
#define GEVR_UPLOAD(px, w, h) do { if (s_gevrCapDecode) gevr_capture_texture((px), (w), (h)); \
                                   else gfx_rapi->upload_texture((px), (w), (h)); } while (0)
#define GEVR_UPLOAD_HD(px, w, h) do { if (s_gevrCapDecode) gevr_capture_texture((px), (w), (h)); \
                                      else gfx_rapi->upload_texture_hd((px), (w), (h)); } while (0)
#else
#define GEVR_UPLOAD(px, w, h) gfx_rapi->upload_texture((px), (w), (h))
#define GEVR_UPLOAD_HD(px, w, h) gfx_rapi->upload_texture_hd((px), (w), (h))
#endif

static struct RenderingState {
    uint16_t depth_mode;   /* gfx_sp_tri1: with zmode >> 6, its pull level too */
    bool alpha_blend;
    bool modulate;
    struct XYWidthHeight viewport, scissor;
    struct ShaderProgram* shader_program;
    TextureCacheNode* textures[SHADER_MAX_TEXTURES];
} rendering_state;

struct GfxDimensions gfx_current_window_dimensions;
int32_t gfx_current_window_position_x;
int32_t gfx_current_window_position_y;
struct GfxDimensions gfx_current_dimensions;
static struct GfxDimensions gfx_prev_dimensions;
struct XYWidthHeight gfx_current_game_window_viewport;
struct XYWidthHeight gfx_current_native_viewport;
float gfx_current_native_aspect = 4.f / 3.f;
bool gfx_framebuffers_enabled = true;
bool gfx_detail_textures_enabled = true;
bool gfx_external_textures_enabled = false;

bool game_renders_to_framebuffer;
int game_framebuffer;
int game_framebuffer_msaa_resolved;

uint32_t gfx_msaa_level = 1;

static bool dropped_frame;

/* First four envmap vertex batches and eight material draws in a sampled
 * frame (5 Hz). The limit keeps capture from flooding the game log. */
static bool s_surfaceSampleFrame;
static unsigned s_surfaceVertexBatches, s_surfaceDraws;
static uint64_t s_surfaceSampleUs;

static float buf_vbo[MAX_BUFFERED * (32 * 3)]; // 3 vertices in a triangle and 32 floats per vtx
static size_t buf_vbo_len;
static size_t buf_vbo_num_tris;
// frames between game ticks (gevr_interp_matrix): the current modelview's slot,
// each stack level's, and each buffered vertex's
static uint16_t s_interpSlot;
static uint16_t s_interpSlotStack[11];
static uint16_t s_interpBufSlot[MAX_BUFFERED * 3];
static bool s_interpBufAny;
extern "C" void gfx_opengl_interp_batch(const uint16_t* slots);   // gfx_opengl.cpp
extern "C" void gfx_opengl_interp_mesh_slot(uint16_t slot, int skin);
static int s_interpSkin;   // the skinned mesh being drawn: 1 + its bones' entry (gevrInterpSkin)

static struct GfxWindowManagerAPI* gfx_wapi;
static struct GfxRenderingAPI* gfx_rapi;

static uintptr_t segmentPointers[16];

struct FBInfo {
    uint32_t orig_width, orig_height;
    uint32_t applied_width, applied_height;
    bool upscale, autoresize;
};

static bool fbActive = 0;
static std::map<int, FBInfo>::iterator active_fb;
static std::map<int, FBInfo> framebuffers;

static constexpr float clampf(const float x, const float min, const float max) {
    return (x < min) ? min : (x > max) ? max : x;
}

/* the stats readout's per-frame draw count (port/src/gevr_engine_shim.c gevrPerf*) */
extern "C" { uint32_t gevr_perf_draws, gevr_perf_tris; }
/* Show stats, beside those: vertices loaded, triangles submitted, those the
 * clip test rejected, those drawn from rooms' own lists (bg.c VR_ROOM_DL_*),
 * and eye passes drawn with the presentation camera, of all eye passes. */
extern "C" { uint32_t gevr_perf_verts, gevr_perf_tri_calls, gevr_perf_clipped, gevr_perf_room_tris,
                      gevr_perf_present_passes, gevr_perf_passes; }
extern bool gevrRoomDl;   // gfx_opengl.cpp: inside a room's own display list
static uint32_t g_gevrTrisThisFrame, g_gevrFlushesThisFrame; /* PORT probe: per-frame draw statistic, logged once a second from gfx_run */
/* Why each batch was drawn, counted only during an opt-in profiling trace
 * (tools/perf): every state change that flushes splits the batch into one
 * more draw call, and draw calls dominate the Quest's CPU frame time. */
enum { GEVR_FLUSH_OTHER, GEVR_FLUSH_TEXTURE, GEVR_FLUSH_TEXTURE_NEW, GEVR_FLUSH_COMBINER, GEVR_FLUSH_DEPTH,
       GEVR_FLUSH_VIEWPORT, GEVR_FLUSH_SCISSOR, GEVR_FLUSH_SAMPLER, GEVR_FLUSH_SHADER, GEVR_FLUSH_ALPHA,
       GEVR_FLUSH_FULL, GEVR_FLUSH_ROOM, GEVR_FLUSH_CAUSES };
static unsigned s_gevrFlushCause;
static uint32_t s_gevrFlushDraws[GEVR_FLUSH_CAUSES], s_gevrFlushTris[GEVR_FLUSH_CAUSES];
#define GEVR_FLUSH_BECAUSE(cause) do { s_gevrFlushCause = (cause); gfx_flush(); } while (0)
void gfx_flush(void) {
    g_gevrTrisThisFrame += buf_vbo_num_tris;
    g_gevrFlushesThisFrame++;
    gevr_perf_tris += buf_vbo_num_tris;
    const unsigned cause = s_gevrFlushCause;
    s_gevrFlushCause = GEVR_FLUSH_OTHER;
    if (buf_vbo_len > 0) {
        if (gevrFrameTimingTracing()) {
            s_gevrFlushDraws[cause]++;
            s_gevrFlushTris[cause] += buf_vbo_num_tris;
        }
        gevr_perf_draws++;
        gfx_opengl_interp_batch(s_interpBufAny ? s_interpBufSlot : nullptr);
        gfx_rapi->draw_triangles(buf_vbo, buf_vbo_len, buf_vbo_num_tris);
        gfx_opengl_interp_batch(nullptr);
        s_interpBufAny = false;
        buf_vbo_len = 0;
        buf_vbo_num_tris = 0;
    }
}



#ifdef GEVR
/*
 * The shaders this install has needed (#269), like a driver's shader cache:
 * each combiner the game first draws with is compiled on the spot, a stall of
 * a frame (15 at a level's first frame on a PC, more as new effects appear),
 * so their ids are kept in a list beside the game and compiled again behind
 * the boot's loading screen (gfx_prewarm_shaders, main.c). A list that is
 * missing or cut short only means those are compiled when first drawn again.
 */
extern "C" const char *fsFullPath(const char *relPath);   /* fs.c */
/* in the save folder ($S): the PC's beside the game, Apple's Caches, the Quest's files */
static const char *gevr_shader_list(void) {
    static char path[512];
    if (!path[0]) {
#ifdef GEVR_FLAT
        snprintf(path, sizeof(path), "%s", fsFullPath("$S/gevr_shaders_flat.txt"));
#else
        snprintf(path, sizeof(path), "%s", fsFullPath("$S/gevr_shaders_vr.txt"));
#endif
    }
    return path;
}
static std::set<std::pair<uint64_t, uint32_t>> s_shadersKnown;
static bool s_shadersKnownRead;

static void gevr_shaders_read(void) {
    if (s_shadersKnownRead) return;
    s_shadersKnownRead = true;
    FILE *f = fopen(gevr_shader_list(), "r");
    if (!f) return;
    unsigned long long id0;
    unsigned int id1;
    while (fscanf(f, "%llx %x", &id0, &id1) == 2) s_shadersKnown.insert(std::make_pair((uint64_t)id0, (uint32_t)id1));
    fclose(f);
}

extern "C" int gevrFileReplace(const char *from, const char *to);   /* gevr_fsreplace.c */
extern "C" void gevrSaveSoon(const char *path, const void *data, size_t n, void (*write)(const char *path, const void *data, size_t n));

static void gevr_shaders_write(const char *path, const void *data, size_t n) {
    const std::string tmp = std::string(path) + ".tmp";
    FILE *f = fopen(tmp.c_str(), "w");
    if (!f) return;
    const bool whole = fwrite(data, 1, n, f) == n;
    if (fclose(f) != 0 || !whole || !gevrFileReplace(tmp.c_str(), path)) remove(tmp.c_str());   /* the old list stays */
}

static void gevr_shader_note(uint64_t id0, uint32_t id1) {
    gevr_shaders_read();
    if (!s_shadersKnown.insert(std::make_pair(id0, id1)).second) return;
    /* the list again, by the save thread (vr_settings.cpp): this is the middle of a frame */
    std::string text;
    char line[32];
    for (const auto &id : s_shadersKnown) {
        snprintf(line, sizeof(line), "%016llx %08x\n", (unsigned long long)id.first, (unsigned int)id.second);
        text += line;
    }
    gevrSaveSoon(gevr_shader_list(), text.data(), text.size(), gevr_shaders_write);
}

extern "C" void gevrLoadingProgress(float progress);   /* port/vr/gevr_loading.cpp */

/* Every shader the list names that is not compiled yet; the number compiled */
extern "C" int gfx_prewarm_shaders(void) {
    gevr_shaders_read();
    const size_t total = s_shadersKnown.size();
    size_t i = 0;
    int made = 0;
    for (const auto &id : s_shadersKnown) {
        if (!gfx_rapi->lookup_shader(id.first, id.second)) {
            gfx_rapi->unload_shader(rendering_state.shader_program);
            rendering_state.shader_program = gfx_rapi->create_and_load_new_shader(id.first, id.second);
            made++;
        }
        gevrLoadingProgress(0.6f + 0.25f * (float)++i / (float)(total ? total : 1));
    }
    return made;
}
#endif

static struct ShaderProgram* gfx_lookup_or_create_shader_program(uint64_t shader_id0, uint32_t shader_id1) {
    struct ShaderProgram* prg = gfx_rapi->lookup_shader(shader_id0, shader_id1);
    if (prg == NULL) {
        gfx_rapi->unload_shader(rendering_state.shader_program);
        prg = gfx_rapi->create_and_load_new_shader(shader_id0, shader_id1);

        rendering_state.shader_program = prg;
#ifdef GEVR
        gevr_shader_note(shader_id0, shader_id1);
#endif
    }
    return prg;
}

static const char* ccmux_to_string(uint32_t ccmux) {
    static const char* const tbl[] = {
            "G_CCMUX_COMBINED",
            "G_CCMUX_TEXEL0",
            "G_CCMUX_TEXEL1",
            "G_CCMUX_PRIMITIVE",
            "G_CCMUX_SHADE",
            "G_CCMUX_ENVIRONMENT",
            "G_CCMUX_1",
            "G_CCMUX_COMBINED_ALPHA",
            "G_CCMUX_TEXEL0_ALPHA",
            "G_CCMUX_TEXEL1_ALPHA",
            "G_CCMUX_PRIMITIVE_ALPHA",
            "G_CCMUX_SHADE_ALPHA",
            "G_CCMUX_ENV_ALPHA",
            "G_CCMUX_LOD_FRACTION",
            "G_CCMUX_PRIM_LOD_FRAC",
            "G_CCMUX_K5",
    };
    if (ccmux > 15) {
        return "G_CCMUX_0";

    } else {
        return tbl[ccmux];
    }
}

static const char* acmux_to_string(uint32_t acmux) {
    static const char* const tbl[] = {
            "G_ACMUX_COMBINED or G_ACMUX_LOD_FRACTION",
            "G_ACMUX_TEXEL0",
            "G_ACMUX_TEXEL1",
            "G_ACMUX_PRIMITIVE",
            "G_ACMUX_SHADE",
            "G_ACMUX_ENVIRONMENT",
            "G_ACMUX_1 or G_ACMUX_PRIM_LOD_FRAC",
            "G_ACMUX_0",
    };
    return tbl[acmux];
}

static void gfx_generate_cc(struct ColorCombiner* comb, const ColorCombinerKey& key) {
    bool is_2cyc = (key.options & (uint64_t)SHADER_OPT_2CYC) != 0;

    uint8_t c[2][2][4] = { { { 0 } } };
    uint64_t shader_id0 = 0;
    uint32_t shader_id1 = key.options;
    uint8_t shader_input_mapping[2][7] = { { 0 } };
    bool used_textures[2] = { false, false };
    for (int i = 0; i < 2 && (i == 0 || is_2cyc); i++) {
        uint32_t rgb_a = (key.combine_mode >> (i * 28)) & 0xf;
        uint32_t rgb_b = (key.combine_mode >> (i * 28 + 4)) & 0xf;
        uint32_t rgb_c = (key.combine_mode >> (i * 28 + 8)) & 0x1f;
        uint32_t rgb_d = (key.combine_mode >> (i * 28 + 13)) & 7;
        uint32_t alpha_a = (key.combine_mode >> (i * 28 + 16)) & 7;
        uint32_t alpha_b = (key.combine_mode >> (i * 28 + 16 + 3)) & 7;
        uint32_t alpha_c = (key.combine_mode >> (i * 28 + 16 + 6)) & 7;
        uint32_t alpha_d = (key.combine_mode >> (i * 28 + 16 + 9)) & 7;

        if (rgb_a >= 8) {
            rgb_a = G_CCMUX_0;
        }
        if (rgb_b >= 8) {
            rgb_b = G_CCMUX_0;
        }
        if (rgb_c >= 16) {
            rgb_c = G_CCMUX_0;
        }
        if (rgb_d == 7) {
            rgb_d = G_CCMUX_0;
        }

        if (rgb_a == rgb_b || rgb_c == G_CCMUX_0) {
            // Normalize
            rgb_a = G_CCMUX_0;
            rgb_b = G_CCMUX_0;
            rgb_c = G_CCMUX_0;
        }
        if (alpha_a == alpha_b || alpha_c == G_ACMUX_0) {
            // Normalize
            alpha_a = G_ACMUX_0;
            alpha_b = G_ACMUX_0;
            alpha_c = G_ACMUX_0;
        }
        if (i == 1) {
            if (rgb_a != G_CCMUX_COMBINED && rgb_b != G_CCMUX_COMBINED && rgb_c != G_CCMUX_COMBINED &&
                rgb_d != G_CCMUX_COMBINED) {
                // First cycle RGB not used, so clear it away
                c[0][0][0] = c[0][0][1] = c[0][0][2] = c[0][0][3] = G_CCMUX_0;
            }
            if (rgb_c != G_CCMUX_COMBINED_ALPHA && alpha_a != G_ACMUX_COMBINED && alpha_b != G_ACMUX_COMBINED &&
                alpha_d != G_ACMUX_COMBINED) {
                // First cycle ALPHA not used, so clear it away
                c[0][1][0] = c[0][1][1] = c[0][1][2] = c[0][1][3] = G_ACMUX_0;
            }
        }

        c[i][0][0] = rgb_a;
        c[i][0][1] = rgb_b;
        c[i][0][2] = rgb_c;
        c[i][0][3] = rgb_d;
        c[i][1][0] = alpha_a;
        c[i][1][1] = alpha_b;
        c[i][1][2] = alpha_c;
        c[i][1][3] = alpha_d;
    }
    if (!is_2cyc) {
        for (int i = 0; i < 2; i++) {
            for (int k = 0; k < 4; k++) {
                c[1][i][k] = i == 0 ? G_CCMUX_0 : G_ACMUX_0;
            }
        }
    }
    {
        uint8_t input_number[32] = { 0 };
        int next_input_number = SHADER_INPUT_1;
        for (int i = 0; i < 2 && (i == 0 || is_2cyc); i++) {
            for (int j = 0; j < 4; j++) {
                uint32_t val = 0;
                switch (c[i][0][j]) {
                    case G_CCMUX_0:
                        val = SHADER_0;
                        break;
                    case G_CCMUX_1:
                        val = SHADER_1;
                        break;
                    case G_CCMUX_TEXEL0:
                        val = SHADER_TEXEL0;
                        used_textures[0] = true;
                        break;
                    case G_CCMUX_TEXEL1:
                        val = SHADER_TEXEL1;
                        used_textures[1] = true;
                        break;
                    case G_CCMUX_TEXEL0_ALPHA:
                        val = SHADER_TEXEL0A;
                        used_textures[0] = true;
                        break;
                    case G_CCMUX_TEXEL1_ALPHA:
                        val = SHADER_TEXEL1A;
                        used_textures[1] = true;
                        break;
                    case G_CCMUX_NOISE:
                        val = SHADER_NOISE;
                        break;
                    case G_CCMUX_PRIMITIVE:
                    case G_CCMUX_PRIMITIVE_ALPHA:
                    case G_CCMUX_PRIM_LOD_FRAC:
                    case G_CCMUX_SHADE:
                    case G_CCMUX_SHADE_ALPHA:
                    case G_CCMUX_ENVIRONMENT:
                    case G_CCMUX_ENV_ALPHA:
                    case G_CCMUX_LOD_FRACTION:
                        if (input_number[c[i][0][j]] == 0) {
                            shader_input_mapping[0][next_input_number - 1] = c[i][0][j];
                            input_number[c[i][0][j]] = next_input_number++;
                        }
                        val = input_number[c[i][0][j]];
                        break;
                    case G_CCMUX_COMBINED:
                        val = SHADER_COMBINED;
                        break;
                    default:
                        sysLogPrintf(LOG_WARNING, "Unsupported ccmux: %d", c[i][0][j]);
                        break;
                }
                shader_id0 |= (uint64_t)val << (i * 32 + j * 4);
            }
        }
    }
    {
        uint8_t input_number[16] = { 0 };
        int next_input_number = SHADER_INPUT_1;
        for (int i = 0; i < 2; i++) {
            for (int j = 0; j < 4; j++) {
                uint32_t val = 0;
                switch (c[i][1][j]) {
                    case G_ACMUX_0:
                        val = SHADER_0;
                        break;
                    case G_ACMUX_TEXEL0:
                        val = SHADER_TEXEL0;
                        used_textures[0] = true;
                        break;
                    case G_ACMUX_TEXEL1:
                        val = SHADER_TEXEL1;
                        used_textures[1] = true;
                        break;
                    case G_ACMUX_LOD_FRACTION:
                        // case G_ACMUX_COMBINED: same numerical value
                        if (j != 2) {
                            val = SHADER_COMBINED;
                            break;
                        }
                        c[i][1][j] = G_CCMUX_LOD_FRACTION;
                        [[fallthrough]]; // for G_ACMUX_LOD_FRACTION
                    case G_ACMUX_1:
                        // case G_ACMUX_PRIM_LOD_FRAC: same numerical value
                        if (j != 2) {
                            val = SHADER_1;
                            break;
                        }
                        [[fallthrough]]; // for G_ACMUX_PRIM_LOD_FRAC
                    case G_ACMUX_PRIMITIVE:
                    case G_ACMUX_SHADE:
                    case G_ACMUX_ENVIRONMENT:
                        if (input_number[c[i][1][j]] == 0) {
                            shader_input_mapping[1][next_input_number - 1] = c[i][1][j];
                            input_number[c[i][1][j]] = next_input_number++;
                        }
                        val = input_number[c[i][1][j]];
                        break;
                }
                shader_id0 |= (uint64_t)val << (i * 32 + 16 + j * 4);
            }
        }
    }
    comb->shader_id0 = shader_id0;
    comb->shader_id1 = shader_id1;
    comb->used_textures[0] = used_textures[0];
    comb->used_textures[1] = used_textures[1];
    // comb->prg = gfx_lookup_or_create_shader_program(shader_id0, shader_id1);
    memcpy(comb->shader_input_mapping, shader_input_mapping, sizeof(shader_input_mapping));
}

static struct ColorCombiner* gfx_lookup_or_create_color_combiner(const ColorCombinerKey& key) {
    if (prev_combiner != color_combiner_pool.end() && prev_combiner->first == key) {
        return &prev_combiner->second;
    }

    prev_combiner = color_combiner_pool.find(key);
    if (prev_combiner != color_combiner_pool.end()) {
        return &prev_combiner->second;
    }
    GEVR_FLUSH_BECAUSE(GEVR_FLUSH_COMBINER);
    prev_combiner = color_combiner_pool.insert(std::make_pair(key, ColorCombiner())).first;
    gfx_generate_cc(&prev_combiner->second, key);
    return &prev_combiner->second;
}

#ifdef GEVR
/*
 * issue #25: cache entries showing the native texture while their pack image
 * decodes. Issue #52: and those whose image is decoded, uploaded at the start
 * of a frame (gevr_texpack_frame) - uploaded where they were first seen, in
 * the middle of the eye pass, each glTexImage2D + glGenerateMipmap made the
 * tiled GPU store and reload both eye buffers, and a level full of new pack
 * textures (Surface) lagged.
 */
struct TpJob {
    TextureCacheKey key;
    uint32_t hw, hh;   // the N64 texture the pack image replaces
    uint32_t uw, uh;   // the tile it was drawn with
};
static std::unordered_map<int, std::vector<TpJob>> s_tpPending;
static std::atomic<int> s_tpBusy{0};   /* gevrTexpackBusy (below) */
static std::vector<std::pair<int, TpJob>> s_tpUploads;
/* issue #52: texture cache traffic, logged every 5 s while there is any (gevr_texpack_frame) */
static unsigned s_gevrTcMisses, s_gevrTcEvictions, s_gevrTcHdUploads, s_gevrTcRefused;
/* files/gevr_texprobe.txt: a texture checksum (hex) whose every pack lookup is logged */
static uint32_t s_tpProbe;
/*
 * Issue #52: a CI texture's cache key hashes the palette, which keeps one
 * source with a palette rebuilt in place apart. fast3d hashed all 256 TMEM
 * palette entries, and a 16- or 64-colour palette leaves the rest holding
 * whatever earlier draws loaded: the same texture, same palette at the same
 * address, got a new key whenever the draw order changed. On Surface with a
 * texture pack that was ~150 loads a second (logged), each a pack upload - the
 * stutter, and in the deferred-upload build the native texture flashing in
 * for a frame ("HD flipping back to low res"). Only the entries the texture
 * can use are hashed: a CI4 texture's 16-entry bank, and for CI8 those the
 * last palette load from entry 0 filled.
 */
static uint32_t s_gevrTlutEnd = 256;

static uint32_t gevr_palette_key_hash(uint8_t siz, uint8_t palette_index) {
    uint32_t lo = 0, n = s_gevrTlutEnd ? s_gevrTlutEnd : 256;
    if (siz == G_IM_SIZ_4b) {
        lo = (uint32_t)(palette_index & 15) * 16;
        n = 16;
    }
    uint32_t h = 2166136261u;
    for (uint32_t k = lo; k < lo + n && k < 256; ++k) {
        h = (h ^ rdp.palette[k]) * 16777619u;
    }
    return h;
}

static bool s_tpActive = false;
/* A release repaint the pack fills instead (import_texture), decided once per
 * picture: looking it up hashed the texture at every load of it. */
static std::unordered_map<const void *, bool> s_tpRepaintFill;
#endif

void gfx_texture_cache_clear() {
    gfx_flush();
#ifdef GEVR
    s_tpPending.clear();
    s_tpUploads.clear();
    s_tpRepaintFill.clear();   // texture addresses are reused once the cache goes
#endif
    for (const auto& entry : gfx_texture_cache.map) {
        gfx_texture_cache.free_texture_ids.push_back(entry.second.texture_id);
    }
    gfx_texture_cache.map.clear();
    gfx_texture_cache.lru.clear();
    rdp.textures_changed[0] = rdp.textures_changed[1] = true;
    memset(rendering_state.textures, 0, sizeof(rendering_state.textures));
	extTexFree();
}

/*
 * reports #56: the game's per-frame memory - dyn.c's two aux buffers, each
 * started over every other frame - holds a picture for a frame or two: the
 * death blood mask (blood_animation.c) takes a fresh buffer at every step of
 * its run. The cache keeps an upload for each address a picture was read
 * from, and nothing dropped the ones left behind: about 120 a death, never
 * drawn again. With an HD pack matching the mask each was an HD upload, and a
 * Quest 2's graphics memory ran out in ten minutes of a bots match (the
 * game's own memory flat, then the watchdog's 8 s stall). A buffer that starts
 * over drops what was read from it - only when something was, so most frames
 * cost two compares at a miss and none at a hit.
 */
struct GfxFrameMemory {
    const uint8_t *lo = nullptr, *hi = nullptr;
    bool read = false;
};
static GfxFrameMemory s_tcFrameMemory[2];

/* a miss read its picture from a buffer: drop it when that buffer starts over */
static void gfx_frame_memory_note(GfxFrameMemory *slots, int count, const uint8_t *at) {
    for (int i = 0; i < count; i++) {
        if (at >= slots[i].lo && at < slots[i].hi) {
            slots[i].read = true;
        }
    }
}

/* the buffer in `slot` starts over at [lo, hi): true with the range to drop
 * (its last one: a new stage's buffers may lie elsewhere) when a picture was read from it */
static bool gfx_frame_memory_reuse(GfxFrameMemory &slot, const uint8_t *lo, const uint8_t *hi,
                                   const uint8_t **dropLo, const uint8_t **dropHi) {
    const bool drop = slot.read;
    *dropLo = slot.lo;
    *dropHi = slot.hi;
    slot.lo = lo;
    slot.hi = hi;
    slot.read = false;
    return drop;
}

/*
 * Room for one more: the entry unused the longest goes, but never one of `bound`, the two pictures
 * the renderer holds pointers to. The second picture can stay bound while thousands of others pass
 * through the first; once erased, the next draw wrote its sampler settings into freed memory
 * (gfx_sp_tri) and its texture id was handed to another picture. On its own, without the
 * renderer's state, for port/tests/test_frame_texture_cache.py.
 */
static void gfx_texture_cache_evict(TextureCacheMap &map, std::list<TextureCacheMapIter> &lru,
                                    std::vector<uint32_t> &free_ids, TextureCacheNode *const bound[2]) {
    auto oldest = lru.begin();
    while (oldest != lru.end() && (&*oldest->it == bound[0] || &*oldest->it == bound[1])) {
        ++oldest;
    }
    if (oldest != lru.end()) {
        free_ids.push_back(oldest->it->second.texture_id);
        map.erase(oldest->it);
        lru.erase(oldest);
    }
}

static bool gfx_texture_cache_lookup(int i, const TextureCacheKey& key) {
#ifdef GEVR
    if (s_gevrCapDecode) return false;   // a capture's decode: the pixels, the cache untouched
#endif
    GevrProfileSection profile(GEVR_TIME_TEX_LOOKUP);
    TextureCacheMap::iterator it = gfx_texture_cache.map.find(key);
    TextureCacheNode** n = &rendering_state.textures[i];

    if (it != gfx_texture_cache.map.end()) {
        gevrFrameTimingCounters(0,0,0,0,1,0);
        /*
         * Performance pass: GoldenEye reloads the texture it is already using
         * all the time, and fast3d flushed the batch on every load - about
         * nine in ten draw calls, a few triangles each (1,200 a frame at
         * Frigate's hull, 12-19 ms of CPU). Flush only when the texture really
         * changes. Rebinding the same one is harmless.
         */
        if (*n != &*it) {
            GEVR_FLUSH_BECAUSE(GEVR_FLUSH_TEXTURE);
        }
        gfx_rapi->select_texture(i, it->second.texture_id, it->second.linear_filter);
        *n = &*it;
        gfx_texture_cache.lru.splice(gfx_texture_cache.lru.end(), gfx_texture_cache.lru,
                                     it->second.lru_location); // move to back
        return true;
    }

    if (gfx_texture_cache.map.size() >= TEXTURE_CACHE_MAX_SIZE) {
        gfx_texture_cache_evict(gfx_texture_cache.map, gfx_texture_cache.lru, gfx_texture_cache.free_texture_ids,
                                rendering_state.textures);
#ifdef GEVR
        s_gevrTcEvictions++;
#endif
    }
#ifdef GEVR
    s_gevrTcMisses++;
    gfx_frame_memory_note(s_tcFrameMemory, 2, key.texture_addr);   // reports #56: from per-frame memory?
    gevrFrameTimingCounters(0,0,1,0,0,1);
#endif

    GEVR_FLUSH_BECAUSE(GEVR_FLUSH_TEXTURE_NEW);   /* a new texture: the batch so far draws with the old one */

    uint32_t texture_id;
    if (!gfx_texture_cache.free_texture_ids.empty()) {
        texture_id = gfx_texture_cache.free_texture_ids.back();
        gfx_texture_cache.free_texture_ids.pop_back();
    } else {
        texture_id = gfx_rapi->new_texture();
    }

    it = gfx_texture_cache.map.insert(std::make_pair(key, TextureCacheValue())).first;
    TextureCacheNode* node = &*it;
    node->second.texture_id = texture_id;
    node->second.lru_location = gfx_texture_cache.lru.insert(gfx_texture_cache.lru.end(), { it });

    gfx_rapi->select_texture(i, texture_id, false);
    gfx_rapi->set_sampler_parameters(i, false, 0, 0);
    *n = node;
    return false;
}

#ifdef GEVR
/*
 * A level's front-load (boss.c, #269): every Bean picture the level decoded,
 * to the GPU now, as import_texture would on its first use (the same key).
 * Each first sight cost a frame its upload and mipmaps: the fly-ins stalled
 * for seconds with Bean on, an Apple TV HD the worst.
 */
extern "C" int gfx_prewarm_bean_textures(void) {
    int uploaded = 0, total = 0;
    const void *addr;
    const unsigned char *rgba;
    int w, h, r;
    while (gevrBeanTexEach(total, &addr, &rgba, &w, &h) != 0) total++;
    for (int i = 0; (r = gevrBeanTexEach(i, &addr, &rgba, &w, &h)) != 0; i++) {
        if (r < 0) continue;
        TextureCacheKey key = { (const uint8_t *)addr, {}, G_IM_FMT_RGBA, G_IM_SIZ_32b, 0, 0, 0 };
        key.width = (uint32_t)w;
        key.height = (uint32_t)h;
        if (!gfx_texture_cache_lookup(0, key)) {
            gfx_rapi->upload_texture_hd(rgba, (uint32_t)w, (uint32_t)h);
            uploaded++;
        }
        gevrBeanLoadingTick(0.8f + 0.2f * (float)i / (float)(total ? total : 1));
    }
    rdp.textures_changed[0] = rdp.textures_changed[1] = true;
    rendering_state.textures[0] = nullptr;
    return uploaded;
}
#endif

void gfx_texture_cache_delete(const uint8_t* orig_addr) {
    gfx_flush();

    for (int i = 0; i < 2; ++i) {
        if (rendering_state.textures[i] && rendering_state.textures[i]->first.texture_addr == orig_addr) {
            rdp.textures_changed[i] = true;
            rendering_state.textures[i] = nullptr;
        }
    }

    while (gfx_texture_cache.map.bucket_count() > 0) {
        TextureCacheKey key = { orig_addr, { 0 }, 0, 0, 0 }; // bucket index only depends on the address
        size_t bucket = gfx_texture_cache.map.bucket(key);
        bool again = false;
        for (auto it = gfx_texture_cache.map.begin(bucket); it != gfx_texture_cache.map.end(bucket); ++it) {
            if (it->first.texture_addr == orig_addr) {
                gfx_texture_cache.lru.erase(it->second.lru_location);
                gfx_texture_cache.free_texture_ids.push_back(it->second.texture_id);
                gfx_texture_cache.map.erase(it->first);
                again = true;
                break;
            }
        }
        if (!again) {
            break;
        }
    }
}

/*
 * The entries whose picture was read from [lo, hi), out of the cache's map,
 * LRU list and into its free ids; how many. On its own, without the renderer's
 * state, for port/tests/test_pool_texture_cache.py.
 */
static size_t gfx_texture_cache_erase_range(TextureCacheMap &map, std::list<TextureCacheMapIter> &lru,
                                            std::vector<uint32_t> &free_ids, const uint8_t *lo, const uint8_t *hi) {
    const uintptr_t from = (uintptr_t)lo, to = (uintptr_t)hi;
    size_t erased = 0;
    for (auto it = map.begin(); it != map.end();) {
        const uintptr_t at = (uintptr_t)it->first.texture_addr;
        if (at >= from && at < to) {
            lru.erase(it->second.lru_location);
            free_ids.push_back(it->second.texture_id);
            it = map.erase(it);
            ++erased;
        } else {
            ++it;
        }
    }
    return erased;
}

/*
 * #380: a memory pool was reset (memp.c mempResetBank), so every picture the
 * cache keeps from it is gone. The cache knows a picture by its address and
 * shape only (gfx_texture_cache_lookup), and the next stage puts other things
 * there: its fonts (textrelated.c load_font_tables) land wherever the stage
 * pool has got to, and a glyph that fell where an earlier stage's glyph of the
 * same size was drew that one - "Data bacf up", "Ms.Blacf" online, where the
 * stage pool's layout before the fonts differs from the title's. image.c drops
 * the uploads at each picture it loads; this covers what was never loaded
 * through it (the fonts, anything else a stage keeps in its pools).
 */
void gfx_texture_cache_delete_range(const uint8_t *lo, const uint8_t *hi) {
    const uintptr_t from = (uintptr_t)lo, to = (uintptr_t)hi;
    if (lo == nullptr || hi == nullptr || to <= from) {
        return;
    }
    gfx_flush();
    for (int i = 0; i < 2; ++i) {
        const uintptr_t at = rendering_state.textures[i] ? (uintptr_t)rendering_state.textures[i]->first.texture_addr : 0;
        if (at >= from && at < to) {
            rdp.textures_changed[i] = true;
            rendering_state.textures[i] = nullptr;
        }
    }
    gfx_texture_cache_erase_range(gfx_texture_cache.map, gfx_texture_cache.lru, gfx_texture_cache.free_texture_ids,
                                  lo, hi);
#ifdef GEVR
    const auto inside = [from, to](const void *p) { return (uintptr_t)p >= from && (uintptr_t)p < to; };
    for (auto it = s_tpRepaintFill.begin(); it != s_tpRepaintFill.end();) {
        it = inside(it->first) ? s_tpRepaintFill.erase(it) : std::next(it);
    }
    /* a pack image still decoding for a picture that is gone: not into whatever takes its key */
    for (auto &pending : s_tpPending) {
        auto &jobs = pending.second;
        jobs.erase(std::remove_if(jobs.begin(), jobs.end(),
                                  [&](const TpJob &job) { return inside(job.key.texture_addr); }), jobs.end());
    }
    s_tpUploads.erase(std::remove_if(s_tpUploads.begin(), s_tpUploads.end(),
                                     [&](const std::pair<int, TpJob> &up) { return inside(up.second.key.texture_addr); }),
                      s_tpUploads.end());
#endif
}

/* dyn.c's aux buffer `index` starts over at [lo, hi) (dynSwapBuffers): the
 * pictures read from it are gone (reports #56, s_tcFrameMemory above) */
void gfx_texture_cache_frame_memory(int index, const uint8_t *lo, const uint8_t *hi) {
    const uint8_t *dropLo, *dropHi;
    if (index < 0 || index >= 2) {
        return;
    }
    if (gfx_frame_memory_reuse(s_tcFrameMemory[index], lo, hi, &dropLo, &dropHi)) {
        gfx_texture_cache_delete_range(dropLo, dropHi);
    }
}


#ifdef GEVR
/*
 * Debug texture dump. Off unless /sdcard/Android/data/com.gevr.port/files/
 * gevr_texdump exists (re-checked every 64 uploads, so it can be switched on
 * mid-level). Each distinct native
 * texture (by source address, format and size) is written once as a PAM
 * (RGBA) under files/texdump/, capped at 96 files, so what the importer
 * actually produced can be looked at instead of guessed from a screenshot.
 */
#include <sys/stat.h>

/*
 * tools/texai texture dump: while files/gevr_packdump exists, each texture the
 * texture pack lacks (every texture, with no pack) is written once to
 * files/texture-dump/ as GLideN64 would dump it - its pack name, the texels the
 * checksum covers, RGBA PNG - with a line in index.tsv (size, format, wrap
 * flags, level). gevr_texpack_lookup names it; the native upload that follows
 * supplies the texels (gevr_upload_native).
 */
static bool s_tdOn;
static struct {
    bool pending;
    uint32_t w, h;
    char name[80];
    char line[200];
} s_td;

static const uint8_t *s_dumpAddr;
static uint8_t s_dumpFmt, s_dumpSiz;
static int s_dumpTile;
static uint32_t s_dumpOrig, s_dumpByTile;

static void gevr_upload_native(uint32_t width, uint32_t height) {
    static int enabled = 0;
    static unsigned checks;
    static unsigned count;
    static struct { const uint8_t *addr; uint8_t fmt, siz; uint32_t w, h; } seen[96];

    /* a padded block's clamp: its edge texel fills the pad (import_texture) */
    {
        const uint32_t cw = rdp.texture_tile[s_dumpTile].clamp_w, ch = rdp.texture_tile[s_dumpTile].clamp_h;
        if (cw != 0 && cw < width) {
            for (uint32_t y = 0; y < height; y++) {
                uint8_t *row = tex_upload_buffer + (size_t)y * width * 4;
                for (uint32_t x = cw; x < width; x++) {
                    memcpy(row + x * 4, row + (cw - 1) * 4, 4);
                }
            }
        }
        if (ch != 0 && ch < height) {
            for (uint32_t y = ch; y < height; y++) {
                memcpy(tex_upload_buffer + (size_t)y * width * 4, tex_upload_buffer + (size_t)(ch - 1) * width * 4, (size_t)width * 4);
            }
        }
    }
    if (s_gevrCapDecode) {   // the watch's capture: the decoded picture, no upload
        gevr_capture_texture(tex_upload_buffer, width, height);
        return;
    }
    if (s_td.pending) {
        s_td.pending = false;
        if (s_td.w <= width && s_td.h <= height) {
            gevrtp::dump(s_td.name, tex_upload_buffer, s_td.w, s_td.h, width * 4, s_td.line);
        }
    }
    /* re-check the trigger now and then, so it can be switched on mid-level */
    if (!enabled && (checks++ % 64) == 0) {
        enabled = gevrControlThere("/sdcard/Android/data/com.gevr.port/files/gevr_texdump") != 0;
        if (enabled) {
            mkdir("/sdcard/Android/data/com.gevr.port/files/texdump", 0777);
            sysLogPrintf(LOG_NOTE, "texdump: enabled");
        }
    }
    if (enabled && count < 96 && width && height && width <= 256 && height <= 256) {
        bool isnew = true;
        for (unsigned k = 0; k < count; ++k) {
            if (seen[k].addr == s_dumpAddr && seen[k].fmt == s_dumpFmt && seen[k].siz == s_dumpSiz
                    && seen[k].w == width && seen[k].h == height) { isnew = false; break; }
        }
        if (isnew) {
            char path[256];
            seen[count].addr = s_dumpAddr; seen[count].fmt = s_dumpFmt; seen[count].siz = s_dumpSiz;
            seen[count].w = width; seen[count].h = height;
            snprintf(path, sizeof(path),
                "/sdcard/Android/data/com.gevr.port/files/texdump/%03u_f%u_s%u_%ux%u_t%d_%p.pam",
                count, (unsigned)s_dumpFmt, (unsigned)s_dumpSiz, (unsigned)width, (unsigned)height,
                s_dumpTile, (const void *)s_dumpAddr);
            count++;
            FILE *f = fopen(path, "wb");
            if (f) {
                fprintf(f, "P7\nWIDTH %u\nHEIGHT %u\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n",
                        (unsigned)width, (unsigned)height);
                fwrite(tex_upload_buffer, 4, (size_t)width * height, f);
                fclose(f);
                sysLogPrintf(LOG_NOTE, "texdump: %s orig=%u by_tile=%u tile_line=%u uls=%u ult=%u lrs=%u lrt=%u palfmt=%u",
                    path, (unsigned)s_dumpOrig, (unsigned)s_dumpByTile,
                    (unsigned)rdp.texture_tile[s_dumpTile].line_size_bytes,
                    (unsigned)rdp.texture_tile[s_dumpTile].uls, (unsigned)rdp.texture_tile[s_dumpTile].ult,
                    (unsigned)rdp.texture_tile[s_dumpTile].lrs, (unsigned)rdp.texture_tile[s_dumpTile].lrt,
                    (unsigned)rdp.palette_fmt);
            }
        }
    }
    gfx_rapi->upload_texture(tex_upload_buffer, width, height);
}
#else
#define gevr_upload_native(w, h) gfx_rapi->upload_texture(tex_upload_buffer, (w), (h))
#endif

static void import_texture_rgba16(int tile, const LoadedTexture& loaded_texture, bool importReplacement) {
    GevrProfileSection profile(GEVR_TIME_TEX_CONVERT);
    const uint8_t* addr = loaded_texture.addr;
	const uint32_t width = rdp.texture_tile[tile].width;
	const uint32_t height = rdp.texture_tile[tile].height;
	const uint32_t size_bytes = width * height * 2;

    uint8_t *dest = tex_upload_buffer;
    for (uint32_t i = 0; i < size_bytes / 2; i++, dest += 4) {
        const uint16_t col16 = (addr[2 * i] << 8) | addr[2 * i + 1];
        const uint8_t a = col16 & 1;
        const uint8_t r = col16 >> 11;
        const uint8_t g = (col16 >> 6) & 0x1f;
        const uint8_t b = (col16 >> 1) & 0x1f;
        dest[0] = SCALE_5_8(r);
        dest[1] = SCALE_5_8(g);
        dest[2] = SCALE_5_8(b);
        dest[3] = a ? 255 : 0;
    }

    gevr_upload_native(width, height);
}

static void import_texture_rgba32(int tile, const LoadedTexture& loaded_texture, bool importReplacement) {
    GevrProfileSection profile(GEVR_TIME_TEX_CONVERT);
    const uint8_t* addr = loaded_texture.addr;
	uint32_t width = rdp.texture_tile[tile].width;
	uint32_t height = rdp.texture_tile[tile].height;
	const uint32_t size_bytes = width * height * 4;

    uint32_t *dest = (uint32_t *)tex_upload_buffer;
    const uint32_t *src = (const uint32_t *)addr;
    for (uint32_t i = 0; i < size_bytes; i += 4, ++dest, ++src) {
        *dest = PD_BE32(*src);
    }

    gevr_upload_native(width, height);
}

static void import_texture_ia4(int tile, const LoadedTexture& loaded_texture, bool importReplacement) {
    GevrProfileSection profile(GEVR_TIME_TEX_CONVERT);
    const uint8_t* addr = loaded_texture.addr;
	const uint32_t width = rdp.texture_tile[tile].width;
	const uint32_t height = rdp.texture_tile[tile].height;
	const uint32_t row_bytes = (width + 1) / 2;

    uint8_t *dest = tex_upload_buffer;
    for (uint32_t i = 0; i < width * height; i++, dest += 4) {
        const uint8_t byte = addr[(i / width) * row_bytes + (i % width) / 2];
        const uint8_t part = (byte >> (4 - ((i % width) % 2) * 4)) & 0xf;
        const uint8_t intensity = part >> 1;
        const uint8_t alpha = part & 1;
        const uint8_t c = SCALE_3_8(intensity);
        dest[0] = c;
        dest[1] = c;
        dest[2] = c;
        dest[3] = alpha ? 255 : 0;
    }

    gevr_upload_native(width, height);
}

static void import_texture_ia8(int tile, const LoadedTexture& loaded_texture, bool importReplacement) {
    GevrProfileSection profile(GEVR_TIME_TEX_CONVERT);
    const uint8_t* addr = loaded_texture.addr;
	const uint32_t width = rdp.texture_tile[tile].width;
	const uint32_t height = rdp.texture_tile[tile].height;
	const uint32_t size_bytes = width * height;

    uint8_t *dest = tex_upload_buffer;
    for (uint32_t i = 0; i < size_bytes; i++, dest += 4) {
        const uint8_t intensity = SCALE_4_8(addr[i] >> 4);
        const uint8_t alpha = SCALE_4_8(addr[i] & 0xf);
        dest[0] = intensity;
        dest[1] = intensity;
        dest[2] = intensity;
        dest[3] = alpha;
    }

    gevr_upload_native(width, height);
}

static void import_texture_ia16(int tile, const LoadedTexture& loaded_texture, bool importReplacement) {
    GevrProfileSection profile(GEVR_TIME_TEX_CONVERT);
    const uint8_t* addr = loaded_texture.addr;
	const uint32_t width = rdp.texture_tile[tile].width;
	const uint32_t height = rdp.texture_tile[tile].height;
	const uint32_t size_bytes = width * height * 2;

    uint8_t *dest = tex_upload_buffer;
    for (uint32_t i = 0; i < size_bytes / 2; i++, dest += 4) {
        const uint8_t intensity = addr[2 * i];
        const uint8_t alpha = addr[2 * i + 1];
        dest[0] = intensity;
        dest[1] = intensity;
        dest[2] = intensity;
        dest[3] = alpha;
    }

    gevr_upload_native(width, height);
}

static void import_texture_i4(int tile, const LoadedTexture& loaded_texture, bool importReplacement) {
    GevrProfileSection profile(GEVR_TIME_TEX_CONVERT);
    const uint8_t* addr = loaded_texture.addr;
	const uint32_t width = rdp.texture_tile[tile].width;
	const uint32_t height = rdp.texture_tile[tile].height;
	const uint32_t row_bytes = (width + 1) / 2;

    uint8_t *dest = tex_upload_buffer;
    for (uint32_t i = 0; i < width * height; i++, dest += 4) {
        const uint8_t byte = addr[(i / width) * row_bytes + (i % width) / 2];
        const uint8_t part = (byte >> (4 - ((i % width) % 2) * 4)) & 0xf;
        const uint8_t intensity = SCALE_4_8(part);
        dest[0] = intensity;
        dest[1] = intensity;
        dest[2] = intensity;
        dest[3] = intensity;
    }

    gevr_upload_native(width, height);
}

static void import_texture_i8(int tile, const LoadedTexture& loaded_texture, bool importReplacement) {
    GevrProfileSection profile(GEVR_TIME_TEX_CONVERT);
    const uint8_t* addr = loaded_texture.addr;
	const uint32_t width = rdp.texture_tile[tile].width;
	const uint32_t height = rdp.texture_tile[tile].height;
	const uint32_t size_bytes = width * height;

    uint8_t *dest = tex_upload_buffer;
    for (uint32_t i = 0; i < size_bytes; i++, dest += 4) {
        const uint8_t intensity = addr[i];
        dest[0] = intensity;
        dest[1] = intensity;
        dest[2] = intensity;
        dest[3] = intensity;
    }

    gevr_upload_native(width, height);
}

static inline void palette_to_rgba32(const uint16_t palentry, uint8_t *rgba32_buf) {
    if (rdp.palette_fmt == G_TT_IA16) {
        // D228 (gepc-ref): load_tlut converts big-endian IA16 to a host
        // value, with intensity in the high byte and alpha in the low byte.
        const uint8_t intensity = palentry >> 8;
        const uint8_t alpha = palentry & 0xff;
        rgba32_buf[0] = intensity;
        rgba32_buf[1] = intensity;
        rgba32_buf[2] = intensity;
        rgba32_buf[3] = alpha;
    } else {
        // assume G_TT_RGBA16
        const uint8_t a = palentry & 1;
        const uint8_t r = palentry >> 11;
        const uint8_t g = (palentry >> 6) & 0x1f;
        const uint8_t b = (palentry >> 1) & 0x1f;
        rgba32_buf[0] = SCALE_5_8(r);
        rgba32_buf[1] = SCALE_5_8(g);
        rgba32_buf[2] = SCALE_5_8(b);
        rgba32_buf[3] = a ? 255 : 0;
    }
}

static void gevr_cap_to_mask(uint8_t masks, uint8_t maskt, uint32_t& w, uint32_t& h);
static void import_texture_ci4(int tile, const LoadedTexture& loaded_texture, bool is_rect) {
    GevrProfileSection profile(GEVR_TIME_TEX_CONVERT);
    const uint8_t* addr = loaded_texture.addr;
    const uint32_t pal_idx = rdp.texture_tile[tile].palette; // 0-15
    const uint16_t* palette = (const uint16_t *)(rdp.palette + pal_idx * 16); // 16 pixel entries, 16 bits each

	uint32_t width = rdp.texture_tile[tile].width;
	uint32_t height = rdp.texture_tile[tile].height;
	uint32_t size_bytes = ((width + 1) * height) / 2;

	uint32_t line_size;
	if (is_rect) {
		uint32_t result_line_size = rdp.texture_tile[tile].line_size_bytes;

		size_bytes = loaded_texture.size_bytes;
		width = result_line_size * 2;
		height = size_bytes / result_line_size;
		line_size = result_line_size;
		/* the size gfx_sp_tri1 scales a rectangle's UVs by: a block bigger than its
		 * masks is cut to them there (the #377 radar disc), so the upload is too, its
		 * rows still a block line apart */
		if (!loaded_texture.loaded_by_tile)
			gevr_cap_to_mask(rdp.texture_tile[tile].masks, rdp.texture_tile[tile].maskt, width, height);
	} else {
		line_size = (width + 1) / 2;
	}

	const uint8_t *src = addr;
	uint8_t *dst = tex_upload_buffer;
	for (uint32_t y = 0; y < height; ++y) {
		for (uint32_t x = 0; x < width; ++x, dst += 4) {
			const uint8_t byte = src[x / 2];
			const uint8_t idx = (byte >> (4 - (x % 2) * 4)) & 0xf;
			palette_to_rgba32(palette[idx], dst);
		}
		src += line_size;
	}

    gevr_upload_native(width, height);
}

static void import_texture_ci8(int tile, const LoadedTexture& loaded_texture, bool importReplacement) {
    GevrProfileSection profile(GEVR_TIME_TEX_CONVERT);
    const uint8_t* addr = loaded_texture.addr;
	uint32_t width = rdp.texture_tile[tile].width;
	uint32_t height = rdp.texture_tile[tile].height;
	uint32_t size_bytes = width * height;

	for (uint32_t i = 0; i < size_bytes; i++) {
		const uint8_t idx = addr[i];
		palette_to_rgba32(rdp.palette[idx], tex_upload_buffer + 4 * i);
	}

    gevr_upload_native(width, height);
}


/* Convert padded, odd-row-swapped TMEM rows into tightly packed rows.
 * Linear (nonzero-dxt) loads also have row padding, without the word swap.
 * Keep an odd-width 4-bit row's unused low nibble at the end of that row. */
static void gfx_unpack_tmem_rows(uint8_t* dst, const uint8_t* src,
        uint32_t rowBytes, uint32_t packedRowBytes, uint32_t height, bool swizzled) {
    for (uint32_t y = 0; y < height; ++y) {
        for (uint32_t x = 0; x < packedRowBytes; ++x) {
            dst[y * packedRowBytes + x] = src[y * rowBytes + ((swizzled && (y & 1)) ? (x ^ 4) : x)];
        }
    }
}

/*
 * A format and size GoldenEye never draws, as a hack's display lists may ask
 * (RickrollEye: RGBA at 4 bits, which 0.6.4 refused with a fatal error). A
 * declared RGBA 4/8-bit or IA 32-bit tile is already redrawn by
 * gfx_dp_set_tile's own rule (GoldenEye submits those), so what reaches here
 * is a tile the list never declared: all zeros, RGBA at 4 bits. Each
 * is drawn as the RDP reads TMEM for it, after angrylion-rdp-plus
 * (n64video/rdp/tmem.c fetch_texel and fetch_texel_entlut, tex.c
 * calculate_tile_derivs), and named once in the log:
 *  - formats past I (5-7) are read as I;
 *  - with the TLUT on, a 4-bit texel indexes the tile's 16-entry palette, an
 *    8-bit one the whole TLUT, and a 16-bit one by its high byte;
 *  - with it off, RGBA at 4 and 8 bits reads as I4 and I8 (the intensity in
 *    all four channels), and every 16- or 32-bit texel that is not RGBA or
 *    IA16 as one 16-bit word: red and blue its high byte, green and alpha
 *    its low. A 32-bit load keeps each texel's first word in that TMEM half.
 * YUV has no conversion stage here: it is drawn as its raw words.
 */
static void import_texture_word16(int tile, const LoadedTexture& loaded_texture, uint32_t stride, bool tlut) {
    GevrProfileSection profile(GEVR_TIME_TEX_CONVERT);
    const uint8_t* addr = loaded_texture.addr;
    const uint32_t width = rdp.texture_tile[tile].width;
    const uint32_t height = rdp.texture_tile[tile].height;

    uint8_t *dest = tex_upload_buffer;
    for (uint32_t i = 0; i < width * height; i++, dest += 4) {
        const uint8_t hi = addr[stride * i];
        const uint8_t lo = addr[stride * i + 1];
        if (tlut) {
            palette_to_rgba32(rdp.palette[hi], dest);
        } else {
            dest[0] = hi;
            dest[1] = lo;
            dest[2] = hi;
            dest[3] = lo;
        }
    }

    gevr_upload_native(width, height);
}

static void gevr_import_texture_odd(int tile, uint8_t fmt, uint8_t siz, const LoadedTexture& loadedtexture, bool isrect) {
    static const char *const formats[8] = { "RGBA", "YUV", "CI", "IA", "I", "5", "6", "7" };
    static uint8_t said[8][4][2];
    const bool tlut = rdp.palette_fmt != G_TT_NONE;
    const char *how;

    /* GoldenEye and the built-in campaigns stop here as v0.6.4 did; an imported hack's
     * run draws it as the RDP reads it (system.h sysFatalUnlessHack) */
    if (fmt == G_IM_FMT_RGBA || fmt == G_IM_FMT_IA || fmt == G_IM_FMT_CI || fmt == G_IM_FMT_I) {
        sysFatalUnlessHack("Bad size for %s texture in tile %d: %02x", formats[fmt], tile, siz);
    } else {
        sysFatalUnlessHack("Bad texture format in tile %d: %02x %02x", tile, fmt, siz);
    }
    fmt &= 7;
    siz &= 3;
    if (fmt > G_IM_FMT_I) {
        fmt = G_IM_FMT_I;
    }
    if (tlut && siz == G_IM_SIZ_4b) {
        import_texture_ci4(tile, loadedtexture, isrect);
        how = "4-bit palette indices";
    } else if (tlut && siz == G_IM_SIZ_8b) {
        import_texture_ci8(tile, loadedtexture, isrect);
        how = "8-bit palette indices";
    } else if (tlut) {
        import_texture_word16(tile, loadedtexture, siz == G_IM_SIZ_32b ? 4 : 2, true);
        how = "palette indices in each texel's high byte";
    } else if (siz == G_IM_SIZ_4b) {
        import_texture_i4(tile, loadedtexture, isrect);
        how = "I4";
    } else if (siz == G_IM_SIZ_8b) {
        import_texture_i8(tile, loadedtexture, isrect);
        how = "I8";
    } else {
        import_texture_word16(tile, loadedtexture, siz == G_IM_SIZ_32b ? 4 : 2, false);
        how = "16-bit words, red and blue the high byte, green and alpha the low";
    }
    if (!said[rdp.texture_tile[tile].fmt & 7][siz][tlut]) {
        said[rdp.texture_tile[tile].fmt & 7][siz][tlut] = 1;
        /* the RDP's own reading: a note, the hack plays on (system.h) */
        sysLogHackNote("texture format %s at %d bits in tile %d (TLUT %s), which GoldenEye never draws; drawn as the RDP reads it, as %s",
                       formats[rdp.texture_tile[tile].fmt & 7], 4 << siz, tile, tlut ? "on" : "off", how);
    }
}

static void importTextureNative(int tile, const LoadedTexture &loadedtexturein, bool isrect)
{
    // D161: with TLUT disabled CI texels feed the intensity path directly.
    const uint8_t tile_fmt = rdp.texture_tile[tile].fmt;
    uint8_t fmt = (tile_fmt == G_IM_FMT_CI && rdp.palette_fmt == G_TT_NONE)
            ? G_IM_FMT_I : tile_fmt;
    uint8_t siz = rdp.texture_tile[tile].siz;

    /*
     * Ported from gepc-ref D229 (issue #18, Frigate's green sea): GoldenEye
     * loads its CI8 water mipmaps with gDPLoadBlock, then the water draw
     * re-declares the same TMEM as RGBA16. On the N64 GE's own microcode
     * expanded the indices through the TLUT at load, so that tile held real
     * 16-bit pixels; fast3d uploads the raw index bytes as 16-bit texels, and
     * green dominates. An RGBA16 tile over a CI source goes through the CI8
     * palette import instead. Real RGBA16 loads keep their own format.
     */
    if (fmt == G_IM_FMT_RGBA && siz == G_IM_SIZ_16b && loadedtexturein.src_fmt == G_IM_FMT_CI) {
        fmt = G_IM_FMT_CI;
        siz = G_IM_SIZ_8b;
    }

    /*
     * GoldenEye loads most textures with gDPLoadBlock's dxt at 0, which on the
     * RDP means "the data is already in TMEM's layout": every odd row has the
     * two 32-bit halves of each 64-bit word swapped (texSwapAltRowBytes in
     * image.c does it to decoded textures; the compiled-in Rareware lettering
     * is stored that way in the cartridge). The texture unit swaps them back
     * when it samples. Reading the bytes linearly, as the importers below do,
     * gave every such texture a halftone grid. Undo the swap here for those
     * loads. 32-bit textures use a different swap and are handled below.
     */
    LoadedTexture unswizzled;
    const LoadedTexture* src = &loadedtexturein;
    if (siz != G_IM_SIZ_32b && loadedtexturein.addr) {
        static uint8_t sUnswizzled[16384];
        const uint32_t rowBytes = loadedtexturein.loaded_by_tile
                ? loadedtexturein.full_image_line_size_bytes : rdp.texture_tile[tile].line_size_bytes;
        const uint32_t height = rdp.texture_tile[tile].height;
        const uint32_t packedRowBytes = (rdp.texture_tile[tile].width * (4u << siz) + 7) / 8;
        const uint32_t total = packedRowBytes * height;
        if (rowBytes >= packedRowBytes && (!loadedtexturein.tmem_swizzled || (rowBytes >= 8 && (rowBytes % 8) == 0))
                && total > 0 && total <= sizeof(sUnswizzled)) {
            gfx_unpack_tmem_rows(sUnswizzled, loadedtexturein.addr, rowBytes, packedRowBytes, height, loadedtexturein.tmem_swizzled);
            unswizzled = loadedtexturein;
            unswizzled.addr = sUnswizzled;
            src = &unswizzled;
        }
    }
#ifdef GEVR
    /*
     * 32-bit textures are swizzled too, in a different pattern: for RGBA32 and
     * RGB24, texSwapAltRowBytes (image.c) swaps words 0<->2 and 1<->3 in each
     * 16-byte group of every odd row - i.e. the two 8-byte texel pairs. Left
     * as is, every other row of the muzzle flash / flare came out broken into
     * dashes. Undo exactly that, keeping the row pitch unchanged so
     * import_texture_rgba32's own sizing (including its padded-row case)
     * still applies.
     */
    if (siz == G_IM_SIZ_32b && loadedtexturein.addr && loadedtexturein.tmem_swizzled) {
        static uint8_t sUnswizzled32[16384];
        const uint32_t pitch = loadedtexturein.loaded_by_tile
                ? loadedtexturein.full_image_line_size_bytes : rdp.texture_tile[tile].line_size_bytes * 2;
        const uint32_t total = loadedtexturein.size_bytes;
        if (pitch >= 16 && (pitch % 16) == 0 && total >= pitch && total <= sizeof(sUnswizzled32)) {
            const uint32_t rows = total / pitch;
            memcpy(sUnswizzled32, loadedtexturein.addr, total);
            for (uint32_t y = 1; y < rows; y += 2) {
                uint8_t *row = sUnswizzled32 + y * pitch;
                for (uint32_t x = 0; x + 16 <= pitch; x += 16) {
                    uint8_t tmp[8];
                    memcpy(tmp, row + x, 8);
                    memcpy(row + x, row + x + 8, 8);
                    memcpy(row + x + 8, tmp, 8);
                }
            }
            unswizzled = loadedtexturein;
            unswizzled.addr = sUnswizzled32;
            src = &unswizzled;
        }
    }
#endif
    const LoadedTexture& loadedtexture = *src;
#ifdef GEVR
    s_dumpAddr = loadedtexturein.addr;
    s_dumpFmt = fmt;
    s_dumpSiz = siz;
    s_dumpTile = tile;
    s_dumpOrig = loadedtexturein.orig_size_bytes;
    s_dumpByTile = loadedtexturein.loaded_by_tile;
#endif

    if (fmt == G_IM_FMT_RGBA && siz == G_IM_SIZ_16b) import_texture_rgba16(tile, loadedtexture, isrect);
    else if (fmt == G_IM_FMT_RGBA && siz == G_IM_SIZ_32b) import_texture_rgba32(tile, loadedtexture, isrect);
    else if (fmt == G_IM_FMT_IA && siz == G_IM_SIZ_4b) import_texture_ia4(tile, loadedtexture, isrect);
    else if (fmt == G_IM_FMT_IA && siz == G_IM_SIZ_8b) import_texture_ia8(tile, loadedtexture, isrect);
    else if (fmt == G_IM_FMT_IA && siz == G_IM_SIZ_16b) import_texture_ia16(tile, loadedtexture, isrect);
    else if (fmt == G_IM_FMT_CI && siz == G_IM_SIZ_4b) import_texture_ci4(tile, loadedtexture, isrect);
    else if (fmt == G_IM_FMT_CI && siz == G_IM_SIZ_8b) import_texture_ci8(tile, loadedtexture, isrect);
    else if (fmt == G_IM_FMT_I && siz == G_IM_SIZ_4b) import_texture_i4(tile, loadedtexture, isrect);
    else if (fmt == G_IM_FMT_I && siz == G_IM_SIZ_8b) import_texture_i8(tile, loadedtexture, isrect);
    else gevr_import_texture_odd(tile, fmt, siz, loadedtexture, isrect);
}



#ifdef GEVR
/*
 * Issue #25: GLideN64 ("Rice") texture packs. Each pack PNG is named by the
 * checksum GLideN64 computes for the texture (GLideNHQ/TxUtil.cpp RiceCRC32
 * and checksum64; Textures.cpp _loadHiresTexture chooses the rows), so the
 * same checksum is computed here from what this renderer knows of the load.
 *
 * Emulators keep RDRAM as native 32-bit words: the checksum reads each 4
 * bytes as one big-endian N64 word, and an unaligned read takes the bytes
 * as they sit in that layout - byte h of the emulator's memory is N64 byte
 * h ^ 3. So every read here goes through tp_byte on a 4-aligned base.
 */
/* h ^ s_tpSwap: 3 for data in N64 byte order; 0 for 32-bit texels, which this
 * port keeps as host-order words (the 9mm ammo icon's checksum only matched
 * its pack name read that way) - already the emulator's layout. */
static int s_tpSwap = 3;

static inline uint8_t tp_byte(const uint8_t *base, intptr_t h) {
    return base[h ^ s_tpSwap];
}

static inline uint32_t tp_word(const uint8_t *base, intptr_t h) {
    return tp_byte(base, h) | (uint32_t)tp_byte(base, h + 1) << 8 | (uint32_t)tp_byte(base, h + 2) << 16 |
           (uint32_t)tp_byte(base, h + 3) << 24;
}

/* Rice's checksum: rows top to bottom (numbered from the bottom), each row's
 * words right to left, xor'd with their offset, rotated in. */
static uint32_t tp_rice(const uint8_t *base, intptr_t start, int w, int h, int size, int stride) {
    const int bpl = (w << size) >> 1;
    uint32_t crc = 0;
    intptr_t row = start;
    for (int y = h - 1; y >= 0; --y) {
        uint32_t e = 0;
        int x = bpl - 4;
        do {
            e = tp_word(base, row + x) ^ (uint32_t)x;
            crc = ((crc << 4) | (crc >> 28)) + e;
            x -= 4;
        } while (x >= 0);
        crc += e ^ (uint32_t)y;
        row += stride;
    }
    return crc;
}

/* the highest colour index the texture uses (CI4: nibbles, CI8: bytes) */
static int tp_cimax(const uint8_t *base, intptr_t start, int w, int h, int size, int stride) {
    int m = 0;
    for (int y = 0; y < h; ++y) {
        const intptr_t row = start + (intptr_t)y * stride;
        if (size == G_IM_SIZ_8b) {
            for (int x = 0; x < w; ++x) {
                const int v = tp_byte(base, row + x);
                if (v > m && (m = v) == 0xFF) return m;
            }
        } else {
            for (int x = 0; x < w / 2; ++x) {
                const int v = tp_byte(base, row + x);
                const int hi = v >> 4, lo = v & 15;
                if (hi > m) m = hi;
                if (lo > m) m = lo;
                if (m == 15) return m;
            }
        }
    }
    return m;
}

/* LOADBLOCK's dxt back to 64-bit words per row (GLideN64 ReverseDXT) */
static int tp_reverse_dxt(uint32_t dxt, int texw, int size) {
    if (dxt == 0x800) return 1;
    int lo = 2047 / (int)dxt;
    if ((2048 + lo - 1) / lo > (int)dxt) lo++;
    const int hi = 2047 / ((int)dxt - 1);
    if (lo == hi) return lo;
    static const int bytes[4] = { 0, 1, 2, 4 };
    int words = size == 0 ? texw / 16 : texw * bytes[size & 3] / 8;
    if (words < 1) words = 1;
    for (int i = lo; i <= hi; ++i) {
        if (i == words) return i;
    }
    return (lo + hi) / 2;
}

static uint32_t s_tpLookups, s_tpHits, s_tpLogged;

/*
 * GLideN64's filter-palette copy (gDP.cpp gDPLoadTLUT): count entries from
 * the start of the TLUT load's image - not from where the load reads - into
 * entry (tmem - 256) on, never cleared. N64 byte order, 8 bytes of padding
 * each side for the checksum's short reads. The copy runs 4 bytes past count:
 * with odd counts the checksum reads 2 bytes further, and the pack's names
 * match the image's own bytes there (10 of 10 on the Dam).
 */
static uint8_t s_filterPalette[8 + 1024 + 8];
void gevr_tlut_note(uint32_t palofs, uint32_t count, const void *base) {
    (void)base;
    const uint8_t *img = rdp.texture_to_load.addr;
    if (img == nullptr) return;
    uint32_t at = palofs * 2, n = count * 2 + 4;
    if (at >= 1024) return;
    if (at + n > 1024) n = 1024 - at;
    memcpy(s_filterPalette + 8 + at, img, n);
}
static uint32_t s_tpSkipLoad, s_tpSkipSize;
/* while a stage's gun warm-up runs (gevrTexpackWarmDl): the gun's buffer, the only memory a lookup may read */
static const uint8_t *s_tpReadLo, *s_tpReadHi;
static int s_tpWarmOutside;

extern "C" int g_StageNum;   // src/boss.c
static std::unordered_set<std::string> s_tdSeen;
/* the axes the texture being imported is drawn within one wrap period of, as a
 * texture rectangle (gevr_rect_one_copy): its wrap is never seen, so the dump
 * gives them clamped and tools/texai upscales them without wrapping round (the
 * HD + AI pack's Copy and Erase icons had their opposite edges blended in) */
static bool s_tdOneCopy[2];

/* the texture-dump name for a texture the pack lacks; the upload that follows writes it */
static void gevr_packdump_note(uint32_t tex, uint32_t pal, bool ci, uint8_t fmt, uint8_t siz, int w, int h,
                               uint8_t cms, uint8_t cmt, uint8_t masks, uint8_t maskt) {
    if (ci) {
        snprintf(s_td.name, sizeof(s_td.name), "GOLDENEYE#%08X#%u#%u#%08X_ciByRGBA.png", tex, fmt, siz, pal);
    } else {
        snprintf(s_td.name, sizeof(s_td.name), "GOLDENEYE#%08X#%u#%u_all.png", tex, fmt, siz);
    }
    if (!s_tdSeen.insert(s_td.name).second) return;
    // name, size, format, wrap flags (bit 0 mirror, bit 1 clamp), mask bits, level
    snprintf(s_td.line, sizeof(s_td.line), "%s\t%d\t%d\t%u\t%u\t%u\t%u\t%u\t%u\t%d\n", s_td.name, w, h, fmt, siz,
             cms, cmt, masks, maskt, g_StageNum);
    s_td.w = (uint32_t)w;
    s_td.h = (uint32_t)h;
    s_td.pending = true;
}

/* The pack entry for the texture tile draws from, or -1; *hw x *hh is the area the checksum covers. */
/*
 * The pack's image for a texture key. Bean's look indexes an HD pack only to
 * fill in (s_tpFillOnly): it answers with Bean on and BeanFillTextures, for the
 * pictures Bean leaves at the cartridge's (its own pictures and repaints are
 * bound before the pack is asked), and never for the original look. An HD
 * pack chosen as the look fills Bean's gaps the same way.
 */
extern "C" int VrBeanFillTextures;   /* port/vr/vr_settings_defaults.c */
static bool s_tpFillOnly;            /* the indexed pack is Bean's fill, not the chosen look */
static bool s_tpHasPack;             /* a pack is indexed at all */

static int tp_find(uint64_t key, uint8_t fmt, uint8_t siz) {
    if (!gevrBeanIsEnabled()) return s_tpFillOnly ? -1 : gevrtp::find(key, fmt, siz, false);
    const int id = gevrtp::find(key, fmt, siz, true);
    return id >= 0 || !VrBeanFillTextures ? id : gevrtp::find(key, fmt, siz, false);
}

/* For the Mods rows: an HD pack is indexed to fill Bean's gaps from. */
extern "C" int gevrTexpackFillAvailable(void) {
    return s_tpHasPack;
}

static int gevr_texpack_lookup(int tile, const LoadedTexture &lt, uint32_t *hw, uint32_t *hh) {
    const auto &t = rdp.texture_tile[tile];
    if (lt.load_type == 0 || lt.img_addr == nullptr) {
        ++s_tpSkipLoad;
        return -1;
    }
    const int size = t.orig_siz;

    // an aligned base (N64 textures are 8-byte aligned; keep any offset in start)
    const uint8_t *base = (const uint8_t *)((uintptr_t)lt.img_addr & ~(uintptr_t)3);
    intptr_t start = lt.img_addr - base;
    int w, h, bpl;
    if (lt.load_type == 2) {
        bpl = (int)(lt.img_width << lt.img_siz >> 1);
        start += (intptr_t)lt.load_ult * bpl + ((((intptr_t)lt.load_uls << lt.img_siz) + 1) >> 1);
        const int infow = lt.load_masks ? std::min<int>(lt.load_w, 1 << lt.load_masks) : lt.load_w;
        const int infoh = lt.load_maskt ? std::min<int>(lt.load_h, 1 << lt.load_maskt) : lt.load_h;
        w = std::min<int>(infow, (int)lt.img_width);
        if (lt.img_siz > size) w <<= (lt.img_siz - size);
        h = infoh;
    } else {
        const int tw = (((t.lrs >> 2) - (t.uls >> 2)) & 0x3FF) + 1;
        const int th = (((t.lrt >> 2) - (t.ult >> 2)) & 0x3FF) + 1;
        const int mw = t.masks ? 1 << t.masks : tw;
        const int mh = t.maskt ? 1 << t.maskt : th;
        const bool clamps = (t.orig_cms & G_TX_CLAMP) != 0, clampt = (t.orig_cmt & G_TX_CLAMP) != 0;
        w = (clamps && tw <= 256) ? std::min(mw, tw) : mw;
        h = ((clampt && th <= 256) || mh > 256) ? std::min(mh, th) : mh;
        const int line = (int)(t.line_size_bytes >> 3);
        if (size == G_IM_SIZ_32b) bpl = line << 4;
        else if (lt.dxt == 0) bpl = line << 3;
        else bpl = (lt.dxt > 1 ? tp_reverse_dxt(lt.dxt, tw, size) : (int)lt.dxt) << 3;
        // never read past what the block loaded (the emulator reads RDRAM; this is a heap)
        if (lt.orig_size_bytes != 0 && (int64_t)(h - 1) * bpl + ((w << size) >> 1) > (int64_t)lt.orig_size_bytes) {
            ++s_tpSkipSize;
            return -1;
        }
    }
    // too narrow for the checksum's word reads (1x1 colours, 1-wide ramps), or too big
    if (w <= 0 || h <= 0 || ((w << size) >> 1) < 4 || h > 1024 || w > 1024) {
        ++s_tpSkipSize;
        return -1;
    }
    // a warm-up's reads stay in its gun's buffer (gevrTexpackWarmDl); tp_byte reads a word's 4 bytes swizzled
    if (s_tpReadHi != nullptr) {
        const uint8_t* first = base + (start & ~(intptr_t)3);
        const uint8_t* last = base + ((start + (intptr_t)(h - 1) * bpl + ((w << size) >> 1) - 1) | 3);
        if (bpl < 0 || first < s_tpReadLo || last >= s_tpReadHi) {
            ++s_tpWarmOutside;
            return -1;
        }
    }

    s_tpSwap = lt.img_siz == G_IM_SIZ_32b ? 0 : 3;
    const uint32_t tex = tp_rice(base, start, w, h, size, bpl);
    const bool ci = size < G_IM_SIZ_16b && (rdp.palette_fmt != G_TT_NONE || t.orig_fmt == G_IM_FMT_CI);
    int id;
    uint32_t pal = 0;
    if (ci) {
        /*
         * The palette as GLideN64 hashes it: its filter-palette copy
         * (gDP.cpp gDPLoadTLUT) takes the TLUT load's image from its START,
         * ignoring the load's offset. GoldenEye keeps each palette after its
         * texture in one image and loads it at an offset, so what GLideN64
         * (and so the pack's names) hash as the palette is the texture's own
         * first bytes. s_filterPalette mirrors that copy (gevr_tlut_note).
         */
        const int cimax = tp_cimax(base, start, w, h, size, bpl);
        const intptr_t pstart = size == G_IM_SIZ_4b ? (intptr_t)t.palette * 32 : 0;
        s_tpSwap = 3;   // palettes are in N64 byte order
        pal = tp_rice(s_filterPalette + 8, pstart, cimax + 1, 1, 2, size == G_IM_SIZ_4b ? 32 : 512);
        id = tp_find((uint64_t)pal << 32 | tex, t.orig_fmt, (uint8_t)size);
        if (id < 0) id = tp_find(pal, t.orig_fmt, (uint8_t)size);
        if (id < 0) id = tp_find(tex, t.orig_fmt, (uint8_t)size);
    } else {
        id = tp_find(tex, t.orig_fmt, (uint8_t)size);
    }

    if (s_tdOn && id < 0) {
        gevr_packdump_note(tex, pal, ci, t.orig_fmt, (uint8_t)size, w, h, t.orig_cms | (s_tdOneCopy[0] ? G_TX_CLAMP : 0),
                           t.orig_cmt | (s_tdOneCopy[1] ? G_TX_CLAMP : 0), t.masks, t.maskt);
    }
    if (s_tpProbe != 0 && tex == s_tpProbe) {
        static unsigned lines;
        if (lines++ < 200) {
            sysLogPrintf(LOG_NOTE, "texprobe: %08X fmt %u siz %d pal %08X tile %d (first %u, lod %d, detail %d) load %d "
                         "checksum %dx%d drawn %ux%u -> %d %s", tex, t.orig_fmt, size, pal, tile, rdp.first_tile_index,
                         (int)rdp.tex_lod, (int)rdp.tex_detail, lt.load_type, w, h, t.width, t.height, id, gevrtp::name(id));
        }
    }
    ++s_tpLookups;
    if (id >= 0) ++s_tpHits;
    if ((s_tpLookups % 2000) == 0) {
        sysLogPrintf(LOG_NOTE, "texpack: %u of %u lookups matched (skipped: %u unknown loads, %u sizes)",
                     s_tpHits, s_tpLookups, s_tpSkipLoad, s_tpSkipSize);
    }
    *hw = (uint32_t)w;
    *hh = (uint32_t)h;
    return id;
}

static std::vector<uint8_t> s_tpCanvas;
static size_t s_tpSyncBytes;                        /* this frame's immediate pack uploads (gevr_texpack_import) */
#define GEVR_TP_SYNC_BUDGET ((size_t)3 << 20)       /* past this a frame's imports defer to the next frame's start */

/* Upload the pack image for a texture uploaded as uw x uh whose checksum covered
 * its top-left hw x hh (a block's padded rows): scaled to fit, edges repeated. */
static bool gevr_texpack_upload(const uint8_t *img, uint32_t iw, uint32_t ih, uint32_t hw, uint32_t hh,
                                uint32_t uw, uint32_t uh) {
    if (uw == hw && uh == hh) {
        gfx_rapi->upload_texture_hd(img, iw, ih);
        return true;
    }
    if (uw < hw || uh < hh || uw > 4 * hw || uh > 4 * hh) return false;
    const uint32_t cw = (uint32_t)((uint64_t)uw * iw / hw), ch = (uint32_t)((uint64_t)uh * ih / hh);
    if (cw == 0 || ch == 0 || cw > 2048 || ch > 2048) return false;
    s_tpCanvas.resize((size_t)cw * ch * 4);
    for (uint32_t y = 0; y < ch; ++y) {
        const uint8_t *src = img + (size_t)std::min(y, ih - 1) * iw * 4;
        uint8_t *dst = &s_tpCanvas[(size_t)y * cw * 4];
        memcpy(dst, src, (size_t)iw * 4);
        for (uint32_t x = iw; x < cw; ++x) memcpy(dst + x * 4, src + (iw - 1) * 4, 4);
    }
    gfx_rapi->upload_texture_hd(s_tpCanvas.data(), cw, ch);
    return true;
}

static bool gevr_texpack_fills_repaint(int tile, const LoadedTexture &lt) {
    auto it = s_tpRepaintFill.find(lt.addr);
    if (it == s_tpRepaintFill.end()) {
        uint32_t w, h;
        it = s_tpRepaintFill.emplace(lt.addr, gevr_texpack_lookup(tile, lt, &w, &h) >= 0).first;
    }
    return it->second;
}

/*
 * The gun barrel behind the file select and in the eye intro (title2.c), loaded whole. The cartridge
 * draws it a line at a time, each line a texture, so a pack has a picture for each of its 299 lines:
 * they are put together here, a line the pack lacks from the cartridge's. Kept once made (2 MB for a
 * 2x pack), so that coming back to the folders after a mission waits for no decoding.
 */
struct TpBackdrop {
    std::vector<int> ids;           /* the pack's picture for each line, or -1 */
    std::vector<uint8_t> native;    /* the cartridge's lines, for those */
    std::vector<uint8_t> rgba;      /* put together, w x h */
    uint32_t w = 0, h = 0;
    bool waiting = false;           /* the cartridge's is shown until every line is decoded (gevr_texpack_frame) */
    TextureCacheKey key = {};
};
static TpBackdrop s_tpBackdrop;

static bool gevr_is_backdrop(int tile, const LoadedTexture &lt) {
    return lt.load_type == 2 && lt.load_w == GEVR_BACKDROP_W && lt.load_h == GEVR_BACKDROP_H && lt.img_width == GEVR_BACKDROP_W
        && rdp.texture_tile[tile].fmt == G_IM_FMT_I && rdp.texture_tile[tile].siz == G_IM_SIZ_8b;
}

/* the pack's pictures for the lines at `addr`, looked up as gevr_texpack_lookup would each; false with none */
static bool gevr_backdrop_find(const uint8_t *addr) {
    const uint8_t *base = (const uint8_t *)((uintptr_t)addr & ~(uintptr_t)3);
    std::vector<int> ids(GEVR_BACKDROP_H);
    bool any = false;
    s_tpSwap = 3;
    for (int y = 0; y < GEVR_BACKDROP_H; ++y) {
        const uint32_t tex = tp_rice(base, addr - base + (intptr_t)y * GEVR_BACKDROP_W, GEVR_BACKDROP_W, 1, G_IM_SIZ_8b,
                                     GEVR_BACKDROP_W);
        ids[y] = tp_find(tex, G_IM_FMT_I, G_IM_SIZ_8b);
        any = any || ids[y] >= 0;
        if (s_tdOn && ids[y] < 0) {   /* tools/texai's dump names a texture by the line too */
            gevr_packdump_note(tex, 0, false, G_IM_FMT_I, G_IM_SIZ_8b, GEVR_BACKDROP_W, 1, G_TX_CLAMP, G_TX_CLAMP, 0, 0);
            if (s_td.pending) {
                uint8_t line[GEVR_BACKDROP_W * 4];
                for (int x = 0; x < GEVR_BACKDROP_W; ++x) memset(line + x * 4, addr[y * GEVR_BACKDROP_W + x], 4);
                gevrtp::dump(s_td.name, line, GEVR_BACKDROP_W, 1, GEVR_BACKDROP_W * 4, s_td.line);
                s_td.pending = false;
            }
        }
    }
    if (ids != s_tpBackdrop.ids) {
        s_tpBackdrop.ids.swap(ids);
        s_tpBackdrop.native.assign(addr, addr + GEVR_BACKDROP_W * GEVR_BACKDROP_H);
        s_tpBackdrop.rgba.clear();
    }
    return any;
}

/* the lines put together; false while any is still being decoded (asking for it starts that) */
static bool gevr_backdrop_ready(void) {
    TpBackdrop &b = s_tpBackdrop;
    if (!b.rgba.empty()) return true;
    struct { const uint8_t *px; uint32_t w, h; } line[GEVR_BACKDROP_H] = {};
    bool ready = true;
    uint32_t w = GEVR_BACKDROP_W, h = 1;
    for (int y = 0; y < GEVR_BACKDROP_H; ++y) {
        if (b.ids[y] < 0) continue;
        line[y].px = gevrtp::image(b.ids[y], &line[y].w, &line[y].h);
        if (line[y].px != nullptr) {
            w = std::max(w, line[y].w);
            h = std::max(h, line[y].h);
        } else if (!gevrtp::failed(b.ids[y])) {
            ready = false;
        }
    }
    if (!ready) return false;
    b.w = std::min<uint32_t>(w, 2048);
    b.h = std::min<uint32_t>(h, 6) * GEVR_BACKDROP_H;   /* 2048 at most, as a pack's own pictures */
    b.rgba.resize((size_t)b.w * b.h * 4);
    const uint32_t each = b.h / GEVR_BACKDROP_H;
    int own = 0;
    for (int y = 0; y < GEVR_BACKDROP_H; ++y) {
        own += line[y].px == nullptr;
        for (uint32_t r = 0; r < each; ++r) {
            uint8_t *dst = &b.rgba[(size_t)(y * each + r) * b.w * 4];
            if (line[y].px == nullptr) {
                const uint8_t *src = &b.native[(size_t)y * GEVR_BACKDROP_W];
                for (uint32_t x = 0; x < b.w; ++x) memset(dst + x * 4, src[x * GEVR_BACKDROP_W / b.w], 4);
                continue;
            }
            const uint8_t *src = line[y].px + (size_t)(r * line[y].h / each) * line[y].w * 4;
            if (line[y].w == b.w) {
                memcpy(dst, src, (size_t)b.w * 4);
            } else {
                for (uint32_t x = 0; x < b.w; ++x) memcpy(dst + x * 4, src + (size_t)(x * line[y].w / b.w) * 4, 4);
            }
        }
    }
    sysLogPrintf(LOG_NOTE, "texpack: the gun barrel's %d lines as one picture, %ux%u, %d of them the cartridge's",
                 GEVR_BACKDROP_H, b.w, b.h, own);
    return true;
}

/* the backdrop's miss: true with the pack's picture uploaded; else the cartridge's is */
static bool gevr_backdrop_import(const LoadedTexture &lt, const TextureCacheKey &key) {
    if (!gevr_backdrop_find(lt.addr) || !s_tpActive) return false;
    if (!gevr_backdrop_ready()) {
        s_tpBackdrop.key = key;
        s_tpBackdrop.waiting = true;
        s_tpBusy.store(1, std::memory_order_relaxed);
        return false;
    }
    gfx_rapi->upload_texture_hd(s_tpBackdrop.rgba.data(), s_tpBackdrop.w, s_tpBackdrop.h);
    s_gevrTcHdUploads++;
    return true;
}

/* import_texture's miss: the pack's image if there is one and it's decoded. */
static bool gevr_texpack_import(int tile, const LoadedTexture &lt, const TextureCacheKey &key) {
    s_td.pending = false;
    if (!s_tpActive && !s_tdOn) return false;
    if (gevr_is_backdrop(tile, lt)) return gevr_backdrop_import(lt, key);
    // LOD can also blend two independent full-size textures. Look up the tile
    // actually sampled by TEXEL1; the Dam's snowy cliff rock is tile 1.
    uint32_t hw, hh, iw, ih;
    const int id = gevr_texpack_lookup(tile, lt, &hw, &hh);
    if (id < 0 || !s_tpActive) return false;   // (looked up only for the dump: pack switched off)
    const TpJob job = { key, hw, hh, rdp.texture_tile[tile].width, rdp.texture_tile[tile].height };
    const uint8_t *img = gevrtp::image(id, &iw, &ih);
    if (img == nullptr) {
        // not decoded yet: the native texture now, the pack's once it is (gevr_texpack_frame)
        s_tpPending[id].push_back(job);
        s_tpBusy.store(1, std::memory_order_relaxed);
        return false;
    }
    /*
     * Decoded already (held up to 160 MB): straight into this texture, in
     * place of the native upload. Deferred to the next frame's start, every
     * texture imported again as the game streams rooms in and out of its
     * pool showed the N64 image for a frame first, and with the HD pack the
     * walls kept flashing low-res (user, 2026-10-02). A per-frame budget
     * keeps a level's first frames from stalling (issue #52): past it, the
     * rest go the deferred way as before.
     */
    extern int gevrZDebugMode;   // gfx_opengl.cpp: files/gevr_zdebug.txt; 5 = the deferred path only, to compare
    if (gevrZDebugMode != 5 && s_tpSyncBytes < GEVR_TP_SYNC_BUDGET && gevr_texpack_upload(img, iw, ih, hw, hh, job.uw, job.uh)) {
        s_tpSyncBytes += (size_t)iw * ih * 4;
        s_gevrTcHdUploads++;
        return true;
    }
    s_tpUploads.push_back({ id, job });
    s_tpBusy.store(1, std::memory_order_relaxed);
    return false;
}

/* The watch's ammo icon capture (s_gevrCapIcon): the pack's picture, as the screen shows it, laid
 * out as gevr_texpack_upload lays it (the checksum's part scaled, the padding repeated), so the
 * rectangle's coordinates fall where they fall on the screen. Models keep the native picture. */
static bool gevr_capture_texpack(int tile, const LoadedTexture &lt) {
    if (!s_tpActive) return false;
    uint32_t hw, hh, iw, ih;
    const int id = gevr_texpack_lookup(tile, lt, &hw, &hh);
    const uint8_t *img = id >= 0 ? gevrtp::image(id, &iw, &ih) : nullptr;
    if (id < 0 || hw == 0 || hh == 0) return false;   // the pack has none: the native one
    if (img == nullptr) { s_gevrCapWait = true; return true; }   // not decoded yet (asking starts it): later
    const uint32_t uw = rdp.texture_tile[tile].width, uh = rdp.texture_tile[tile].height;
    if (uw == hw && uh == hh) { gevr_capture_texture(img, iw, ih); return true; }
    if (uw < hw || uh < hh || uw > 4 * hw || uh > 4 * hh) return false;
    const uint32_t cw = (uint32_t)((uint64_t)uw * iw / hw), ch = (uint32_t)((uint64_t)uh * ih / hh);
    if (cw == 0 || ch == 0 || cw > 2048 || ch > 2048) return false;
    std::vector<uint8_t> canvas((size_t)cw * ch * 4);
    for (uint32_t y = 0; y < ch; ++y) {
        const uint8_t *src = img + (size_t)std::min(y, ih - 1) * iw * 4;
        uint8_t *dst = &canvas[(size_t)y * cw * 4];
        memcpy(dst, src, (size_t)std::min(iw, cw) * 4);
        for (uint32_t x = iw; x < cw; ++x) memcpy(dst + x * 4, src + (iw - 1) * 4, 4);
    }
    gevr_capture_texture(canvas.data(), cw, ch);
    return true;
}

extern "C" char g_ActiveExtTexPack[];                  /* port/src/ext_tex.c, the launcher's Mods page */
extern "C" const char *fsFullPath(const char *relPath);

/*
 * X in the menu-hold prompt (input.c, bondview2.c gevrDrawReturnPrompt)
 * switches the texture pack off and on again for the session, to compare. The
 * switch lands at the next frame's start (gevr_texpack_frame).
 * 1 = on, 0 = off, -1 = no pack in use (the Mods page picked Original).
 */
static std::atomic<int> s_tpUserOff{0};
static bool s_tpIndexed = false;
/*
 * A test script's "packready" (port/pc/pc_testinput.c): 1 while the pack, switched on, has a
 * picture drawn last frame whose image is still decoding or queued for upload, so the frame
 * shows the game's own picture there. Uploads are paced (gevr_texpack_frame, issue #52), and
 * a busy computer's frames come far apart: on llvmpipe, four copies of the game each took
 * 10-50 ms an image, and a watch held from the start of Dam showed the cartridge's dial for
 * five seconds of play (test_gadget_watch_play). Raised as a draw finds its image missing (so
 * a check in the next frame sees it, however far apart frames are), cleared at a frame's start
 * once the queues are empty; 1 too while a chosen pack is still indexing. Read by any thread.
 */
extern "C" int gevrTexpackBusy(void) { return s_tpBusy.load(std::memory_order_relaxed); }
extern "C" int gevrTexpackState(void) {
    /* a hack campaign: no pack, as Dab's Mod; Mirror Mode keeps GoldenEye's pictures */
    if (!gevrRomRetailArt()) return -1;
    if (g_ActiveExtTexPack[0] == '\0' && !gevrBeanIsEnabled()) return -1;
    return s_tpUserOff ? 0 : 1;
}
extern "C" int gevrTexpackToggle(void) {
    if (!gevrRomRetailArt()) return -1;
    if (g_ActiveExtTexPack[0] == '\0' && !gevrBeanIsEnabled()) return -1;
    return (s_tpUserOff ^= 1) ? 0 : 1;
}

/*
 * The launcher's Start (vr_menus.cpp), once the pack is chosen: index it
 * while the game boots. Started at the first frame on a low-priority thread,
 * the index was ready only around the file select, and clearing the texture
 * cache then to look everything up again was a visible hitch (user).
 */
extern "C" void gevrTexpackStartEarly(void) {
    std::string normal;
    /*
     * Not for a Goldfinger 64 or Tomorrow Never Dies run: the packs match
     * textures by content, so they would only replace the ones the hack kept
     * from GoldenEye. Dab's Mod turns its HD assets off on hack stages too.
     * The launcher's choice, as the ROM layer has not bound a campaign yet.
     * Mirror Mode keeps GoldenEye's pictures: the ones it turned over no longer
     * match their pack images and stay its own.
     */
    s_tpFillOnly = false;
    const bool retailArt = gevrCampaignRetailArt(VrCampaign);
    if (retailArt && g_ActiveExtTexPack[0] != '\0' && strcmp(g_ActiveExtTexPack, "ge007-bean") != 0) {
        char rel[320];
        snprintf(rel, sizeof(rel), "$S/texture-packs/%s", g_ActiveExtTexPack);
        normal = fsFullPath(rel);
    } else if (retailArt && (g_ActiveExtTexPack[0] != '\0' || gevrBeanIsEnabled())) {
        /* Bean's look: an installed HD pack, to fill its gaps (tp_find, BeanFillTextures) */
        for (const char *pack : { "ge007-hd-ai", "ge007-hd" }) {
            char rel[320];
            struct stat st;
            snprintf(rel, sizeof(rel), "$S/texture-packs/%s/GOLDENEYE", pack);
            const int got = stat(fsFullPath(rel), &st);
            if (got == 0 && S_ISDIR(st.st_mode)) {
                snprintf(rel, sizeof(rel), "$S/texture-packs/%s", pack);
                normal = fsFullPath(rel);
                s_tpFillOnly = true;
                break;
            }
            /* which one was looked for and why it was not taken: a missing pack is the
             * usual answer, anything else (a link not followed, access) is a fault */
            sysLogPrintf(LOG_NOTE, "texpack: no %s to fill Bean's gaps (%s: %s)", pack, fsFullPath(rel),
                         got == 0 ? "not a folder" : strerror(errno));
        }
    }
    s_tpHasPack = !normal.empty();
    if (!s_tpHasPack) {
        sysLogPrintf(LOG_NOTE, "texpack: none at boot (pack \"%s\", campaign %d, retail art %d, Bean %d)",
                     g_ActiveExtTexPack, VrCampaign, (int)retailArt, gevrBeanIsEnabled());
    }
    /*
     * No catalog for Bean: its pictures are the release's own, read from the
     * player's copy (gevr_bean_images.c), and the ROM's where it has none, as
     * in Dab's Mod. The old downloaded pack's GOLDENEYE/ PNGs are not read:
     * with Bean on, only an HD pack's images fill in, and only for what Bean
     * leaves at the cartridge's (tp_find).
     */
    gevrtp::start(normal.c_str());
}

/* issue #52: the texture cache's traffic every 5 s, with a pack or without */
static void gevr_texcache_log(void) {
    static unsigned frames;
    if (++frames < 300) return;
    frames = 0;
    if (s_gevrTcMisses || s_gevrTcEvictions || s_gevrTcHdUploads || s_gevrTcRefused) {
        sysLogPrintf(LOG_NOTE, "texcache: %u entries; last 5 s: %u loads, %u evicted, %u pack uploads, %u refused; "
                     "%u queued, %u decoding", (unsigned)gfx_texture_cache.map.size(), s_gevrTcMisses,
                     s_gevrTcEvictions, s_gevrTcHdUploads, s_gevrTcRefused, (unsigned)s_tpUploads.size(),
                     (unsigned)s_tpPending.size());
    }
    s_gevrTcMisses = s_gevrTcEvictions = s_gevrTcHdUploads = s_gevrTcRefused = 0;
}

/* Once a frame: start the pack, and swap in images as they finish decoding. */
static void gevr_texpack_frame(void) {
    GevrProfileSection profile(GEVR_TIME_TEX_READY);
    static bool started = false;
    static int lastBean = -1, lastFill = -1;
    s_tpSyncBytes = 0;
    if (!started) {
        started = true;
        gevrTexpackStartEarly();   // (already running, from the launcher)
        gevrtp::waitIndex(5000);   // a name scan, normally done by now: nothing drawn needs looking up again
    }
    if (gevrtp::takeIndexReady()) {
        s_tpIndexed = true;
        s_tpActive = !s_tpUserOff;
        gfx_texture_cache_clear();   // what was uploaded before the index existed looks again
    }
    const int bean = gevrBeanIsEnabled();
    if (lastBean != bean || lastFill != VrBeanFillTextures || (s_tpIndexed && s_tpActive == (s_tpUserOff != 0))) {
        lastBean = bean;
        lastFill = VrBeanFillTextures;
        s_tpRepaintFill.clear();
        s_tpActive = s_tpIndexed && !s_tpUserOff;
        s_tpUploads.clear();
        s_tpPending.clear();
        gfx_texture_cache_clear();   // every texture looks again: the pack's, or the game's own
        sysLogPrintf(LOG_NOTE, "texpack: switched %s", s_tpActive ? "on" : "off");
    }
    // tools/texai texture dump, switched on by files/gevr_packdump (checked every 120 frames)
    static unsigned tdChecks;
    if (!s_tdOn && (tdChecks++ % 120) == 0) {
        if (gevrControlThere(fsFullPath("$S/gevr_packdump"))) {
            s_tdOn = true;
            gevrtp::dumpStart(fsFullPath("$S/texture-dump"));
            gfx_texture_cache_clear();   // what is already uploaded is looked at again
        }
    }
    gevr_texcache_log();
    if (!s_tpActive) {
        /* a pack chosen and still indexing: what is drawn is the game's own until it is done */
        s_tpBusy.store(!s_tpIndexed && gevrTexpackState() == 1, std::memory_order_relaxed);
        return;
    }
    int ids[32];
    int n;
    while ((n = gevrtp::takeDone(ids, 32)) > 0) {
        for (int k = 0; k < n; ++k) {
            auto it = s_tpPending.find(ids[k]);
            if (it == s_tpPending.end()) continue;
            for (const TpJob &job : it->second) s_tpUploads.push_back({ ids[k], job });
            s_tpPending.erase(it);
        }
    }

    /*
     * Issue #52: the decoded images go into their cache entries' textures
     * here, before the eye pass, about 4 MB or 2 ms per frame (at least one
     * image). An entry evicted meanwhile is imported again when next drawn.
     */
    if (!s_tpUploads.empty()) {
        gfx_flush();
        const auto uploadStart = std::chrono::steady_clock::now();
        size_t budget = (size_t)4 << 20, done = 0, uploaded = 0;
        for (; done < s_tpUploads.size() && budget > 0; ++done) {
            if (uploaded > 0 && std::chrono::steady_clock::now() - uploadStart >= std::chrono::milliseconds(2)) break;
            const int id = s_tpUploads[done].first;
            const TpJob &job = s_tpUploads[done].second;
            auto it = gfx_texture_cache.map.find(job.key);
            if (it == gfx_texture_cache.map.end()) continue;
            uint32_t iw, ih;
            const uint8_t *img = gevrtp::image(id, &iw, &ih);
            if (img == nullptr) {
                s_tpPending[id].push_back(job);   // trimmed meanwhile: decoding again
                continue;
            }
            gfx_rapi->select_texture(0, it->second.texture_id, false);
            if (gevr_texpack_upload(img, iw, ih, job.hw, job.hh, job.uw, job.uh)) {
                budget -= std::min(budget, (size_t)iw * ih * 4);
                ++uploaded;
                s_gevrTcHdUploads++;
            } else {
                // matched but not used: the game's own texture stays, which looks like a missing one
                static std::unordered_set<int> logged;
                s_gevrTcRefused++;
                if (logged.size() < 64 && logged.insert(id).second) {
                    sysLogPrintf(LOG_WARNING, "texpack: not used, sizes don't fit: %s (pack %ux%u, checksum over %ux%u, "
                                 "drawn %ux%u)", gevrtp::name(id), iw, ih, job.hw, job.hh, job.uw, job.uh);
                }
            }
        }
        const auto uploadUs = std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::steady_clock::now() - uploadStart).count();
        if (uploadUs > 11000) {
            sysLogPrintf(LOG_WARNING, "texpack: upload loop %lld us, %u images uploaded, %u jobs processed, %u queued",
                         (long long)uploadUs, (unsigned)uploaded, (unsigned)done, (unsigned)(s_tpUploads.size() - done));
        }
        s_tpUploads.erase(s_tpUploads.begin(), s_tpUploads.begin() + done);
        rendering_state.textures[0] = nullptr;   // unit 0 was rebound
        rdp.textures_changed[0] = true;
    }
    if (s_tpBackdrop.waiting) {
        auto it = gfx_texture_cache.map.find(s_tpBackdrop.key);
        if (it == gfx_texture_cache.map.end()) {
            s_tpBackdrop.waiting = false;   // left meanwhile: imported again when next drawn
        } else if (gevr_backdrop_ready()) {
            s_tpBackdrop.waiting = false;
            gfx_flush();
            gfx_rapi->select_texture(0, it->second.texture_id, false);
            gfx_rapi->upload_texture_hd(s_tpBackdrop.rgba.data(), s_tpBackdrop.w, s_tpBackdrop.h);
            s_gevrTcHdUploads++;
            rendering_state.textures[0] = nullptr;   // unit 0 was rebound
            rdp.textures_changed[0] = true;
        }
    }
    /* what the frame before drew asked for its images there (gevr_texpack_import): all in now */
    s_tpBusy.store(!s_tpUploads.empty() || !s_tpPending.empty() || s_tpBackdrop.waiting, std::memory_order_relaxed);
    gevrtp::trim((size_t)160 << 20);

    {
        static unsigned frames;
        if (++frames >= 300) {
            frames = 0;
            FILE *pf = gevrControlOpen(fsFullPath("$S/gevr_texprobe.txt"), "r");
            unsigned probe = 0;
            if (pf != nullptr) {
                if (fscanf(pf, "%x", &probe) != 1) probe = 0;
                fclose(pf);
            }
            if (probe != s_tpProbe) sysLogPrintf(LOG_NOTE, "texprobe: watching %08X", probe);
            s_tpProbe = probe;
        }
    }
}
#endif

/* A block-sized picture's width and height cut to its tile's masks (import_texture). */
static void gevr_cap_to_mask(uint8_t masks, uint8_t maskt, uint32_t& w, uint32_t& h) {
    if (masks != 0 && masks < 16 && (1u << masks) < w) w = 1u << masks;
    if (maskt != 0 && maskt < 16 && (1u << maskt) < h) h = 1u << maskt;
}

static void import_texture(int i, int tile, bool is_rect) {
    LoadedTexture& loaded_texture = rdp.loaded_texture[rdp.texture_tile[tile].tmem];
    const uint8_t fmt = rdp.texture_tile[tile].fmt;
    const uint8_t siz = rdp.texture_tile[tile].siz;
    const uint32_t tex_flags = loaded_texture.tex_flags;
    const uint8_t palette_index = rdp.texture_tile[tile].palette;


    // D74 was tried here (keeping a LOD tile's own LOADBLOCK/LOADTILE source
    // instead of miplevel 0) and crashed the Dam on load: the importers size
    // their reads from SETTILESIZE, so a smaller preserved source runs off the
    // end of its mapping. Adopting it needs the reference's whole scheme,
    // where the loaded block sizes the read as well.
    if ((rdp.tex_lod && tile >= rdp.first_tile_index + rdp.tex_detail) || !loaded_texture.addr) {
        // set up miplevel 0; also acts as a catch-all for when .addr is NULL because my texture loader sucks
        loaded_texture.addr = rdp.texture_to_load.addr;
    loaded_texture.src_fmt = rdp.texture_to_load.fmt; /* gepc-ref D229 */
        loaded_texture.line_size_bytes = rdp.texture_tile[tile].line_size_bytes;
        loaded_texture.full_image_line_size_bytes = rdp.texture_tile[tile].line_size_bytes;
        loaded_texture.full_size_bytes = loaded_texture.full_image_line_size_bytes * rdp.texture_tile[tile].height;
        loaded_texture.size_bytes = loaded_texture.line_size_bytes * rdp.texture_tile[tile].height;
        if (siz == G_IM_SIZ_32b) {
            // HACK: fixup 32-bit LODed texture height
            loaded_texture.size_bytes <<= 1;
            loaded_texture.full_size_bytes <<= 1;
        }
        loaded_texture.orig_size_bytes = loaded_texture.size_bytes;
    }

#ifdef GEVR
    /*
     * Bean stand-in tiles are 16x16. The decoded picture is the real size.
     * This has to run before the window-versus-block shrink, which would
     * otherwise collapse the tile to 16 and blow the UVs up.
     */
    {
        const uint8_t *beanRgba = nullptr;
        int beanW = 0, beanH = 0;
        const void *frameAddr = gevrBeanTextureFrame(loaded_texture.addr, g_GlobalTimer / 60.0f);
        /* Mods: Oddjob's hat loads its pictures the same way (gevr_oddjobhat.c) */
        if ((gevrBeanTexture(frameAddr, &beanRgba, &beanW, &beanH) || gevrHatTexture(frameAddr, &beanRgba, &beanW, &beanH))
            && beanRgba && beanW > 0 && beanH > 0) {
            /* UV normalization below uses the logical tile, not the 16x16
             * stand-in's byte count. Keep both axes in those same units. */
            loaded_texture.orig_size_bytes = rdp.texture_tile[tile].width
                * rdp.texture_tile[tile].height * G_IM_SIZ_16b_LINE_BYTES;
            TextureCacheKey key = { (const uint8_t *)frameAddr, {}, G_IM_FMT_RGBA, G_IM_SIZ_32b, 0, 0, 0 };
            key.width = (uint32_t)beanW;
            key.height = (uint32_t)beanH;
            if (gfx_texture_cache_lookup(i, key)) {
                loaded_texture.id_mask = 0;
                return;
            }
            /* mipmapped and trilinear like a pack image: Bean's foliage drawn far
             * smaller than its pictures sparkled and stair-stepped in the headset,
             * which no Anti-aliasing setting touched (2026-10-17) */
            GEVR_UPLOAD_HD(beanRgba, (uint32_t)beanW, (uint32_t)beanH);
            loaded_texture.id_mask = 0;
            return;
        }
    }
#endif

    /*
     * Upload what was loaded, not a window bigger than it.
     *
     * The importers size their reads from the SETTILESIZE window; gfx_sp_tri1
     * normalises UVs against the loaded block (below, per texel size). Where
     * the window is larger than the block the two disagree and the importer
     * reads past the image:
     *  - GE's water/sky quad offsets tile 1's uls/ult past lrs/lrt to move its
     *    sample point (sky.c, sub_GAME_7F09343C), so (lrs - uls + 4) / 4 wraps
     *    to ~65500 in the u16 width: SIGSEGV on the Dam's first frames.
     *  - The two-tile smoke/fire effect draws tile 1 (RGBA16, TMEM line 32 =
     *    16 texels) through a 56x56 window; the N64 repeats the 16-wide image
     *    with the tile mask. Reading 56-wide rows gave tiled, sheared blobs.
     * In both, uploading the loaded block is what the UVs already assume, and
     * WRAP repeats it as the RDP does. A window no larger than the block (the
     * normal case, and the 1x1 sentinel) is left alone.
     */
    {
        auto& t = rdp.texture_tile[tile];
        const bool negative = t.lrs < t.uls || t.lrt < t.ult;
        uint32_t line = t.line_size_bytes;
        if (line != 0 && loaded_texture.orig_size_bytes != 0
                && (negative || !loaded_texture.loaded_by_tile)) {
            uint32_t bw, bh = loaded_texture.orig_size_bytes / line;
            switch (t.siz) {
                case G_IM_SIZ_4b:  bw = line * 2; break;
                case G_IM_SIZ_8b:  bw = line; break;
                case G_IM_SIZ_16b: bw = line / 2; break;
                default:           bw = line / 2; bh /= 2; break; /* 32b: TMEM halves */
            }
            /* Nor past its tile's mask: the RDP wraps every coordinate at
             * 2^mask texels, so nothing past that row or column is ever
             * sampled. A block load can hold more than the picture - the
             * sky's water is a 32x32 CI8 with its mip levels and palette in
             * one 1456-byte block, 45 rows of 32 bytes - and those extra rows
             * were uploaded and wrapped into, mips, palette and the next
             * texture read as colour indices into stale TLUT entries: a band
             * of speckles across Frigate's water and garbage in Jungle's
             * clouds, changing colour from run to run (2026-10-19). */
            gevr_cap_to_mask(t.masks, t.maskt, bw, bh);
            /* Also the other way round: a block load whose rows are wider
             * than the window, because TMEM pads every row to 8 bytes. The
             * UVs above divide by the padded width, so uploading only the
             * window stretched the image and dropped its last texels -
             * IMAGE_SELECTFILE (122x18 IA8, 128-byte rows) lost half its
             * final E, the 5-wide 9mm ammo icon slid every row. Uploading
             * the padded block puts the image where the UVs look for it; the
             * padding columns are never sampled. */
            const bool padded = !loaded_texture.loaded_by_tile && bw > t.width
                    && loaded_texture.orig_size_bytes <= loaded_texture.size_bytes;
            if (bw != 0 && bh != 0 && (negative || padded || t.width > bw || t.height > bh)) {
                t.width = bw;
                t.height = bh;
                t.from_block = true;
            }
        } else if (negative) {
            t.width = 0;
            t.height = 0;
        }

        /*
         * "The padding columns are never sampled" holds only while the UVs stay
         * inside the window. On a clamped axis (G_TX_CLAMP, or a wrap with mask
         * 0, which gfx_dp_set_tile turns into a clamp) the RDP clamps at the
         * window's edge; GL clamps at the uploaded block's edge, so UVs past the
         * window read the padding. The PP7 silencer's back cap (texture 0x648,
         * 1x1 CI in an 8-byte row) has s up to ~5 texels: it sampled pad bytes
         * texAlignIndices never writes, as palette indices past its own palette
         * - leftover TLUT entries from the last world draw, a band whose colour
         * followed where Bond stood. gevr_upload_native fills the pad from the
         * window's edge texel, as the clamp would. Worked out afresh each import:
         * SETTILE can change the modes without a new SETTILESIZE.
         */
        t.clamp_w = t.clamp_h = 0;
        if (t.from_block && !negative) {
            const uint32_t ww = (t.lrs - t.uls + 4) / 4, wh = (t.lrt - t.ult + 4) / 4;
            if ((t.cms & G_TX_CLAMP) && !(t.cms & G_TX_MIRROR) && ww != 0 && ww < t.width) {
                t.clamp_w = ww;
            }
            if ((t.cmt & G_TX_CLAMP) && !(t.cmt & G_TX_MIRROR) && wh != 0 && wh < t.height) {
                t.clamp_h = wh;
            }
        }
    }

#ifdef GEVR
    /*
     * PORT probe. The AK draws with correct textures and the PP7 does not,
     * which points at colour-indexed textures and their palettes rather than
     * at either asset. Log each distinct CI texture once - format, size,
     * dimensions and the palette sources the cache is keyed on - so the two
     * weapons can be compared instead of guessed about.
     */
    if (fmt == G_IM_FMT_CI) {
        static const uint8_t *seen[24];
        static int nseen = 0;
        bool isnew = true;
        for (int k = 0; k < nseen; k++) {
            if (seen[k] == loaded_texture.addr) { isnew = false; break; }
        }
        if (isnew && nseen < 24) {
            seen[nseen++] = loaded_texture.addr;
            // palette is fixed TMEM storage: its address never identifies a TLUT.
            // Hash decoded contents as well, since a source address can be reused.
            uint32_t palette_hash = 2166136261u;
            for (unsigned k = 0; k < 256; ++k) {
                palette_hash = (palette_hash ^ rdp.palette[k]) * 16777619u;
            }
            sysLogPrintf(LOG_NOTE,
                "citex: addr=%p siz=%u pal_idx=%u pal_src0=%p pal_src1=%p pal_hash=%08x %ux%u line=%u bytes=%u palfmt=%u",
                (const void *) loaded_texture.addr, (unsigned) siz,
                (unsigned) palette_index,
                (const void *) rdp.palette_addrs[0],
                (const void *) rdp.palette_addrs[1], (unsigned) palette_hash,
                (unsigned) rdp.texture_tile[tile].width, (unsigned) rdp.texture_tile[tile].height,
                (unsigned) rdp.texture_tile[tile].line_size_bytes,
                (unsigned) loaded_texture.size_bytes, (unsigned) rdp.palette_fmt);
        }
    }
#endif

    const RawTexMetadata* metadata = &loaded_texture.raw_tex_metadata;
    const uint8_t* orig_addr = loaded_texture.addr;
    SUPPORT_CHECK(orig_addr);

#ifdef GEVR
    {   // the Show stats readout, drawn as one picture (bondview2.c gevrDrawStatsText)
        const uint8_t *picture = nullptr;
        int pictureW = 0, pictureH = 0;
        uint32_t pictureVersion = 0;
        // or a player's photos, or the FACE page's line-up picture (gevr_photo.c)
        const bool stats = gevrStatsPicture(orig_addr, &picture, &pictureW, &pictureH) != 0;
        const bool photo = !stats && gevrPhotoPicture(orig_addr, &picture, &pictureW, &pictureH, &pictureVersion);
        if (stats || photo) {
            TextureCacheKey key = { orig_addr, {}, G_IM_FMT_RGBA, G_IM_SIZ_32b, 0, 0, 0 };
            key.width = (uint32_t)pictureW;
            key.height = (uint32_t)pictureH;
            // a photo's version is in its key: a changed one is a new upload, whatever draws it
            // (a head's list, a portrait), its older ones let go
            key.ext_key = pictureVersion;
            if (photo && gfx_texture_cache.map.find(key) == gfx_texture_cache.map.end()) {
                gfx_texture_cache_delete(orig_addr);
            }
            if (!gfx_texture_cache_lookup(i, key)) {
                GEVR_UPLOAD(picture, (uint32_t)pictureW, (uint32_t)pictureH);
            }
            loaded_texture.id_mask = 0;
            return;
        }
    }
#endif
    // ---------------------------------------------------------
    // ---> LOAD MENU IMAGE COVER <---
    // ---------------------------------------------------------
#ifdef GEVR
    /*
     * A native texture Bean repaints (the briefing folder, gevr_bean_folder.c):
     * the model's own tile and UV normalisation stay, as the picture is padded
     * like the loaded block; only the texels change.
     */
    {
        const uint8_t *paint = nullptr;
        int paintW = 0, paintH = 0;
        if (gevrBeanIsEnabled() && gevrBeanRepaint(orig_addr, &paint, &paintW, &paintH)
                && paint && paintW > 0 && paintH > 0
                /* BeanFillTextures: a release picture no bigger than the cartridge's (the
                 * mission select's 68x44 stages) gives way to the HD pack's, if it has one */
                && !(VrBeanFillTextures && s_tpActive && paintW <= (int)rdp.texture_tile[tile].width
                     && paintH <= (int)rdp.texture_tile[tile].height && gevr_texpack_fills_repaint(tile, loaded_texture))) {
            ++s_beanPaintHits;
            TextureCacheKey key = { orig_addr, {}, G_IM_FMT_RGBA, G_IM_SIZ_32b, 0, 0, 0 };
            key.width = (uint32_t)paintW;
            key.height = (uint32_t)paintH;
            if (gfx_texture_cache_lookup(i, key)) {
                loaded_texture.id_mask = 0;
                return;
            }
            ++s_beanPaintUploads;
            GEVR_UPLOAD(paint, (uint32_t)paintW, (uint32_t)paintH);
            loaded_texture.id_mask = 0;
            return;
        }
    }
#endif
    int32_t menuImgW, menuImgH;
    uint8_t* hdImage = menuImageLoadReplacement(orig_addr, &menuImgW, &menuImgH);
    if (hdImage != nullptr) {
        // 1. Build a native cache key to bypass the texture pack system
        TextureCacheKey key = { orig_addr, {}, G_IM_FMT_RGBA, G_IM_SIZ_16b, 0, 0, 0 };

        // 2. Check if the image is already in the GPU
        if (gfx_texture_cache_lookup(i, key)) {
            menuImageFreeReplacement(hdImage);
            loaded_texture.id_mask = 0;
            return;
        }

        // 3. Otherwise, upload it to OpenGL
        GEVR_UPLOAD(hdImage, menuImgW, menuImgH);
        menuImageFreeReplacement(hdImage);
        loaded_texture.id_mask = 0;
        return;
    }
    // ---------------------------------------------------------

    TextureCacheKey key;
	uint8_t external = gevrBeanIsEnabled() ? 0 : loaded_texture.ext_key >> 7*8;

	if (!external) {
		if (fmt == G_IM_FMT_CI) {
			key = { orig_addr, {rdp.palette_addrs[0], rdp.palette_addrs[1]}, fmt, siz, palette_index, 0, 0 };
		} else {
			key = { orig_addr, {}, fmt, siz, palette_index, 0, 0 };
		}
	} else {
		key = { 0, {}, 0, 0, 0, loaded_texture.ext_key, loaded_texture.id_mask };
	}
    if (!external) {
        // D217 plus this renderer's tile-sized uploads: the same source can
        // be reinterpreted with different dimensions, pitch or TLUT contents.
        key.width = rdp.texture_tile[tile].width;
        key.height = rdp.texture_tile[tile].height;
        key.source_pitch = loaded_texture.loaded_by_tile
                ? loaded_texture.full_image_line_size_bytes : rdp.texture_tile[tile].line_size_bytes;
        key.swizzled = loaded_texture.tmem_swizzled;
        key.clamp = ((uint32_t)rdp.texture_tile[tile].clamp_w << 16) | rdp.texture_tile[tile].clamp_h;
        if (fmt == G_IM_FMT_CI) {
#ifdef GEVR
            key.palette_hash = gevr_palette_key_hash(siz, palette_index);
#else
            key.palette_hash = rdp.palette_hash;
#endif
            key.palette_fmt = rdp.palette_fmt;
        }
    }

    if (gfx_texture_cache_lookup(i, key)) {
        loaded_texture.id_mask = 0;
        return;
    }


    if (external) {
		uint8_t type = loaded_texture.type;
		uint16_t id = loaded_texture.id | loaded_texture.id_mask;
		uint32_t texnum = loaded_texture.texnum;

		uint32_t width, height;

        uint8_t *addr = extTexLoad(type, id, texnum, &width, &height);
        if (!addr) {
            // HD texture not ready yet: display the native N64 texture in the meantime.
            // idmask=0 so that the next cache lookup remains a "miss" until the HD
            // version is confirmed to be available.
            loaded_texture.id_mask = 0;

            if (loaded_texture.addr) {
                importTextureNative(tile, loaded_texture, is_rect);
            } else {
                // safety check: if even the native fallback doesn't have a valid address
                tex_upload_buffer[0] = 255; tex_upload_buffer[1] = 0;
                tex_upload_buffer[2] = 255; tex_upload_buffer[3] = 255;
                GEVR_UPLOAD(tex_upload_buffer, 1, 1);
            }
            return;
        }
        GEVR_UPLOAD(addr, width, height);
        return;
	}

#ifdef GEVR
    if (s_gevrCapDecode ? s_gevrCapIcon && gevr_capture_texpack(tile, loaded_texture)
                        : gevr_texpack_import(tile, loaded_texture, key)) {   // a model's capture: the native picture
        return;
    }
#endif
    importTextureNative(tile, loaded_texture, is_rect);
}

static void gfx_normalize_vector(float v[3]) {
    float s = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    v[0] /= s;
    v[1] /= s;
    v[2] /= s;
}

static void gfx_transposed_matrix_mul(float res[3], const float a[3], const float b[4][4]) {
    res[0] = a[0] * b[0][0] + a[1] * b[0][1] + a[2] * b[0][2];
    res[1] = a[0] * b[1][0] + a[1] * b[1][1] + a[2] * b[1][2];
    res[2] = a[0] * b[2][0] + a[1] * b[2][1] + a[2] * b[2][2];
}

static void calculate_normal_dir(const Light_t* light, float coeffs[3]) {
    const float light_dir[3] = { light->dir[0] / 127.f, light->dir[1] / 127.f, light->dir[2] / 127.f };

    gfx_transposed_matrix_mul(coeffs, light_dir, rsp.modelview_matrix_stack[rsp.modelview_matrix_stack_size - 1]);
    gfx_normalize_vector(coeffs);
}

/*
 * Stereo reflections (issue #30) key the sphere map's LookAt to the body's axes, handed
 * over in VIEW space (bondview2.c gevrReflectionAxisToView) so the camera's rotation in
 * the modelview cancels. That holds for props, drawn with the plain projection and the
 * camera in their modelview. The level's rooms are drawn with the camera folded into the
 * projection instead (bg.c: field_10E0, P = camera x projection) and only the room's own
 * matrix in the modelview, so their glass took the view-space axes as world ones and
 * twisted with every turn of the head: Facility's windows in the Diorama, "just like the
 * truck and guardhouse on Dam were before in VR mode" (owner, 2026-12-10). For a draw
 * under such a projection the reflection is figured through modelview x camera, the
 * camera taken out of that projection against the last plain one (C = P_cam P_plain^-1).
 * A plain projection has no camera column: P[0][1] = P[1][0] = P[0][3] = P[1][3] = 0.
 */
static bool s_gevrReflectWorld;      // the game's stereo view: LookAt keyed to the body (bondview2.c)
static bool s_gevrProjCamera;        // the projection loaded holds the camera
static bool s_gevrHavePlainProj;
static float s_gevrPlainProj[4][4];
static float s_gevrProjCameraMtx[4][4];

extern "C" void gfx_set_reflect_world(int on) { s_gevrReflectWorld = on != 0; }

static bool gevr_proj_is_plain(const float p[4][4]) {
    return p[0][1] == 0.0f && p[1][0] == 0.0f && p[0][3] == 0.0f && p[1][3] == 0.0f;
}

static bool gevr_mat4_invert(const float m[4][4], float out[4][4]) {
    float a[4][8];
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 8; c++) a[r][c] = c < 4 ? m[r][c] : (c - 4 == r ? 1.0f : 0.0f);
    for (int c = 0; c < 4; c++) {
        int piv = c;
        for (int r = c + 1; r < 4; r++)
            if (fabsf(a[r][c]) > fabsf(a[piv][c])) piv = r;
        if (!(fabsf(a[piv][c]) > 1e-12f)) return false;
        if (piv != c)
            for (int k = 0; k < 8; k++) { const float t = a[c][k]; a[c][k] = a[piv][k]; a[piv][k] = t; }
        const float inv = 1.0f / a[c][c];
        for (int k = 0; k < 8; k++) a[c][k] *= inv;
        for (int r = 0; r < 4; r++) {
            if (r == c) continue;
            const float f = a[r][c];
            if (f != 0.0f)
                for (int k = 0; k < 8; k++) a[r][k] -= f * a[c][k];
        }
    }
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 4; c++) out[r][c] = a[r][c + 4];
    return true;
}

static void gfx_matrix_mul(float res[4][4], const float a[4][4], const float b[4][4]);

// a projection loaded (gfx_sp_matrix): plain, or the camera x projection of the rooms
static void gevr_reflect_note_projection(const float p[4][4]) {
    const bool wasCamera = s_gevrProjCamera;
    if (gevr_proj_is_plain(p)) {
        memcpy(s_gevrPlainProj, p, sizeof(s_gevrPlainProj));
        s_gevrHavePlainProj = true;
        s_gevrProjCamera = false;
    } else {
        float inv[4][4];
        s_gevrProjCamera = s_gevrHavePlainProj && gevr_mat4_invert(s_gevrPlainProj, inv);
        if (s_gevrProjCamera) gfx_matrix_mul(s_gevrProjCameraMtx, p, inv);
    }
    if (s_gevrReflectWorld && (s_gevrProjCamera || wasCamera)) rsp.lights_changed = true;
}

// the modelview the stereo reflection is figured through: the view's, camera included
static const float (*gevr_reflect_mv(float tmp[4][4]))[4] {
    const float (*mv)[4] = rsp.modelview_matrix_stack[rsp.modelview_matrix_stack_size - 1];
    if (!s_gevrReflectWorld || !s_gevrProjCamera) return mv;
    gfx_matrix_mul(tmp, mv, s_gevrProjCameraMtx);
    return tmp;
}

static void calculate_lookat_dir(const Light_t* light, float coeffs[3]) {
    const float light_dir[3] = { light->dir[0] / 127.f, light->dir[1] / 127.f, light->dir[2] / 127.f };
    float tmp[4][4];
    gfx_transposed_matrix_mul(coeffs, light_dir, gevr_reflect_mv(tmp));
    gfx_normalize_vector(coeffs);
}

static void calculate_normal_dir(const struct NormalColor *vcn, float coeffs[3]) {
    const float light_dir[3] = { vcn->x / 127.f, vcn->y / 127.f, vcn->z / 127.f };

    gfx_transposed_matrix_mul(coeffs, light_dir, rsp.modelview_matrix_stack[rsp.modelview_matrix_stack_size - 1]);
    gfx_normalize_vector(coeffs);
}

/*
 * DAB G_ENVMAP_EXT (gfx_opengl.cpp): a Bean reflection is the view ray
 * reflected in the normal, on the mirror sphere its map was built as, at
 * r.xy / (2 |r + (0,0,1)|) + 1/2. The normal alone gave every vertex of a flat
 * pane the same texel: the guard tower's windows were one colour that jumped
 * as the head moved (user, 2026-10-14). Straight ahead it is the old lookup.
 * The frame, in model space: the texgen lookat's right and up, the view's back
 * axis and the camera's position (the modelview inverted).
 */
static void gevr_reflect_frame(float f[4][3]) {
    float mvCam[4][4];   // a room under the camera's projection: its modelview x the camera
    const float (*m)[4] = gevr_reflect_mv(mvCam);
    calculate_lookat_dir(&rsp.lookat[0], f[0]);
    calculate_lookat_dir(&rsp.lookat[1], f[1]);
    const float back[3] = { 0.0f, 0.0f, 1.0f };
    gfx_transposed_matrix_mul(f[2], back, m);
    gfx_normalize_vector(f[2]);
    // the model point the modelview takes to the eye: p M3 + t = 0
    const float a = m[0][0], b = m[0][1], c = m[0][2], d = m[1][0], e = m[1][1], g = m[1][2],
                h = m[2][0], i = m[2][1], k = m[2][2];
    const float det = a * (e * k - g * i) - b * (d * k - g * h) + c * (d * i - e * h);
    if (!(fabsf(det) > 1e-12f)) {
        f[3][0] = f[3][1] = f[3][2] = 0.0f;
        return;
    }
    const float inv[3][3] = { { (e * k - g * i) / det, (c * i - b * k) / det, (b * g - c * e) / det },
                              { (g * h - d * k) / det, (a * k - c * h) / det, (c * d - a * g) / det },
                              { (d * i - e * h) / det, (b * h - a * i) / det, (a * e - b * d) / det } };
    for (int col = 0; col < 3; col++)
        f[3][col] = -(m[3][0] * inv[0][col] + m[3][1] * inv[1][col] + m[3][2] * inv[2][col]);
}

/*
 * Fog by distance (GEVR_ROOM_RADIAL) from clip space. GoldenEye loads its
 * camera into the projection (P = camera x projection, see the decal note in
 * gfx_sp_matrix), and the camera is a rotation: the length of each of P's
 * columns over its top three rows is the projection's own scale for clip x,
 * y and w. A vertex's distance from the eye in w's units is then
 * sqrt((x kx)^2 + (y ky)^2 + w^2), kx and ky being w's scale over x's and
 * y's; the projection is symmetric (the headset's head projection too), so
 * clip x and y are the eye's x and y scaled.
 */
static void gevr_fog_radial_scale(float k[2]) {
    float s[4];
    for (int c = 0; c < 4; c++)
        s[c] = sqrtf(rsp.P_matrix[0][c] * rsp.P_matrix[0][c] + rsp.P_matrix[1][c] * rsp.P_matrix[1][c] +
                     rsp.P_matrix[2][c] * rsp.P_matrix[2][c]);
    k[0] = s[0] > 1e-9f ? s[3] / s[0] : 0.0f;
    k[1] = s[1] > 1e-9f ? s[3] / s[1] : 0.0f;
}

static void gevr_reflect_uv(const float f[4][3], const float pos[3], const float normal[3], float uv[2]) {
    float e[3] = { pos[0] - f[3][0], pos[1] - f[3][1], pos[2] - f[3][2] };
    const float el = sqrtf(e[0] * e[0] + e[1] * e[1] + e[2] * e[2]);
    for (int k = 0; k < 3; k++) e[k] = el > 1e-6f ? e[k] / el : -f[2][k];
    const float en = e[0] * normal[0] + e[1] * normal[1] + e[2] * normal[2];
    float r[3], q[3];
    for (int k = 0; k < 3; k++) r[k] = e[k] - 2.0f * en * normal[k];
    for (int a = 0; a < 3; a++) q[a] = r[0] * f[a][0] + r[1] * f[a][1] + r[2] * f[a][2];
    const float m = 2.0f * sqrtf(q[0] * q[0] + q[1] * q[1] + (q[2] + 1.0f) * (q[2] + 1.0f));
    for (int a = 0; a < 2; a++) uv[a] = m > 1e-6f ? clampf(q[a] / m + 0.5f, 0.0f, 1.0f) : 0.5f;
}

static void gfx_matrix_mul(float res[4][4], const float a[4][4], const float b[4][4]) {
    float tmp[4][4];
    for (int i = 0; i < 4; i++) {
        for (int j = 0; j < 4; j++) {
            tmp[i][j] = a[i][0] * b[0][j] + a[i][1] * b[1][j] + a[i][2] * b[2][j] + a[i][3] * b[3][j];
        }
    }
    memcpy(res, tmp, sizeof(tmp));
}


// Temporary menu-only probe, sampled once per menu per process.
static bool gevrMenuTrace;
static uint32_t gevrMenuSeen;
static unsigned gevrMenuVertices, gevrMenuTriangles, gevrMenuClipped, gevrMenuCulled;

/*
 * Frames between game ticks (gevr_interp.h, docs/high-refresh.md). While the
 * game names a prop (G_NOOP GEVR_INTERP_TAG_PROP), each modelview matrix is a
 * slot: the prop's placement, paired with its own a tick earlier. The slot of
 * each level of the modelview stack follows the stack; a vertex keeps the slot
 * it was loaded under, so a redraw moves each corner with its own joint. The
 * frame drawn now shows each slot where the delayed timeline has it: its
 * model x projection is corrected in the view's eye space.
 */
static void gevr_interp_fix_mp(void) {
    const float* f = gevrInterpTickFix(s_interpSlot);
    if (f == nullptr) {
        return;
    }
    float p00, p11, proj[16];
    gevrInterpSlotProjection(s_interpSlot, &p00, &p11);
    // the slot's view's projection: split screen's views each have their own
    const bool own = gevrInterpViewProjection(gevrInterpView(), proj) != 0;
    const float p22 = own ? proj[10] : g_viProjectionMatrixF[2][2], p32 = own ? proj[14] : g_viProjectionMatrixF[3][2];
    float e[3][4], d[3][4];   // model to eye, then to where it is shown
    for (int k = 0; k < 4; k++) {
        e[0][k] = rsp.MP_matrix[k][0] / p00;
        e[1][k] = rsp.MP_matrix[k][1] / p11;
        e[2][k] = -rsp.MP_matrix[k][3];
    }
    for (int i = 0; i < 3; i++) {
        for (int k = 0; k < 4; k++) {
            float v = k == 3 ? f[12 + i] : 0.0f;
            for (int j = 0; j < 3; j++) {
                v += f[j * 4 + i] * e[j][k];
            }
            d[i][k] = v;
        }
    }
    for (int k = 0; k < 4; k++) {
        rsp.MP_matrix[k][0] = p00 * d[0][k];
        rsp.MP_matrix[k][1] = p11 * d[1][k];
        rsp.MP_matrix[k][2] = p22 * d[2][k] + (k == 3 ? p32 : 0.0f);
        rsp.MP_matrix[k][3] = -d[2][k];
    }
}

/* after gfx_sp_matrix has set the matrix: the slot of the stack's top */
static void gevr_interp_matrix(uint8_t parameters, const int32_t* addr) {
    const int top = rsp.modelview_matrix_stack_size - 1;
    if (!(parameters & G_MTX_PROJECTION)) {
        int joint = -1;   // its place in the model's matrices (segment 3), whatever else the model hides
        const uintptr_t seg3 = segmentPointers[3], a = (uintptr_t)addr;
        if (seg3 != 0 && a >= seg3 && a < seg3 + 64 * 4096 && (a - seg3) % 64 == 0) {
            joint = (int)((a - seg3) / 64);
        }
        s_interpSlotStack[top] = gevrInterpMatrix(rsp.MP_matrix, joint);
    }
    s_interpSlot = s_interpSlotStack[top];
    gevr_interp_fix_mp();
}

/* a tag opened or closed: nothing loaded before it belongs to what follows */
static void gevr_interp_tag(uint32_t tag) {
    if (!gevrInterpEnabled()) return;   // off: nothing kept, nothing to split
    if ((tag & 0x8000u) != 0 && (int)(tag & 0xFFu) != gevrInterpView()) {
        gfx_flush();   // a view's draws are kept with its own camera (gfx_opengl.cpp gevr_cur_view)
    }
    gevrInterpTag(tag);
    memset(s_interpSlotStack, 0, sizeof(s_interpSlotStack));
    if (s_interpSlot != 0) {
        s_interpSlot = 0;
        gfx_matrix_mul(rsp.MP_matrix, rsp.modelview_matrix_stack[rsp.modelview_matrix_stack_size - 1], rsp.P_matrix);
    }
}

static void gfx_sp_matrix(uint8_t parameters, const int32_t* addr) {
    float matrix[4][4];

#ifndef GBI_FLOATS
    for (int i = 0; i < 4; i++) {
        for (int j = 0; j < 4; j += 2) {
            int32_t int_part = addr[i * 2 + j / 2];
            uint32_t frac_part = addr[8 + i * 2 + j / 2];
            matrix[i][j] = (int32_t)((int_part & 0xffff0000) | (frac_part >> 16)) / 65536.0f;
            matrix[i][j + 1] = (int32_t)((int_part << 16) | (frac_part & 0xffff)) / 65536.0f;
        }
    }
#else
    memcpy(matrix, addr, sizeof(matrix));
#endif

    // --- CUSTOM VR HIDE: INTERCEPTION ---
    bool is_hidden = false;
    if (matrix[0][3] > 1.5f) {
        matrix[0][3] = 0.0f;
        is_hidden = true;
    }
    // -------------------------------------

    if (parameters & G_MTX_PROJECTION) {
        if (parameters & G_MTX_LOAD) {
            memcpy(rsp.P_matrix, matrix, sizeof(matrix));
        } else {
            gfx_matrix_mul(rsp.P_matrix, matrix, rsp.P_matrix);
        }
        gevr_reflect_note_projection(rsp.P_matrix);
    } else { // G_MTX_MODELVIEW
        if ((parameters & G_MTX_PUSH) && rsp.modelview_matrix_stack_size < 11) {
            ++rsp.modelview_matrix_stack_size;
            memcpy(rsp.modelview_matrix_stack[rsp.modelview_matrix_stack_size - 1],
                   rsp.modelview_matrix_stack[rsp.modelview_matrix_stack_size - 2], sizeof(matrix));

            // Copy the hidden state from the previous floor
            rsp.modelview_hidden_stack[rsp.modelview_matrix_stack_size - 1] = rsp.modelview_hidden_stack[rsp.modelview_matrix_stack_size - 2];
            s_interpSlotStack[rsp.modelview_matrix_stack_size - 1] = s_interpSlotStack[rsp.modelview_matrix_stack_size - 2];
        }
        if (parameters & G_MTX_LOAD) {
            memcpy(rsp.modelview_matrix_stack[rsp.modelview_matrix_stack_size - 1], matrix, sizeof(matrix));

            // Apply the new signal
            rsp.modelview_hidden_stack[rsp.modelview_matrix_stack_size - 1] = is_hidden;
        } else {
            gfx_matrix_mul(rsp.modelview_matrix_stack[rsp.modelview_matrix_stack_size - 1], matrix,
                           rsp.modelview_matrix_stack[rsp.modelview_matrix_stack_size - 1]);

            // Combine the signal
            rsp.modelview_hidden_stack[rsp.modelview_matrix_stack_size - 1] |= is_hidden;
        }
        rsp.lights_changed = 1;
    }

    gfx_matrix_mul(rsp.MP_matrix, rsp.modelview_matrix_stack[rsp.modelview_matrix_stack_size - 1], rsp.P_matrix);
    if (!s_gevrCapture) gevr_interp_matrix(parameters, addr);   // a watch capture moves nothing
    {
        /*
         * gfx_opengl.cpp's decal band scales a view-space distance by the
         * projection's depth offset (clip z = A * z_view + B). GoldenEye loads
         * its camera into the projection matrix, so P_matrix is camera x
         * projection and P[3][2] mixes B with the camera's translation (275
         * against B = -10 at the Dam, measured) - the band pushed decals the
         * wrong way by a camera-dependent amount: holes and stripes cut off,
         * garbled or gone as you moved. The camera part is a rotation and
         * translation, so each of the top rows holds P[r][3] = -c and
         * P[r][2] = A * c for its camera column c: A = -P[r][2] / P[r][3],
         * then B = P[3][2] + A * P[3][3]. A plain projection gives B = P[3][2].
         */
        extern float gfx_decal_proj_z;
        int best = -1;
        float bestW = 0.0f;
        for (int r = 0; r < 3; r++) {
            if (fabsf(rsp.P_matrix[r][3]) > bestW) {
                bestW = fabsf(rsp.P_matrix[r][3]);
                best = r;
            }
        }
        if (best >= 0 && bestW > 1e-6f) {
            const float a = -rsp.P_matrix[best][2] / rsp.P_matrix[best][3];
            gfx_decal_proj_z = rsp.P_matrix[3][2] + a * rsp.P_matrix[3][3];
        } else {
            gfx_decal_proj_z = rsp.P_matrix[3][2];
        }
    }
    if (gevrMenuTrace && gevrMenuVertices == 0) {
        for (int i = 0; i < 4; ++i) {
            vr_log("menubg-rsp: matrix row%d M=(%g,%g,%g,%g) P=(%g,%g,%g,%g)", i,
                matrix[i][0], matrix[i][1], matrix[i][2], matrix[i][3],
                rsp.P_matrix[i][0], rsp.P_matrix[i][1], rsp.P_matrix[i][2], rsp.P_matrix[i][3]);
        }
    }
}



static void gfx_sp_pop_matrix(uint32_t count) {
    while (count--) {
        /*
         * Floor the stack at one entry. gfx_sp_reset starts it at 1 and every
         * user indexes [size - 1] unchecked, so letting a pop reach 0 turns
         * the next G_MTX into a 64-byte write at index -1 - which lands on
         * tex_upload_buffer, the static declared immediately before rsp.
         *
         * That is how a display list popping more than it pushes surfaced:
         * not as a wrong matrix, but as the texture upload pointer becoming
         * 0x3f800000c3563fc0 - a matrix row, 1.0f then -214.25f - and
         * palette_to_rgba32 faulting on the store.
         *
         * The RSP always has a current modelview matrix, so clamping matches
         * the hardware. The imbalance is still a defect in the game's own
         * display list, so report it once rather than hide it.
         */
        if (rsp.modelview_matrix_stack_size > 1) {
            --rsp.modelview_matrix_stack_size;
            if (rsp.modelview_matrix_stack_size > 0) {
                gfx_matrix_mul(rsp.MP_matrix,
                               rsp.modelview_matrix_stack[rsp.modelview_matrix_stack_size - 1],
                               rsp.P_matrix);
                s_interpSlot = s_interpSlotStack[rsp.modelview_matrix_stack_size - 1];
                gevr_interp_fix_mp();
            }
        } else {
            static bool reported = false;
            if (!reported) {
                reported = true;
                sysLogPrintf(LOG_WARNING,
                    "F3D: G_POPMTX on an empty modelview stack - the display list pops more than it pushes");
            }
        }
    }
}



/*
 * Screen shape (VrScreenShape, vr_settings.cpp): every flat mode's 2D screen
 * (a phone, a PC window, the headset's virtual screen) at 4:3 or 16:9.
 * Fit window (VrScreenFit, a flat game's window only): a window wider than
 * 16:9 gets its own shape, up to GEVR_SCREEN_FIT_MAX; any other draws as
 * 16:9 does (port/include/gevr_screen_fit.h). It follows the window as it
 * is resized or the phone turns.
 * gevr_screen_shape_width: the target's width for a height, even.
 * portNativeAspect (port/include/hudaspect.h, gepc-ref D334): what the game
 * projects and lays its HUD out for while it builds this frame, the screen's
 * aspect when the frame goes to the 2D screen, else 0 (stereo).
 */
extern "C" int VrScreenShape;
extern "C" int VrScreenFit;
extern "C" float gevr_screen_shape_aspect(void)   // the loading screen's too (gevr_loading.cpp)
{
#ifdef GEVR_FLAT
    if (VrScreenFit && gfx_current_window_dimensions.width > 0 && gfx_current_window_dimensions.height > 0)
        return gevrScreenFitAspect((float)gfx_current_window_dimensions.width / (float)gfx_current_window_dimensions.height);
#endif
    return VrScreenShape == 1 ? 16.0f / 9.0f : 4.0f / 3.0f;
}
static uint32_t gevr_screen_shape_width(uint32_t h)
{
    return ((uint32_t)((float)h * gevr_screen_shape_aspect() + 0.5f) + 1u) & ~1u;
}
extern "C" float portNativeAspect(void)
{
#if (defined(ANDROID) && !defined(GEVR_MOBILE)) || defined(GEVR_PCVR)   /* the headset build: the Quest, PC VR */
    if (gevrVrScreenMode == 0) return 0.0f;   // stereo: the eyes' own projection
#endif
    return gevr_screen_shape_aspect();
}

// The 2D screen wider than 4:3 (Screen shape 16:9, every flat mode): a draw
// under a HUD aspect mode keeps the 4:3 canvas's proportions, anchored left,
// right or centre (gepc-ref D335). Stereo frames, game framebuffers and the
// 4:3 screen take x as it is.
static bool gfx_aspect_mode_applies(void) {
    return !fbActive && gevr_screen_pass && rsp.aspect_mode && gfx_current_dimensions.aspect_ratio > 1.3334f;
}

static float gfx_adjust_x_for_aspect_ratio(float x, float w = 1.f) {
    if (!gfx_aspect_mode_applies()) {
        return x;
    }
    return (rsp.aspect_ofs * w + x) * rsp.aspect_scale / gfx_current_dimensions.aspect_ratio;
}

/* The same mapping folded into a clip matrix, for the vertices the GPU
 * transforms itself: Bean's static meshes and skins (gevr_mesh_params, and
 * gevr_mesh_run_visible's cull). mp is a column per input coordinate, so
 * x_clip = mp[0] x + mp[4] y + mp[8] z + mp[12]; x' = (ofs w + x) k is linear
 * in x and w, so each column's x becomes (x + ofs w) k. Without it a Bean model
 * under an aspect mode spread the canvas across the whole 16:9 screen while
 * the text, the N64 models and the canvas scissor were pillarboxed: the legal
 * screen's Rare logo ran past the scissor on the headset (PC's GL 3.0 has no
 * GPU meshes, so it drew right there). */
static void gfx_adjust_mp_for_aspect_ratio(float mp[16]) {
    if (!gfx_aspect_mode_applies()) {
        return;
    }
    const float k = rsp.aspect_scale / gfx_current_dimensions.aspect_ratio;
    for (int c = 0; c < 4; c++) {
        mp[c * 4] = (mp[c * 4] + rsp.aspect_ofs * mp[c * 4 + 3]) * k;
    }
}

static void gfx_adjust_width_height_for_scale(uint32_t& width, uint32_t& height) {
    width = std::round(width * RATIO_Y);
    height = std::round(height * RATIO_Y);
    if (width == 0) {
        width = 1;
    }
    if (height == 0) {
        height = 1;
    }
}


struct GfxVtx {
    int16_t v[3];
    uint16_t flag;
    int16_t s, t;
    union {
        uint16_t colour;
        uint8_t cn[4];
    };
};

/*
 * The presentation camera's clip test (gfx_sp_tri1), once per loaded vertex
 * instead of once per triangle corner. Bean's lists share no vertices, and
 * the per-corner pass was about a third of fast3d's time on them (measured
 * offline on the Dam rooms). gevrPresentationClip (gevr_locomotion.c) is
 * affine in the clip position, clip' = A * clip + b, so A and b are composed
 * once per eye pass. Each slot keeps its presented position and outcodes;
 * the HUD markers, the both-views reject and the behind-the-eye rule are
 * gfx_sp_tri1's own. A slot not filled this way (a rectangle's, the sky's)
 * takes the per-corner path there, as before.
 */
static float s_gevrPresentA[4][4], s_gevrPresentB[4];
static bool s_gevrPresentReady;
static struct LoadedVertex s_gevrPresented[MAX_VERTICES + 4];
static bool s_gevrPresentedFresh[MAX_VERTICES + 4];

static void gevr_presentation_prepare(bool on) {
    memset(s_gevrPresentedFresh, 0, sizeof(s_gevrPresentedFresh));
    const float* P = &g_viProjectionMatrixF[0][0];
    const float* D = s_gevrPresentationDelta;
    s_gevrPresentReady = on && P[0] != 0.0f && P[5] != 0.0f;
    if (!s_gevrPresentReady) {
        return;
    }
    // gevrPresentationClip: c = (x / P[0], y / P[5], -w, 1), out = P * (D * c)
    for (int r = 0; r < 4; r++) {
        float k[4];
        for (int c = 0; c < 4; c++) {
            k[c] = 0.0f;
            for (int m = 0; m < 4; m++) {
                k[c] += P[m * 4 + r] * D[c * 4 + m];
            }
        }
        s_gevrPresentA[r][0] = k[0] / P[0];
        s_gevrPresentA[r][1] = k[1] / P[5];
        s_gevrPresentA[r][2] = 0.0f;
        s_gevrPresentA[r][3] = -k[2];
        s_gevrPresentB[r] = k[3];
    }
}

static void gfx_sp_vertex(size_t n_vertices, size_t dest_index, const Vtx* vertices, const GevrWorldVertex* world = nullptr) {
    GevrProfileSection profile(GEVR_TIME_VERTEX);
#ifdef GEVR
    /* G_VTX's count comes from its byte length (up to 4095 vertices); a hack's list
     * asking past the buffer loads what fits, as the RSP's DMA into its buffer would */
    if (dest_index >= MAX_VERTICES || n_vertices > MAX_VERTICES - dest_index) {
        /* GoldenEye and the built-in campaigns: v0.6.4 wrote past the buffer; a fatal now */
        sysFatalUnlessHack("a display list loads %u vertices at %u; the vertex buffer holds %d",
                           (unsigned)n_vertices, (unsigned)dest_index, MAX_VERTICES);
        static bool said;
        if (!said) {
            said = true;
            sysLogHackData("a display list loads %u vertices at %u; the vertex buffer holds %d, the rest are dropped",
                           (unsigned)n_vertices, (unsigned)dest_index, MAX_VERTICES);
        }
        if (dest_index >= MAX_VERTICES) {
            return;
        }
        n_vertices = MAX_VERTICES - dest_index;
    }
#endif
    gevr_perf_verts += (uint32_t)n_vertices;

    const bool probe = s_surfaceSampleFrame && (rsp.geometry_mode & G_LIGHTING)
        && (rsp.geometry_mode & G_TEXTURE_GEN) && s_surfaceVertexBatches < 4;
    if (probe) ++s_surfaceVertexBatches;
    float reflectFrame[4][3];   // gevr_reflect_frame, once a batch
    bool haveReflectFrame = false;
    float fogRadial[2] = { 0.0f, 0.0f };   // GEVR_ROOM_RADIAL's scales, once a batch
    bool haveFogRadial = false;
    for (size_t i = 0; i < n_vertices; i++, dest_index++) {
        Vtx packed = {};
        if (world) {
            memcpy(packed.v.tc,world[i].tc,sizeof(packed.v.tc));
            memcpy(packed.v.cn,world[i].rgba,4);
        }
        const struct GfxVtx* v = (const struct GfxVtx*)(world ? &packed : &vertices[i]);
        const float position[3] = {world ? world[i].p[0] : (float)v->v[0],
                                  world ? world[i].p[1] : (float)v->v[1],
                                  world ? world[i].p[2] : (float)v->v[2]};
        struct LoadedVertex* d = &rsp.loaded_vertices[dest_index];
        d->slot = s_interpSlot;

        float x = position[0] * rsp.MP_matrix[0][0] + position[1] * rsp.MP_matrix[1][0] + position[2] * rsp.MP_matrix[2][0] + rsp.MP_matrix[3][0];
        float y = position[0] * rsp.MP_matrix[0][1] + position[1] * rsp.MP_matrix[1][1] + position[2] * rsp.MP_matrix[2][1] + rsp.MP_matrix[3][1];
        float z = position[0] * rsp.MP_matrix[0][2] + position[1] * rsp.MP_matrix[1][2] + position[2] * rsp.MP_matrix[2][2] + rsp.MP_matrix[3][2];
        float w = position[0] * rsp.MP_matrix[0][3] + position[1] * rsp.MP_matrix[1][3] + position[2] * rsp.MP_matrix[2][3] + rsp.MP_matrix[3][3];
        if (gevrMenuTrace) {
            if (gevrMenuVertices < 8) {
                vr_log("menubg-rsp: v=(%d,%d,%d) rgba=(%u,%u,%u,%u) clip=(%g,%g,%g,%g)",
                    v->v[0], v->v[1], v->v[2], v->cn[0], v->cn[1], v->cn[2], v->cn[3], x,y,z,w);
            }
            ++gevrMenuVertices;
        }

        x = gfx_adjust_x_for_aspect_ratio(x, w);

		float U = v->s * (rsp.texture_scaling_factor.s + 1)/65536.0f;
		float V = v->t * (rsp.texture_scaling_factor.t + 1)/65536.0f;

        /*
         * GoldenEye's microcode keeps the Fast3D vertex: colour (or the normal,
         * under G_LIGHTING) and alpha sit in the vertex's last four bytes.
         * Perfect Dark's vertex holds a 16-bit index into a table loaded by
         * G_COL instead. GoldenEye never issues G_COL, so with no table loaded
         * the bytes are the colour; reading them as an index dereferenced
         * garbage off a null table on the very first vertex.
         */
        struct NormalColor inlineColour;
        const struct NormalColor *vcn;
        if (rsp.vertex_colors != nullptr) {
            vcn = &rsp.vertex_colors[v->colour >> 2];
        } else {
            inlineColour.r = v->cn[0];
            inlineColour.g = v->cn[1];
            inlineColour.b = v->cn[2];
            inlineColour.a = v->cn[3];
            vcn = &inlineColour;
        }

        if (rsp.geometry_mode & G_LIGHTING) {
            if (rsp.lights_changed) {
                for (int i = 0; i < rsp.current_num_lights - 1; i++) {
                    calculate_normal_dir(&rsp.current_lights[i], rsp.current_lights_coeffs[i]);
                }
                if (rsp.lookat_enabled) {
                    calculate_lookat_dir(&rsp.lookat[0], rsp.current_lookat_coeffs[0]);
                    calculate_lookat_dir(&rsp.lookat[1], rsp.current_lookat_coeffs[1]);
                }
                rsp.lights_changed = false;
            }

            int r = rsp.current_lights[rsp.current_num_lights - 1].col[0];
            int g = rsp.current_lights[rsp.current_num_lights - 1].col[1];
            int b = rsp.current_lights[rsp.current_num_lights - 1].col[2];

            for (int i = 0; i < rsp.current_num_lights - 1; i++) {
                float intensity = 0;
                intensity += vcn->x * rsp.current_lights_coeffs[i][0];
                intensity += vcn->y * rsp.current_lights_coeffs[i][1];
                intensity += vcn->z * rsp.current_lights_coeffs[i][2];
                intensity /= 127.0f;
                if (intensity > 0.0f) {
                    r += intensity * rsp.current_lights[i].col[0];
                    g += intensity * rsp.current_lights[i].col[1];
                    b += intensity * rsp.current_lights[i].col[2];
                }
            }

            d->color.r = r > 255 ? 255 : r;
            d->color.g = g > 255 ? 255 : g;
            d->color.b = b > 255 ? 255 : b;

            if (rsp.geometry_mode & G_TEXTURE_GEN) {
                float dotx = 0, doty = 0;
                if (rsp.lookat_enabled) {
                    dotx += vcn->x * rsp.current_lookat_coeffs[0][0];
                    dotx += vcn->y * rsp.current_lookat_coeffs[0][1];
                    dotx += vcn->z * rsp.current_lookat_coeffs[0][2];
                    doty += vcn->x * rsp.current_lookat_coeffs[1][0];
                    doty += vcn->y * rsp.current_lookat_coeffs[1][1];
                    doty += vcn->z * rsp.current_lookat_coeffs[1][2];
                    dotx /= 127.0f;
                    doty /= 127.0f;
                } else {
                    float tvcn[3];
                    calculate_normal_dir(vcn, tvcn);
                    dotx = tvcn[0];
                    doty = tvcn[1];
                }

                dotx = clampf(dotx, -1.0f, 1.0f);
                doty = clampf(doty, -1.0f, 1.0f);

                if (rsp.geometry_mode & G_TEXTURE_GEN_LINEAR) {
                    // Not sure exactly what formula we should use to get accurate values
                    /*dotx = (2.906921f * dotx * dotx + 1.36114f) * dotx;
                    doty = (2.906921f * doty * doty + 1.36114f) * doty;
                    dotx = (dotx + 1.0f) / 4.0f;
                    doty = (doty + 1.0f) / 4.0f;*/
                    dotx = acosf(-dotx) /* M_PI */ / 4.0f;
                    doty = acosf(-doty) /* M_PI */ / 4.0f;
                } else {
                    dotx = (dotx + 1.0f) / 4.0f;
                    doty = (doty + 1.0f) / 4.0f;
                }

                U = (int32_t)(dotx * rsp.texture_scaling_factor.s);
                V = (int32_t)(doty * rsp.texture_scaling_factor.t);
                if (probe && i < 3) {
                    const float (*m)[4] = rsp.modelview_matrix_stack[rsp.modelview_matrix_stack_size - 1];
                    sysLogPrintf(LOG_NOTE, "surface30: reflection us=%llu batch=%u src=%p i=%u normal=%d,%d,%d uv=%.4f,%.4f mode=%08x look=%d scale=%u,%u lookX=%.6g,%.6g,%.6g lookY=%.6g,%.6g,%.6g mv=%.6g,%.6g,%.6g/%.6g,%.6g,%.6g/%.6g,%.6g,%.6g",
                        (unsigned long long)s_surfaceSampleUs, s_surfaceVertexBatches, (const void*)vertices, (unsigned)i,
                        vcn->x, vcn->y, vcn->z, U, V, rsp.geometry_mode, rsp.lookat_enabled,
                        rsp.texture_scaling_factor.s, rsp.texture_scaling_factor.t,
                        rsp.current_lookat_coeffs[0][0], rsp.current_lookat_coeffs[0][1], rsp.current_lookat_coeffs[0][2],
                        rsp.current_lookat_coeffs[1][0], rsp.current_lookat_coeffs[1][1], rsp.current_lookat_coeffs[1][2],
                        m[0][0], m[0][1], m[0][2], m[1][0], m[1][1], m[1][2], m[2][0], m[2][1], m[2][2]);
                }
            }
        } else {
            if (vcn != nullptr) {
                d->color.r = vcn->r;
                d->color.g = vcn->g;
                d->color.b = vcn->b;
            } else {
                // Valeurs de repli par défaut pour éviter le crash (ex: noir ou blanc)
                d->color.r = 255;
                d->color.g = 255;
                d->color.b = 255;
            }
        }

        if (s_beanVertexTint && s_beanVertexTintStride >= sizeof(GevrVertexTint)) {
            const auto *tint = (const GevrVertexTint *)(s_beanVertexTint + i*s_beanVertexTintStride);
            uint8_t *rgb = &d->color.r;
            for (int k=0;k<3;k++) rgb[k] = (tint->unlit || !(rsp.geometry_mode & G_LIGHTING)) ? tint->rgba[k] :
                (uint8_t)((unsigned)rgb[k]*tint->rgba[k]/255);
        }

        d->u = U;
        d->v = V;
        if(s_beanNormalTex1) {
            const float *n=world ? world[i].normal : nullptr;
            float normal[3]={n ? n[0] : (float)vcn->x/127,
                             n ? n[1] : (float)vcn->y/127,
                             n ? n[2] : (float)vcn->z/127};
            float length=sqrtf(normal[0]*normal[0]+normal[1]*normal[1]+normal[2]*normal[2]);
            for(int k=0;k<3;k++) normal[k]=length>1e-6f ? normal[k]/length : 0;
            if(!haveReflectFrame) { gevr_reflect_frame(reflectFrame); haveReflectFrame=true; }
            gevr_reflect_uv(reflectFrame,position,normal,d->normal_uv);
        }

        // trivial clip rejection
        //
        // The bounds are widened by however far the per-eye shear can carry a
        // vertex back into view (zero outside VR). Being generous here only
        // costs a few triangles the GPU then clips; being tight drops geometry
        // the headset can see, in a strip down the outer edge of each eye.
        const float aw = fabsf(w);
        const float mx = vr_clip_margin_x_const + vr_clip_margin_x_w * aw;
        const float my = vr_clip_margin_y_w * aw;

        d->clip_rej = 0;
        if (x < -w - mx) {
            d->clip_rej |= 1; // CLIP_LEFT
        }
        if (x > w + mx) {
            d->clip_rej |= 2; // CLIP_RIGHT
        }
        if (y < -w - my) {
            d->clip_rej |= 4; // CLIP_BOTTOM
        }
        if (y > w + my) {
            d->clip_rej |= 8; // CLIP_TOP
        }
        // if (z < -w) d->clip_rej |= 16; // CLIP_NEAR
        if (z * GEVR_FAR_DEPTH_SCALE > w) {   // past the squashed far plane (gfx_pc.h)
            d->clip_rej |= 32; // CLIP_FAR
        }

        // --- CUSTOM VR HIDE: MARKING ---
        if (rsp.modelview_hidden_stack[rsp.modelview_matrix_stack_size - 1]) {
            d->clip_rej |= 64;
        }
        // ---------------------------------

        d->x = x;
        d->y = y;
        d->z = z;
        d->w = w;

        if (rsp.geometry_mode & G_FOG) {
            if (fabsf(w) < 0.001f) {
                // To avoid division by zero
                w = 0.001f;
            }

            float winv = 1.0f / w;
            if (winv < 0.0f) {
                winv = std::numeric_limits<int16_t>::max();
            }

            float fogDepth = w;
            if (s_beanRoomFogLinear && s_beanRoomFogRadial) {
                if (!haveFogRadial) { gevr_fog_radial_scale(fogRadial); haveFogRadial = true; }
                fogDepth = sqrtf(x * fogRadial[0] * x * fogRadial[0] + y * fogRadial[1] * y * fogRadial[1] + w * w);
            }
            float fog_z = s_beanRoomFogLinear ? fogDepth * s_beanRoomFogLine[0] + s_beanRoomFogLine[1] :
                z * winv * rsp.fog_mul + rsp.fog_offset;
            /*
             * Bean's fog line is linear in w, so carried unclamped it is exact
             * at every pixel and the fragment clamps it (DAB
             * SHADER_OPT_FOG_LINEAR, worked out per fragment). Clamped here, a
             * big floor triangle whose far corner lies past the full fog lost
             * fog all along it. Both eyes as the flat screen: the stereo pass
             * clamped it, and its big faces' fog came in patches (#433
             * review). GoldenEye's own fog is redone per triangle in
             * gfx_sp_tri1 (gevr_n64_fog_tri). Fog Off: none.
             */
            d->fog = !gevr_fog_on() ? 0.0f : s_beanRoomFogLinear ? fog_z : clampf(fog_z, 0.f, 255.f);
        } else {
            d->fog = rdp.fog_color.a;
        }

        if (vcn != nullptr) {
            d->color.a = vcn->a;
        } else {
            d->color.a = 255;
        }
        if (s_beanFadeAlpha < 255) {
            d->color.a = (uint8_t)((d->color.a * s_beanFadeAlpha + 127) / 255);
        }

        if (s_gevrPresentReady) {   // otherwise no slot is fresh (gevr_presentation_prepare)
            s_gevrPresentedFresh[dest_index] = true;
            // only what gfx_sp_tri1's clip and winding tests read
            struct LoadedVertex* p = &s_gevrPresented[dest_index];
            p->x = d->x;
            p->y = d->y;
            p->z = d->z;
            p->w = d->w;
            p->clip_rej = d->clip_rej;
            const float wm1 = fabsf(d->w - 1.0f);
            if (!(wm1 == 0 || wm1 == 7 || wm1 == 8 || wm1 == 9)) { // not a HUD marker
                float c[4];
                for (int r = 0; r < 4; r++) {
                    c[r] = s_gevrPresentA[r][0] * d->x + s_gevrPresentA[r][1] * d->y +
                           s_gevrPresentA[r][3] * d->w + s_gevrPresentB[r];
                }
                const float paw = fabsf(c[3]);
                const float pmx = vr_clip_margin_x_const + vr_clip_margin_x_w * paw;
                const float pmy = vr_clip_margin_y_w * paw;
                uint8_t reject = 0;
                if (c[0] < -c[3] - pmx) reject |= 1;
                if (c[0] > c[3] + pmx) reject |= 2;
                if (c[1] < -c[3] - pmy) reject |= 4;
                if (c[1] > c[3] + pmy) reject |= 8;
                if (c[2] * GEVR_FAR_DEPTH_SCALE > c[3]) reject |= 32;
                p->x = c[0];
                p->y = c[1];
                p->z = c[2];
                p->w = c[3];
                p->clip_rej = (d->clip_rej & reject) | (d->clip_rej & 64);
                if (d->w < 0) {
                    p->clip_rej &= 64;
                }
            }
        }
    }
}


/* Water is already projected. Its float payload only bypasses the N64
 * vertex packing; texturing, perspective interpolation and blending still
 * use the ordinary triangle pipeline below. */
static void gfx_sp_sky_vertex(size_t count, const GevrSkyVertex *vertices) {
    SUPPORT_CHECK(count <= MAX_VERTICES);
    for (size_t i = 0; i < count; ++i) {
        auto &d = rsp.loaded_vertices[i];
        const auto &v = vertices[i];
        d.x = gfx_adjust_x_for_aspect_ratio(v.x, v.w);
        d.y = v.y;
        d.z = 0.0f;
        d.w = v.w;
        d.u = v.s * (rsp.texture_scaling_factor.s + 1) / 65536.0f;
        d.v = v.t * (rsp.texture_scaling_factor.t + 1) / 65536.0f;
        d.color = {v.rgba[0], v.rgba[1], v.rgba[2], v.rgba[3]};
        d.fog = rdp.fog_color.a;
        d.clip_rej = 0; // GPU clips the pre-projected sky at each eye's bounds
    }
}

static void gfx_sp_modify_vertex(uint16_t vtx_idx, uint8_t where, uint32_t val) {
    SUPPORT_CHECK(where == G_MWO_POINT_ST);

    int16_t s = (int16_t)(val >> 16);
    int16_t t = (int16_t)val;

    struct LoadedVertex* v = &rsp.loaded_vertices[vtx_idx];
    v->u = s;
    v->v = t;
}

static inline int gfx_lod_tile_offset(const int i) {
    if (gfx_detail_textures_enabled)
        return ((rdp.tex_lod && !rdp.tex_detail) ? 0 : i);
    return (rdp.tex_lod ? rdp.tex_detail : i);
}

// Signed area of the triangle as one eye sees it. eye_dx is that eye's clip-space
// IPD offset: the shader's shear is x' = x - ex - ey*w, and the constant ey drops
// out of the differences, so subtracting ex is the whole correction. Called with
// eye_dx == 0 outside VR, where it is the stock centre-camera cross product.
static inline float gfx_tri_signed_area(const struct LoadedVertex* v1, const struct LoadedVertex* v2,
                                        const struct LoadedVertex* v3, float eye_dx) {
    float dx1 = (v1->x - eye_dx) / (v1->w) - (v2->x - eye_dx) / (v2->w);
    float dy1 = v1->y / (v1->w) - v2->y / (v2->w);
    float dx2 = (v3->x - eye_dx) / (v3->w) - (v2->x - eye_dx) / (v2->w);
    float dy2 = v3->y / (v3->w) - v2->y / (v2->w);
    float cross = dx1 * dy2 - dy1 * dx2;

    if ((v1->w < 0) ^ (v2->w < 0) ^ (v3->w < 0)) {
        // If one vertex lies behind the eye, negating cross will give the correct result.
        // If all vertices lie behind the eye, the triangle will be rejected anyway.
        cross = -cross;
    }

    return cross;
}


// Detects whether the current model has a negative scale (mirroring) by checking
// the determinant of the active 3x3 rotation/scale matrix.
// GoldenEye: set between VR_CULL_MIRROR_BEGIN/END tags (the mirrored left arm).
static bool gevrCullMirror;
// GoldenEye: set between VR_CULL_OFF_BEGIN/END tags (the stereo first-person models).
static bool gevrCullOff;

static inline bool gfx_is_matrix_inverted() {
    /*
     * GoldenEye: never. The N64 RSP culls on screen-space winding alone, which
     * already includes any mirroring in the matrix, and the game compensates
     * itself: a flipped door (DOORFLAG_FLIP) is drawn through a mirrored matrix
     * with CULLMODE_FRONT (propobj.c), mirrored dual weapons pick their own cull
     * mode (gunfire.c). Flipping again for a negative determinant - a Perfect
     * Dark VR addition, absent from gepc-ref - double-corrected those: the
     * tunnel door at the Dam start showed its inside faces and lost its floor
     * edge, leaving a strip of sky colour along the wall.
     */
    return false;

    if (rsp.modelview_matrix_stack_size == 0) return false;

    const float (*m)[4] = rsp.modelview_matrix_stack[rsp.modelview_matrix_stack_size - 1];

    float det = m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1])
                - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0])
                + m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);

    return det < 0.0f;
}

/* Coverage-selected opaque surfaces ignore the combiner's alpha. The RDP
 * can use its memory blender for antialiasing without making the surface
 * translucent. Goldfinger's opaque rooms deliberately output zero alpha.
 * CVG_X_ALPHA still needs the combiner alpha for texture cutouts. */
static bool gfx_rdp_uses_combiner_alpha(uint32_t mode) {
    if ((mode & ALPHA_CVG_SEL) && !(mode & CVG_X_ALPHA) &&
        (mode & (3U << G_MDSFT_ALPHACOMPARE)) == G_AC_NONE) return false;
    return (mode & CVG_X_ALPHA) ||
        ((mode & (3U << 20)) == (G_BL_CLR_MEM << 20) &&
         (mode & (3U << 16)) == (G_BL_1MA << 16));
}

/*
 * Static meshes (gevr_static_mesh.h): gfx_sp_tri1 probed (s_gevrMeshProbe) sets
 * up the GL state for a run exactly as for its first triangle, then keeps what
 * each vertex's floats are made of here, instead of drawing (gevr_mesh_draw_run).
 */
static bool s_gevrMeshProbe;
static struct {
    bool ok;
    struct ColorCombiner* comb;
    bool use_alpha, use_fog, use_grayscale;
    uint8_t num_inputs;
    bool used_textures[2];
    uint32_t tex_width[2], tex_height[2], tex_width2[2], tex_height2[2];
    bool tex_from_block[2];
    struct GfxClipParameters clip;
} s_gevrMeshState;

static void gevr_bean_transform(int t, float matrix[6]);

/* k / 255.0f for every byte, as gfx_sp_tri1 divided them per vertex */
static const struct By255 {
    float v[256];
    By255() { for (int k = 0; k < 256; k++) v[k] = k / 255.0f; }
    float operator[](int k) const { return v[k]; }
} s_by255;

enum { GEVR_INPUT_CONST, GEVR_INPUT_SHADE, GEVR_INPUT_SHADE_ALPHA, GEVR_INPUT_LOD, GEVR_INPUT_SLOW };
/*
 * What one combiner input reads, for gfx_sp_tri1's per-triangle setup: a
 * constant (out), the vertex's shade, its shade alpha, or the LOD guess. k is
 * 0 for the colour (out's three values), 1 for the alpha (out[0]). An input
 * that would read the scratch colour another case left behind is SLOW, and
 * the triangle takes the per-vertex switch, which does just that.
 */
static int gevr_input_source(int mux, int k, float out[3])
{
    float v = 0.0f;
    switch (mux) {
        // Note: CCMUX constants and ACMUX constants used here have same value, which is why this works
        // (except LOD fraction).
        case G_CCMUX_PRIMITIVE:
            if (k == 0) { out[0] = s_by255[rdp.prim_color.r]; out[1] = s_by255[rdp.prim_color.g]; out[2] = s_by255[rdp.prim_color.b]; return GEVR_INPUT_CONST; }
            v = s_by255[rdp.prim_color.a];
            break;
        case G_CCMUX_SHADE:
            return GEVR_INPUT_SHADE;
        case G_CCMUX_SHADE_ALPHA:
            if (k != 0) return GEVR_INPUT_SLOW;
            return GEVR_INPUT_SHADE_ALPHA;
        case G_CCMUX_ENVIRONMENT:
            if (k == 0) { out[0] = s_by255[rdp.env_color.r]; out[1] = s_by255[rdp.env_color.g]; out[2] = s_by255[rdp.env_color.b]; return GEVR_INPUT_CONST; }
            v = s_by255[rdp.env_color.a];
            break;
        case G_CCMUX_PRIMITIVE_ALPHA:
            if (k != 0) return GEVR_INPUT_SLOW;
            v = s_by255[rdp.prim_color.a];
            break;
        case G_CCMUX_ENV_ALPHA:
            if (k != 0) return GEVR_INPUT_SLOW;
            v = s_by255[rdp.env_color.a];
            break;
        case G_CCMUX_PRIM_LOD_FRAC:
            if (k != 0) return GEVR_INPUT_SLOW;
            v = s_by255[rdp.prim_lod_fraction];
            break;
        case G_CCMUX_LOD_FRACTION:
            if (rdp.other_mode_h & G_TL_LOD) return GEVR_INPUT_LOD;
            v = 1.0f;   // 255 / 255
            break;
        case G_ACMUX_PRIM_LOD_FRAC:
            if (k == 0) return GEVR_INPUT_SLOW;
            v = s_by255[rdp.prim_lod_fraction];
            break;
        default:
            break;   // zero
    }
    out[0] = out[1] = out[2] = v;
    return GEVR_INPUT_CONST;
}

/*
 * GoldenEye's fog as the cartridge works it out, on the flat screen (DAB
 * gfx_emit_tri3(), G_FOG_VERTEX_EXT): each corner's own factor from its own
 * z/w, clamped there, carried linearly across the screen as the RDP carries
 * shade alpha; and a triangle crossing the RSP's clip volume (behind the eye,
 * or past its guard band of twice the screen) first cut where the RSP cuts
 * it, so its new corners take the fog of where they stand. GoldenEye's floors
 * and cliffs are a few big triangles: carried with perspective, from corners
 * behind the camera given none (gfx_sp_vertex's 1/w clamp), the snow at
 * Bond's feet on Surface 2's pad 245 had 35 of fog where it now has 85. DAB
 * measured its model on the cartridge there: fog 76, 97, 123, 142 up the
 * screen; the model 81, 101, 122, 142.
 */
#define GEVR_RSP_CLIP_W 0.01f

static inline float gevr_rsp_clip_dist(const LoadedVertex* v, int k) {
    switch (k) {
        case 0: return v->w - GEVR_RSP_CLIP_W;   // the eye's plane
        case 1: return 2.0f * v->w + v->x;       // the guard band: left, right, bottom, top
        case 2: return 2.0f * v->w - v->x;
        case 3: return 2.0f * v->w + v->y;
        default: return 2.0f * v->w - v->y;
    }
}

static inline float gevr_n64_fog(const LoadedVertex* v) {
    const float w = v->w > GEVR_RSP_CLIP_W ? v->w : GEVR_RSP_CLIP_W;
    return clampf(v->z / w * rsp.fog_mul + rsp.fog_offset, 0.0f, 255.0f);
}

static void gevr_lerp_vertex(LoadedVertex* o, const LoadedVertex* p, const LoadedVertex* q, float t) {
    *o = *p;
    o->x = p->x + (q->x - p->x) * t;
    o->y = p->y + (q->y - p->y) * t;
    o->z = p->z + (q->z - p->z) * t;
    o->w = p->w + (q->w - p->w) * t;
    o->u = p->u + (q->u - p->u) * t;
    o->v = p->v + (q->v - p->v) * t;
    o->normal_uv[0] = p->normal_uv[0] + (q->normal_uv[0] - p->normal_uv[0]) * t;
    o->normal_uv[1] = p->normal_uv[1] + (q->normal_uv[1] - p->normal_uv[1]) * t;
    o->color.r = (uint8_t)(p->color.r + (q->color.r - p->color.r) * t + 0.5f);
    o->color.g = (uint8_t)(p->color.g + (q->color.g - p->color.g) * t + 0.5f);
    o->color.b = (uint8_t)(p->color.b + (q->color.b - p->color.b) * t + 0.5f);
    o->color.a = (uint8_t)(p->color.a + (q->color.a - p->color.a) * t + 0.5f);
    o->clip_rej = 0;
}

/* The triangle's pieces as a fan in out[], their count (under 3: nothing left) */
static int gevr_n64_fog_tri(LoadedVertex* const in3[3], LoadedVertex out[8]) {
    int outside = 0;
    for (int k = 0; k < 5; k++) {
        for (int i = 0; i < 3; i++) {
            if (gevr_rsp_clip_dist(in3[i], k) < 0.0f) {
                outside |= 1 << k;
            }
        }
    }
    LoadedVertex buf[8];
    LoadedVertex* poly = outside ? buf : out;
    poly[0] = *in3[0];
    poly[1] = *in3[1];
    poly[2] = *in3[2];
    if (!outside) {
        return 3;
    }
    // Sutherland-Hodgman, a plane at a time: three corners and five planes make at most eight
    LoadedVertex* src = buf;
    LoadedVertex* dst = out;
    int n = 3;
    for (int k = 0; k < 5 && n >= 3; k++) {
        if (!(outside & (1 << k))) {
            continue;
        }
        int m = 0;
        for (int i = 0; i < n; i++) {
            const LoadedVertex* p = &src[i];
            const LoadedVertex* q = &src[(i + 1) % n];
            const float dp = gevr_rsp_clip_dist(p, k);
            const float dq = gevr_rsp_clip_dist(q, k);
            if (dp >= 0.0f && m < 8) {
                dst[m++] = *p;
            }
            if ((dp >= 0.0f) != (dq >= 0.0f) && m < 8) {
                gevr_lerp_vertex(&dst[m++], p, q, dp / (dp - dq));
            }
        }
        n = m;
        LoadedVertex* t = src;
        src = dst;
        dst = t;
    }
    if (src != out) {
        for (int i = 0; i < n; i++) out[i] = src[i];
    }
    return n;
}

#ifdef GEVR
static int s_gevrCapTexCur = -2;    // the capture's texture for the next triangles, -2: decode it

/* one triangle of the watch's capture (s_gevrCapture): its texture decoded
 * natively when it changed, and its UVs as gfx_sp_tri1 normalises them */
static void gevr_capture_tri(const LoadedVertex *const v[3]) {
    if (s_gevrCapVerts.size() + 3 > GEVR_CAP_MAX_VERTS) return;
    {   // none of a part hidden by a collapsed matrix (the Touch pair's): it draws nothing, but its point would set the bounds
        const float ax = v[1]->x - v[0]->x, ay = v[1]->y - v[0]->y, az = v[1]->z - v[0]->z;
        const float bx = v[2]->x - v[0]->x, by = v[2]->y - v[0]->y, bz = v[2]->z - v[0]->z;
        const float cx = ay * bz - az * by, cy = az * bx - ax * bz, cz = ax * by - ay * bx;
        if (cx * cx + cy * cy + cz * cz == 0.0f) return;
    }
    ColorCombinerKey key;
    key.combine_mode = rdp.combine_mode;
    key.options = 0;
    const ColorCombiner *comb = gfx_lookup_or_create_color_combiner(key);
    int tex = -1;
    float scale[2] = { 0, 0 }, origin[2] = { 0, 0 }, size[2] = { 1, 1 };
    bool uvHalf = false, uvCentre = false;
    if (s_gevrCapIcon && !comb->used_textures[0]) return;   // the icon's black box under it (microcode_generation_ammo_related)
    if (comb->used_textures[0]) {
        const uint32_t tile = rdp.first_tile_index + gfx_lod_tile_offset(0);
        if (rdp.textures_changed[0] || s_gevrCapTexCur == -2) {
            const auto &t = rdp.texture_tile[tile];
            s_gevrCapTexFlags = ((t.cms & G_TX_CLAMP) ? 1 : 0) | ((t.cmt & G_TX_CLAMP) ? 2 : 0)
                              | ((t.cms & G_TX_MIRROR) ? 4 : 0) | ((t.cmt & G_TX_MIRROR) ? 8 : 0);
            s_gevrCapDecode = true;
            s_gevrCapTexNow = -1;
            import_texture(0, tile, false);
            s_gevrCapDecode = false;
            rdp.textures_changed[0] = false;
            s_gevrCapTexCur = s_gevrCapTexNow;
        }
        tex = s_gevrCapTexCur;
        const auto &t = rdp.texture_tile[tile];
        uint32_t line = t.line_size_bytes ? t.line_size_bytes : 1;
        uint32_t th = rdp.loaded_texture[t.tmem].orig_size_bytes / line;
        switch (t.siz) {
            case G_IM_SIZ_4b: line <<= 1; break;
            case G_IM_SIZ_8b: break;
            case G_IM_SIZ_16b: line /= G_IM_SIZ_16b_LINE_BYTES; break;
            case G_IM_SIZ_32b: line /= G_IM_SIZ_32b_LINE_BYTES; th /= 2; break;
        }
        uint32_t tw = line;
        if (t.from_block) gevr_cap_to_mask(t.masks, t.maskt, tw, th);
        size[0] = (float)(t.from_block ? tw : (uint32_t)(t.lrs - t.uls + 4) / 4);
        size[1] = (float)(t.from_block ? th : (uint32_t)(t.lrt - t.ult + 4) / 4);
        if (size[0] <= 0) size[0] = 1;
        if (size[1] <= 0) size[1] = 1;
        const int shift[2] = { t.shifts, t.shiftt };
        for (int a = 0; a < 2; a++) {
            float k = 1.0f / 32.0f;
            if (shift[a] != 0) k = shift[a] <= 10 ? k / (float)(1 << shift[a]) : k * (float)(1 << (16 - shift[a]));
            scale[a] = k;
        }
        origin[0] = t.uls / 4.0f;
        origin[1] = t.ult / 4.0f;
        uvHalf = !s_gevrCapIcon && !(rdp.other_mode_h & G_TP_PERSP);   // a rectangle's are whole, as gfx_sp_tri1 has them
        uvCentre = !s_gevrCapIcon && (rdp.other_mode_h & (3U << G_MDSFT_TEXTFILT)) != G_TF_POINT;
    }
    for (int i = 0; i < 3; i++) {
        GevrCapVert c;
        c.x = v[i]->x; c.y = v[i]->y; c.z = v[i]->z;
        float u = v[i]->u * scale[0] - origin[0], w = v[i]->v * scale[1] - origin[1];
        if (uvHalf) { u *= 0.5f; w *= 0.5f; }
        if (uvCentre) { u += 0.5f; w += 0.5f; }
        c.u = u / size[0];
        c.v = w / size[1];
        c.c[0] = v[i]->color.r; c.c[1] = v[i]->color.g; c.c[2] = v[i]->color.b; c.c[3] = v[i]->color.a;
        c.tex = (int16_t)tex;
        c.ch = s_gevrCapChar;
        s_gevrCapVerts.push_back(c);
    }
}
#endif

#ifdef GEVR
/*
 * Which axes a texture rectangle samples within one copy of its picture, 0..size
 * texels from the tile's origin: the RDP's samples never leave it, so its wrap
 * is never seen on the cartridge. gfx_sp_tri1 samples those axes clamped, and
 * the texture dump gives them clamped (s_tdOneCopy).
 */
static void gevr_rect_one_copy(const struct LoadedVertex* const* v, uint32_t tile, const float size[2], bool out[2]) {
    const auto& rt = rdp.texture_tile[tile];
    const int shift[2] = { rt.shifts, rt.shiftt };
    for (int a = 0; a < 2; a++) {
        float k = 1.0f / 32.0f;
        if (shift[a] != 0) {
            k = shift[a] <= 10 ? k / (float)(1 << shift[a]) : k * (float)(1 << (16 - shift[a]));
        }
        const float origin = (a == 0 ? rt.uls : rt.ult) / 4.0f;
        float lo = 1e30f, hi = -1e30f;
        for (int j = 0; j < 3; j++) {
            const float c = (a == 0 ? v[j]->u : v[j]->v) * k - origin;
            lo = std::min(lo, c);
            hi = std::max(hi, c);
        }
        out[a] = lo >= -1e-3f && hi <= size[a] + 1e-3f;
    }
}
#endif

static void gfx_sp_tri1(uint8_t vtx1_idx, uint8_t vtx2_idx, uint8_t vtx3_idx, bool is_rect) {
#ifdef GEVR
    if (s_gevrCapture) {   // the watch's capture: recorded, never drawn
        if (s_gevrCapRecord && (!is_rect || s_gevrCapIcon)) {
            const LoadedVertex *const v[3] = { &rsp.loaded_vertices[vtx1_idx], &rsp.loaded_vertices[vtx2_idx],
                                               &rsp.loaded_vertices[vtx3_idx] };
            gevr_capture_tri(v);
        }
        return;
    }
#endif
    GevrProfileSection profile(GEVR_TIME_CLIP);
    if (gevrMenuTrace) ++gevrMenuTriangles;
    struct LoadedVertex* v1 = &rsp.loaded_vertices[vtx1_idx];
    struct LoadedVertex* v2 = &rsp.loaded_vertices[vtx2_idx];
    struct LoadedVertex* v3 = &rsp.loaded_vertices[vtx3_idx];
    struct LoadedVertex* v_arr[3] = { v1, v2, v3 };
    /* Keep raw vertices for scope/replay, but test both the simulation and
     * presentation views. A triangle visible in either must reach the GPU. */
    LoadedVertex presented[3];
    const bool presentation = s_gevrPresentationOn && s_gevrPresentationHand < 0 && !gVrFlatPass;
    ++gevr_perf_tri_calls;
    if (presentation && s_gevrPresentedFresh[vtx1_idx] && s_gevrPresentedFresh[vtx2_idx] &&
        s_gevrPresentedFresh[vtx3_idx]) {
        // presented once per vertex by gfx_sp_vertex (gevr_presentation_prepare)
        v1 = &s_gevrPresented[vtx1_idx];
        v2 = &s_gevrPresented[vtx2_idx];
        v3 = &s_gevrPresented[vtx3_idx];
    } else if (presentation) {
        for (int i = 0; i < 3; i++) {
            presented[i] = *v_arr[i];
            const float clip[4] = {presented[i].x, presented[i].y, presented[i].z, presented[i].w};
            const float wm1 = fabsf(clip[3] - 1.0f);
            if (wm1 == 0 || wm1 == 7 || wm1 == 8 || wm1 == 9) continue; // HUD markers
            float p[4];
            gevrPresentationClip(s_gevrPresentationDelta, &g_viProjectionMatrixF[0][0], clip, p);
            presented[i].x = p[0]; presented[i].y = p[1]; presented[i].z = p[2]; presented[i].w = p[3];
            const float aw = fabsf(p[3]);
            const float mx = vr_clip_margin_x_const + vr_clip_margin_x_w * aw;
            const float my = vr_clip_margin_y_w * aw;
            uint8_t reject = 0;
            if (p[0] < -p[3] - mx) reject |= 1;
            if (p[0] > p[3] + mx) reject |= 2;
            if (p[1] < -p[3] - my) reject |= 4;
            if (p[1] > p[3] + my) reject |= 8;
            if (p[2] * GEVR_FAR_DEPTH_SCALE > p[3]) reject |= 32;
            presented[i].clip_rej = (v_arr[i]->clip_rej & reject) | (v_arr[i]->clip_rej & 64);
            if (clip[3] < 0) presented[i].clip_rej &= 64;
        }
        v1 = &presented[0]; v2 = &presented[1]; v3 = &presented[2];
    }

    // --- CUSTOM VR HIDE: SMART REMOVAL ---
    if ((v1->clip_rej & 64) && (v2->clip_rej & 64) && (v3->clip_rej & 64)) {
        if (gevrMenuTrace) ++gevrMenuClipped;
        return;
    }
    // -------------------------------------------------

    if ((rsp.extra_geometry_mode & G_NO_CLIPPING_EXT) == 0) {
        /*
         * gepc-ref D233: the outcodes set in gfx_sp_vertex are half-space
         * tests that only hold for w > 0. A vertex behind the camera flips
         * them, so a large floor or wall polygon next to the player could
         * AND to "all outside" and be dropped, leaving a hole onto the clear
         * colour (the solid blue strip along a wall at the Dam start). Leave
         * such triangles to GL's clipper, as the backface test below does.
         */
        const bool any_behind_camera = (v1->w < 0) || (v2->w < 0) || (v3->w < 0);
        if (!any_behind_camera && (v1->clip_rej & v2->clip_rej & v3->clip_rej)) {
            if (gevrMenuTrace) ++gevrMenuClipped;
            ++gevr_perf_clipped;
            // The whole triangle lies outside the visible area
            return;
        }
    }


    /*
     * Issue #24: under VR_CULL_OFF (the stereo hands and guns, seen from every
     * side) a face the display list would cull is still drawn, but a hair
     * farther away, so that a front face glued to it wins the depth test as
     * the N64's culling had it: the open fist has a white triangle back to
     * back with a skin one at the base of the index finger, and drawn first
     * it won the GL_LESS tie from every side.
     */
    /*
     * A decal is paint on its surface: facing away from both eyes, it is the
     * far side of something solid, and the RDP's tight decal depth test hid
     * it. Our decal band (gfx_opengl.cpp, 3 view units, ~15 cm on the Dam)
     * is wider than a gun barrel, so under VR_CULL_OFF a far-side decal drew
     * through the surface in front: GE-X's rocket launcher showed its
     * instructions through the barrel (user, 2026-10-16). Its list sets no
     * cull mode, so this doesn't wait for one.
     */
    if (gevrCullOff && (rdp.other_mode_l & ZMODE_DEC) == ZMODE_DEC) {
        bool away = true;
        for (int eye = 0; eye < (vr_cull_stereo ? 2 : 1) && away; eye++) {
            float cross = gfx_tri_signed_area(v1, v2, v3, vr_cull_eye_dx[eye]);
            if (gfx_is_matrix_inverted() != gevrCullMirror) cross = -cross;
            away = cross >= 0;   /* as G_CULL_BACK tests it below */
        }
        if (away) {
            static unsigned s_decalAway;
            if (s_decalAway++ == 0)
                sysLogPrintf(LOG_NOTE, "decal: back-facing decals culled in the stereo gun pass (list cull bits %x)",
                             (unsigned)(rsp.geometry_mode & G_CULL_BOTH));
            return;
        }
    }
    bool gevrBackFace = false;
    if ((rsp.geometry_mode & G_CULL_BOTH) != 0 && !(gevrCullOff && (rsp.geometry_mode & G_CULL_BOTH) == G_CULL_BOTH)) {
        if ((rsp.geometry_mode & G_CULL_BOTH) == G_CULL_BOTH) {
            if (gevrMenuTrace) ++gevrMenuCulled;
            // Why is this even an option?
            return;
        }

        const bool cull_front = ((rsp.geometry_mode & G_CULL_BOTH) == G_CULL_FRONT) != gevrCullMirror;

        // The two eyes do not agree about the winding of a triangle that is close
        // to edge-on, because their parallax is depth-dependent and so does not
        // cancel out of the cross product. Multiview gives us one vertex stream for
        // both views, so a triangle either survives for both eyes or for neither:
        // keep it if either eye sees its front. Where the eyes disagree the other
        // one is looking at a degenerate sliver, so drawing it there costs nothing.
        float cross = gfx_tri_signed_area(v1, v2, v3, vr_cull_eye_dx[0]);

        if (gfx_is_matrix_inverted()) {
            cross = -cross;
        }

        bool cull = cull_front ? (cross <= 0) : (cross >= 0);

        if (cull && vr_cull_stereo) {
            cross = gfx_tri_signed_area(v1, v2, v3, vr_cull_eye_dx[1]);

            if (gfx_is_matrix_inverted()) {
                cross = -cross;
            }

            cull = cull_front ? (cross <= 0) : (cross >= 0);
        }
        if (cull && presentation) {
            for (int eye = 0; eye < (vr_cull_stereo ? 2 : 1); eye++) {
                cross = gfx_tri_signed_area(v_arr[0], v_arr[1], v_arr[2], vr_cull_eye_dx[eye]);
                if (gfx_is_matrix_inverted()) cross = -cross;
                if (!(cull_front ? (cross <= 0) : (cross >= 0))) cull = false;
            }
        }

        if (cull && gevrCullOff) {
            gevrBackFace = true;
        } else if (cull) {
            if (gevrMenuTrace) ++gevrMenuCulled;
            return;
        }
    }

    bool depth_test = ((rsp.geometry_mode & G_ZBUFFER) == G_ZBUFFER || (rdp.other_mode_l & G_ZS_PRIM) == G_ZS_PRIM) &&
                      ((rdp.other_mode_h & G_CYC_1CYCLE) == G_CYC_1CYCLE || (rdp.other_mode_h & G_CYC_2CYCLE) == G_CYC_2CYCLE);
    bool depth_update = (rdp.other_mode_l & Z_UPD) == Z_UPD;
    bool depth_compare = (rdp.other_mode_l & Z_CMP) == Z_CMP;
    bool depth_source_prim = (rdp.other_mode_l & G_ZS_PRIM) == G_ZS_PRIM /* && gDP.primDepth.z == 1.0f */;
    uint16_t zmode = rdp.other_mode_l & ZMODE_DEC;
    if (s_painterAllowed && s_painterReachUnits && depth_test && depth_update && depth_compare && zmode != ZMODE_DEC) {
        /* a painter's section (gevr_model.h): its reach, from model units to the view's,
         * by how fast the model's coordinates move w (the view distance the push is in) */
        const float (*mp)[4] = rsp.MP_matrix;
        const float reach = (float)s_painterReachUnits
            * sqrtf(mp[0][3] * mp[0][3] + mp[1][3] * mp[1][3] + mp[2][3] * mp[2][3]);
        zmode |= GEVR_ZMODE_PAINTER;   /* not pulled as well */
        if (reach != s_painterReachSet) {
            GEVR_FLUSH_BECAUSE(GEVR_FLUSH_DEPTH);
            gfx_opengl_set_painter_reach(reach);
            s_painterReachSet = reach;
        }
    } else if (s_depthPull && zmode != ZMODE_DEC) zmode |= (uint16_t)(s_depthPull << GEVR_ZMODE_PULL_SHIFT);   /* VR_DEPTH_PULL_NEXT */
    uint16_t depth_mode = (depth_test ? 1 : 0) | (depth_update ? 2 : 0) | (depth_compare ? 4 : 0) | (depth_source_prim ? 8 : 0) | (zmode >> 6);

    if (depth_mode != rendering_state.depth_mode) {
        GEVR_FLUSH_BECAUSE(GEVR_FLUSH_DEPTH);
        gfx_rapi->set_depth_mode(depth_test, depth_update, depth_compare, depth_source_prim, zmode);
        rendering_state.depth_mode = depth_mode;
    }

    if (rdp.viewport_or_scissor_changed) {
        if (memcmp(&rdp.viewport, &rendering_state.viewport, sizeof(rdp.viewport)) != 0) {
            GEVR_FLUSH_BECAUSE(GEVR_FLUSH_VIEWPORT);
            gfx_rapi->set_viewport(rdp.viewport.x, rdp.viewport.y, rdp.viewport.width, rdp.viewport.height);
            rendering_state.viewport = rdp.viewport;
        }
        if (memcmp(&rdp.scissor, &rendering_state.scissor, sizeof(rdp.scissor)) != 0) {
            GEVR_FLUSH_BECAUSE(GEVR_FLUSH_SCISSOR);
            gfx_rapi->set_scissor(rdp.scissor.x, rdp.scissor.y, rdp.scissor.width, rdp.scissor.height);
            rendering_state.scissor = rdp.scissor;
        }
        rdp.viewport_or_scissor_changed = false;
    }

    uint64_t cc_options = 0;
    bool use_alpha = gfx_rdp_uses_combiner_alpha(rdp.other_mode_l);
    const bool use_fog = ((rdp.other_mode_l >> 30) == G_BL_CLR_FOG) || ((rdp.other_mode_l >> 26) == G_BL_A_FOG);
    const bool texture_edge = (rdp.other_mode_l & CVG_X_ALPHA) == CVG_X_ALPHA;
    const bool use_noise = (rdp.other_mode_l & (3U << G_MDSFT_ALPHACOMPARE)) == G_AC_DITHER;
    const bool use_2cyc = (rdp.other_mode_h & (3U << G_MDSFT_CYCLETYPE)) == G_CYC_2CYCLE;
    const bool alpha_threshold = (rdp.other_mode_l & (3U << G_MDSFT_ALPHACOMPARE)) == G_AC_THRESHOLD;
    const bool invisible = (rdp.other_mode_l & (3 << 24)) == (G_BL_0 << 24) && (rdp.other_mode_l & (3 << 20)) == (G_BL_CLR_MEM << 20);
    const bool use_grayscale = rdp.grayscale;
    const bool use_modulate = use_alpha && (rsp.extra_geometry_mode & G_MODULATE_EXT) != 0;
    const bool use_blur = (rdp.other_mode_h & (3U << G_MDSFT_TEXTFILT)) == G_TF_BLUR_EXT;

    if (texture_edge) {
        use_alpha = true;
    }

    if (s_beanReflectDiffuse) cc_options |= SHADER_OPT_REFLECT_DIFFUSE;
    if (use_alpha) {
        cc_options |= (uint64_t)SHADER_OPT_ALPHA;
    }
    if (use_fog) {
        cc_options |= (uint64_t)SHADER_OPT_FOG;
    }
    /*
     * GoldenEye's own fog (G_FOG, not Bean's line) on the flat screen, as the
     * cartridge has it: DAB's G_FOG_VERTEX_EXT, which its GoldenEye levels set
     * (env.c envStartFog). A static mesh run works its fog out in its shader.
     */
    const bool n64Fog = use_fog && gevr_fog_on() && gevr_screen_pass && (rsp.geometry_mode & G_FOG) && !s_beanRoomFogLinear &&
                        !is_rect && !s_gevrMeshProbe;
    if (n64Fog) {
        cc_options |= (uint64_t)SHADER_OPT_FOG_VERTEX;
    }
    if (texture_edge) {
        cc_options |= (uint64_t)SHADER_OPT_TEXTURE_EDGE;
        if (s_beanAlphaCore) cc_options |= (uint64_t)SHADER_OPT_ALPHA_CORE;   // GEVR_NODE_CORE
    }
    if (use_noise) {
        cc_options |= (uint64_t)SHADER_OPT_NOISE;
    }
    if (use_2cyc) {
        cc_options |= (uint64_t)SHADER_OPT_2CYC;
    }
    if (alpha_threshold) {
        cc_options |= (uint64_t)SHADER_OPT_ALPHA_THRESHOLD;
    }
    if (invisible) {
        cc_options |= (uint64_t)SHADER_OPT_INVISIBLE;
    }
    if (use_grayscale) {
        cc_options |= (uint64_t)SHADER_OPT_GRAYSCALE;
    }
    if (use_blur) {
        cc_options |= (uint64_t)SHADER_OPT_BLUR;
    }

    // If we are not using alpha, clear the alpha components of the combiner as they have no effect
    if (!use_alpha) {
        cc_options &= ~((0xfff << 16) | ((uint64_t)0xfff << 44));
    }
    /* only a house round's shaders test the room depth. After the mask above: fast3d's, it
     * clears options 16 to 27 of every draw without alpha, so set before it the test left
     * every opaque wall and guard (test_shader_options). */
    if (gfx_opengl_env_depth_running()) cc_options |= SHADER_OPT_ENVDEPTH;

    ColorCombinerKey key;
    key.combine_mode = rdp.combine_mode;
    key.options = cc_options;

    ColorCombiner* comb = gfx_lookup_or_create_color_combiner(key);

    uint32_t tm = 0;
    uint32_t tex_width[2], tex_height[2], tex_width2[2], tex_height2[2];
    bool tex_from_block[2] = { false, false };

    for (int i = 0; i < 2; i++) {
        // TODO: fix this; for now just ignore smaller mips
        const uint32_t tile = rdp.first_tile_index + gfx_lod_tile_offset(i);
        if (comb->used_textures[i]) {
            if (rdp.textures_changed[i]) {
#ifdef GEVR
                if (s_tdOn) {
                    /* for the dump: the axes drawn within one wrap period (2^mask) */
                    const auto& rt = rdp.texture_tile[tile];
                    const float period[2] = { rt.masks ? (float)(1 << rt.masks) : 1e30f,
                                              rt.maskt ? (float)(1 << rt.maskt) : 1e30f };
                    s_tdOneCopy[0] = s_tdOneCopy[1] = false;
                    if (is_rect) gevr_rect_one_copy(v_arr, tile, period, s_tdOneCopy);
                }
#endif
                /* the flush, if the texture really changes, is in gfx_texture_cache_lookup */
                import_texture(i, tile, is_rect);
                rdp.textures_changed[i] = false;
            }

            uint8_t cms = rdp.texture_tile[tile].cms;
            uint8_t cmt = rdp.texture_tile[tile].cmt;

            uint32_t tex_size_bytes = rdp.loaded_texture[rdp.texture_tile[tile].tmem].orig_size_bytes;
            uint32_t line_size = rdp.texture_tile[tile].line_size_bytes;

            if (line_size == 0) {
                line_size = 1;
            }

            tex_height[i] = tex_size_bytes / line_size;
            switch (rdp.texture_tile[tile].siz) {
                case G_IM_SIZ_4b:
                    line_size <<= 1;
                    break;
                case G_IM_SIZ_8b:
                    break;
                case G_IM_SIZ_16b:
                    line_size /= G_IM_SIZ_16b_LINE_BYTES;
                    break;
                case G_IM_SIZ_32b:
                    line_size /= G_IM_SIZ_32b_LINE_BYTES; // this is 2!
                    tex_height[i] /= 2;
                    break;
            }
            tex_width[i] = line_size;
            /* a block-sized picture is uploaded no bigger than its masks (import_texture).
             * A texture rectangle scales its UVs by this block size, so it needs the same
             * cap whenever its source was a LoadBlock: the MP radar's disc (issue #377)
             * loads its 32x32 mip chain as one block, 42 rows of 32 bytes, and drew only
             * the top 32/42 of the picture stretched over the whole rectangle. */
            if (rdp.texture_tile[tile].from_block
                    || (is_rect && !rdp.loaded_texture[rdp.texture_tile[tile].tmem].loaded_by_tile))
                gevr_cap_to_mask(rdp.texture_tile[tile].masks, rdp.texture_tile[tile].maskt, tex_width[i], tex_height[i]);

            tex_width2[i] = (rdp.texture_tile[tile].lrs - rdp.texture_tile[tile].uls + 4) / 4;
            tex_height2[i] = (rdp.texture_tile[tile].lrt - rdp.texture_tile[tile].ult + 4) / 4;
            tex_from_block[i] = rdp.texture_tile[tile].from_block;

            uint32_t tex_width1 = tex_width[i] << (cms & G_TX_MIRROR);
            uint32_t tex_height1 = tex_height[i] << (cmt & G_TX_MIRROR);

            if ((cms & G_TX_CLAMP) && ((cms & G_TX_MIRROR) || tex_width1 != tex_width2[i])) {
                tm |= 1 << 2 * i;
            }
            if ((cmt & G_TX_CLAMP) && ((cmt & G_TX_MIRROR) || tex_height1 != tex_height2[i])) {
                tm |= 1 << (2 * i + 1);
            }

#ifdef GEVR
            /*
             * A texture rectangle that stays inside one copy of its picture
             * (gevr_rect_one_copy): its wrap is never seen on the cartridge. This
             * quad's samples are taken between the RDP's, and bilinear's at its
             * edge half a texel further out: wrapped, that blended in the
             * picture's opposite edge (a line down the sides of the front end's
             * Copy and Erase icons, under its crosshair). Clamped, the edge
             * texel carries out, as the RDP's own last sample has it.
             */
            if (is_rect) {
                const float size[2] = { (float)tex_width[i], (float)tex_height[i] };
                bool one[2];
                gevr_rect_one_copy(v_arr, tile, size, one);
                if (one[0]) cms = G_TX_CLAMP;
                if (one[1]) cmt = G_TX_CLAMP;
            }
#endif
            if (rendering_state.textures[i]) {
                bool linear_filter = (rdp.other_mode_h & (3U << G_MDSFT_TEXTFILT)) != G_TF_POINT;
                if (linear_filter != rendering_state.textures[i]->second.linear_filter ||
                    cms != rendering_state.textures[i]->second.cms || cmt != rendering_state.textures[i]->second.cmt) {
                    GEVR_FLUSH_BECAUSE(GEVR_FLUSH_SAMPLER);
                    gfx_rapi->set_sampler_parameters(i, linear_filter, cms, cmt);
                    rendering_state.textures[i]->second.linear_filter = linear_filter;
                    rendering_state.textures[i]->second.cms = cms;
                    rendering_state.textures[i]->second.cmt = cmt;
                }
            }
        }
    }

    if (s_surfaceSampleFrame && ((rsp.geometry_mode & G_TEXTURE_GEN)
        || (!(rsp.geometry_mode & G_ZBUFFER) && comb->used_textures[0] && comb->used_textures[1]))
        && s_surfaceDraws < 8) {
        ++s_surfaceDraws;
        for (int i = 0; i < 2; ++i) {
            if (!comb->used_textures[i]) continue;
            const unsigned tile = rdp.first_tile_index + gfx_lod_tile_offset(i);
            const auto &t = rdp.texture_tile[tile];
            const auto &lt = rdp.loaded_texture[t.tmem];
            sysLogPrintf(LOG_NOTE, "surface30: material us=%llu draw=%u tile=%u tex=%p fmt=%u siz=%u wh=%u,%u mask=%u,%u shift=%u,%u offset=%u,%u lod=%u mode=%08x,%08x combine=%016llx",
                (unsigned long long)s_surfaceSampleUs, s_surfaceDraws, tile, (const void*)lt.addr,
                t.fmt, t.siz, tex_width[i], tex_height[i], t.masks, t.maskt, t.shifts, t.shiftt, t.uls, t.ult,
                rdp.prim_lod_fraction, rdp.other_mode_h, rdp.other_mode_l, (unsigned long long)rdp.combine_mode);
        }
    }

    struct ShaderProgram* prg = comb->prg[tm];
    if (prg == NULL) {
        comb->prg[tm] = prg =
                gfx_lookup_or_create_shader_program(comb->shader_id0, comb->shader_id1 | (tm * SHADER_OPT_TEXEL0_CLAMP_S));
    }
    if (prg != rendering_state.shader_program) {
        GEVR_FLUSH_BECAUSE(GEVR_FLUSH_SHADER);
        gfx_rapi->unload_shader(rendering_state.shader_program);
        gfx_rapi->load_shader(prg);
        rendering_state.shader_program = prg;
    }
    if (use_alpha != rendering_state.alpha_blend || use_modulate != rendering_state.modulate) {
        GEVR_FLUSH_BECAUSE(GEVR_FLUSH_ALPHA);
        gfx_rapi->set_use_alpha(use_alpha, use_modulate);
        rendering_state.alpha_blend = use_alpha;
        rendering_state.modulate = use_modulate;
    }
    uint8_t num_inputs;
    bool used_textures[2];

    gfx_rapi->shader_get_info(prg, &num_inputs, used_textures);

    struct GfxClipParameters clip_parameters = gfx_rapi->get_clip_parameters();

    if (s_gevrMeshProbe) {   // a static mesh run: its state, not a triangle (gevr_mesh_draw_run)
        s_gevrMeshState.ok = true;
        s_gevrMeshState.comb = comb;
        s_gevrMeshState.use_alpha = use_alpha;
        s_gevrMeshState.use_fog = use_fog;
        s_gevrMeshState.use_grayscale = use_grayscale;
        s_gevrMeshState.num_inputs = num_inputs;
        for (int i = 0; i < 2; i++) {
            s_gevrMeshState.used_textures[i] = used_textures[i];
            if (comb->used_textures[i]) {
                s_gevrMeshState.tex_width[i] = tex_width[i];
                s_gevrMeshState.tex_height[i] = tex_height[i];
                s_gevrMeshState.tex_width2[i] = tex_width2[i];
                s_gevrMeshState.tex_height2[i] = tex_height2[i];
                s_gevrMeshState.tex_from_block[i] = tex_from_block[i];
            }
        }
        s_gevrMeshState.clip = clip_parameters;
        return;
    }

    float beanMotion[2][6];
    for (int t = 0; t < 2; t++) gevr_bean_transform(t, beanMotion[t]);
    /*
     * What is the same for the triangle's three vertices, worked out once:
     * Jungle's Bean foliage sends 17K triangles a frame down this path, and
     * the per-vertex tile lookups, divisions and combiner-input switch were
     * a sixth of the render thread. The arithmetic is the same: the tile
     * shift and the /32 are powers of two, the /255s come from a table of
     * the same quotients, and an input whose value would depend on the input
     * before it takes the old switch (gevr_input_source).
     */
    struct { float scale[2], origin[2], size[2]; } uvTile[2];
    const bool uvHalf = !is_rect && !(rdp.other_mode_h & G_TP_PERSP);
    const bool uvCentre = !is_rect && (rdp.other_mode_h & (3U << G_MDSFT_TEXTFILT)) != G_TF_POINT;
    for (int t = 0; t < 2; t++) {
        if (!used_textures[t]) {
            continue;
        }
        // TODO: fix this; for now just ignore smaller mips
        const auto& tile = rdp.texture_tile[rdp.first_tile_index + gfx_lod_tile_offset(t)];
        const int shift[2] = { tile.shifts, tile.shiftt };
        for (int a = 0; a < 2; a++) {
            float k = 1.0f / 32.0f;
            if (shift[a] != 0) {
                k = shift[a] <= 10 ? k / (float)(1 << shift[a]) : k * (float)(1 << (16 - shift[a]));
            }
            uvTile[t].scale[a] = k;
        }
        uvTile[t].origin[0] = tile.uls / 4.0f;
        uvTile[t].origin[1] = tile.ult / 4.0f;
        /* Rectangles normalise against the loaded block, triangles against
         * the SETTILESIZE window. When import_texture has resized a tile to
         * its block (padded rows, a window larger or negative), the upload
         * is the block, so triangles must use it too. */
        uvTile[t].size[0] = (float)((is_rect || tex_from_block[t]) ? tex_width[t] : tex_width2[t]);
        uvTile[t].size[1] = (float)((is_rect || tex_from_block[t]) ? tex_height[t] : tex_height2[t]);
    }
    const float fogRgb[3] = { rdp.fog_color.r / 255.0f, rdp.fog_color.g / 255.0f, rdp.fog_color.b / 255.0f };
    uint8_t inputKind[GFX_MESH_MAX_INPUTS][2];
    float inputValue[GFX_MESH_MAX_INPUTS][2][3];
    bool inputsFast = num_inputs <= GFX_MESH_MAX_INPUTS;
    for (int j = 0; j < num_inputs && inputsFast; j++) {
        for (int k = 0; k < 1 + (use_alpha ? 1 : 0); k++) {
            inputKind[j][k] = gevr_input_source(comb->shader_input_mapping[k][j], k, inputValue[j][k]);
            if (inputKind[j][k] == GEVR_INPUT_SLOW) inputsFast = false;
        }
    }
    /* a level face's back drawn after its face (GEVR_ROOM_BACKS, DAB markFights()):
     * pushed as the stereo pass's back faces are, so the face in its plane wins */
    if (s_beanBackPush && (rsp.geometry_mode & G_CULL_BOTH) == G_CULL_FRONT) {
        gevrBackFace = true;
    }
    // GoldenEye's fog on the flat screen: the triangle as the RSP cuts it (gevr_n64_fog_tri)
    LoadedVertex n64Poly[8];
    const int n64Count = n64Fog ? gevr_n64_fog_tri(v_arr, n64Poly) : 3;
    if (n64Count < 3) {
        return;
    }
    for (int fan = 0; fan + 2 < n64Count; fan++) {
    if (n64Fog) {
        v_arr[0] = &n64Poly[0];
        v_arr[1] = &n64Poly[fan + 1];
        v_arr[2] = &n64Poly[fan + 2];
    }
    if (fan > 0 && ++buf_vbo_num_tris == MAX_BUFFERED) {   // the piece before this one
        GEVR_FLUSH_BECAUSE(GEVR_FLUSH_FULL);
    }
    for (int i = 0; i < 3; i++) {
        s_interpBufSlot[buf_vbo_num_tris * 3 + i] = v_arr[i]->slot;
        s_interpBufAny |= v_arr[i]->slot != 0;
        float x = v_arr[i]->x, y = v_arr[i]->y, z = v_arr[i]->z, w = v_arr[i]->w;
        if (gevrBackFace) {
            // 1e-4 of NDC depth farther (the point moved out along its ray,
            // so a redraw rebuilding it from x, y and w keeps the push: #53)
            const float s = 1.0f + 1e-4f;
            z = (z + 1e-4f * w) * s;
            x *= s;
            y *= s;
            w *= s;
        }
        if (clip_parameters.z_is_from_0_to_1) {
            z = (z + w) / 2.0f;
        }

        buf_vbo[buf_vbo_len++] = x;
        buf_vbo[buf_vbo_len++] = clip_parameters.invert_y ? -y : y;
        buf_vbo[buf_vbo_len++] = z;
        buf_vbo[buf_vbo_len++] = w;

        for (int t = 0; t < 2; t++) {
            if (!used_textures[t]) {
                continue;
            }
            float u = v_arr[i]->u * uvTile[t].scale[0] - uvTile[t].origin[0];
            float v = v_arr[i]->v * uvTile[t].scale[1] - uvTile[t].origin[1];
            if (uvHalf) {
                u *= 0.5f;
                v *= 0.5f;
            }
            if (uvCentre) {
                // Linear filter adds 0.5f to the coordinates
                u += 0.5f;
                v += 0.5f;
            }
            float un = u / uvTile[t].size[0], vn = v / uvTile[t].size[1];
            if(t==1 && s_beanNormalTex1) {
                buf_vbo[buf_vbo_len++]=v_arr[i]->normal_uv[0];
                buf_vbo[buf_vbo_len++]=v_arr[i]->normal_uv[1];
            } else {
                buf_vbo[buf_vbo_len++] = beanMotion[t][0]*un + beanMotion[t][2]*vn + beanMotion[t][4];
                buf_vbo[buf_vbo_len++] = beanMotion[t][1]*un + beanMotion[t][3]*vn + beanMotion[t][5];
            }
        }

        if (use_fog) {
            buf_vbo[buf_vbo_len++] = fogRgb[0];
            buf_vbo[buf_vbo_len++] = fogRgb[1];
            buf_vbo[buf_vbo_len++] = fogRgb[2];
            // fog factor; under GoldenEye's fog on the flat screen, its own and times
            // w, so the fragment's divide by w carries it linearly (gevr_n64_fog_tri)
            buf_vbo[buf_vbo_len++] = n64Fog ? gevr_n64_fog(v_arr[i]) * (1.0f / 255.0f) * w
                                            : v_arr[i]->fog * (1.0f / 255.0f);
        }

        if (use_grayscale) {
            buf_vbo[buf_vbo_len++] = rdp.grayscale_color.r / 255.0f;
            buf_vbo[buf_vbo_len++] = rdp.grayscale_color.g / 255.0f;
            buf_vbo[buf_vbo_len++] = rdp.grayscale_color.b / 255.0f;
            buf_vbo[buf_vbo_len++] = rdp.grayscale_color.a / 255.0f; // lerp interpolation factor (not alpha)
        }

        if (inputsFast) {
            const struct RGBA& shade = v_arr[i]->color;
            for (int j = 0; j < num_inputs; j++) {
                for (int k = 0; k < 1 + (use_alpha ? 1 : 0); k++) {
                    const float* c = inputValue[j][k];
                    float lod[3];
                    float vtx[3];
                    switch (inputKind[j][k]) {
                        case GEVR_INPUT_SHADE:
                            vtx[0] = s_by255[shade.r]; vtx[1] = s_by255[shade.g]; vtx[2] = s_by255[shade.b];
                            c = k == 0 ? vtx : (vtx[0] = s_by255[shade.a], vtx);
                            break;
                        case GEVR_INPUT_SHADE_ALPHA:
                            vtx[0] = vtx[1] = vtx[2] = s_by255[shade.a];
                            c = vtx;
                            break;
                        case GEVR_INPUT_LOD: {
                            // HACK: very roughly eyeballed based on the carpets in Defection
                            // this is actually supposed to be calculated per pixel
                            const float distance_frac = std::max(0.f, std::min(w / 1024.f, 1.f));
                            lod[0] = lod[1] = lod[2] = s_by255[(uint8_t)((0.7f + distance_frac * 0.3f) * 255.f)];
                            c = lod;
                            break;
                        }
                        default:
                            break;
                    }
                    if (k == 0) {
                        buf_vbo[buf_vbo_len++] = c[0];
                        buf_vbo[buf_vbo_len++] = c[1];
                        buf_vbo[buf_vbo_len++] = c[2];
                    } else {
                        buf_vbo[buf_vbo_len++] = c[0];
                    }
                }
            }
            continue;
        }

        for (int j = 0; j < num_inputs; j++) {
            struct RGBA* color = 0;
            struct RGBA tmp = { 0 };
            for (int k = 0; k < 1 + (use_alpha ? 1 : 0); k++) {
                switch (comb->shader_input_mapping[k][j]) {
                    // Note: CCMUX constants and ACMUX constants used here have same value, which is why this works
                    // (except LOD fraction).
                    case G_CCMUX_PRIMITIVE:
                        color = &rdp.prim_color;
                        break;
                    case G_CCMUX_SHADE:
                        color = &v_arr[i]->color;
                        break;
                    case G_CCMUX_SHADE_ALPHA:
                        tmp.r = tmp.g = tmp.b = v_arr[i]->color.a;
                        color = &tmp;
                        break;
                    case G_CCMUX_ENVIRONMENT:
                        color = &rdp.env_color;
                        break;
                    case G_CCMUX_PRIMITIVE_ALPHA: {
                        tmp.r = tmp.g = tmp.b = rdp.prim_color.a;
                        color = &tmp;
                        break;
                    }
                    case G_CCMUX_ENV_ALPHA: {
                        tmp.r = tmp.g = tmp.b = rdp.env_color.a;
                        color = &tmp;
                        break;
                    }
                    case G_CCMUX_PRIM_LOD_FRAC: {
                        tmp.r = tmp.g = tmp.b = rdp.prim_lod_fraction;
                        color = &tmp;
                        break;
                    }
                    case G_CCMUX_LOD_FRACTION: {
                        if (rdp.other_mode_h & G_TL_LOD) {
                            // HACK: very roughly eyeballed based on the carpets in Defection
                            // this is actually supposed to be calculated per pixel
                            const float distance_frac = std::max(0.f, std::min(w / 1024.f, 1.f));
                            tmp.r = tmp.g = tmp.b = tmp.a = (0.7f + distance_frac * 0.3f) * 255.f;
                        } else {
                            tmp.r = tmp.g = tmp.b = tmp.a = 255;
                        }
                        color = &tmp;
                        break;
                    }
                    case G_ACMUX_PRIM_LOD_FRAC:
                        tmp.a = rdp.prim_lod_fraction;
                        color = &tmp;
                        break;
                    default:
                        memset(&tmp, 0, sizeof(tmp));
                        color = &tmp;
                        break;
                }
                if (k == 0) {
                    buf_vbo[buf_vbo_len++] = color->r / 255.0f;
                    buf_vbo[buf_vbo_len++] = color->g / 255.0f;
                    buf_vbo[buf_vbo_len++] = color->b / 255.0f;
                } else {
                    buf_vbo[buf_vbo_len++] = color->a / 255.0f;
                }
            }
        }
    }
    }   // the RSP's pieces (n64Fog)

    if (gevrRoomDl) {
        ++gevr_perf_room_tris;
    }
    if (++buf_vbo_num_tris == MAX_BUFFERED) {
        GEVR_FLUSH_BECAUSE(GEVR_FLUSH_FULL);
    }
}

static inline void gfx_sp_tri4(Gfx *cmd) {
    // the game issues gSPTri2 for quads, which uses G_TRI4 with 2 empty triangles
    uint8_t x = C1(0, 4);
    uint8_t y = C1(4, 4);
    uint8_t z = C0(0, 4);

    if(x || y || z) {
        gfx_sp_tri1(x, y, z, false);
    }

    x = C1(8, 4);
    y = C1(12, 4);
    z = C0(4, 4);

    if (x || y || z) {
        gfx_sp_tri1(x, y, z, false);
    }

    x = C1(16, 4);
    y = C1(20, 4);
    z = C0(8, 4);

    if (x || y || z) {
        gfx_sp_tri1(x, y, z, false);
    }

    x = C1(24, 4);
    y = C1(28, 4);
    z = C0(12, 4);

    if (x || y || z) {
        gfx_sp_tri1(x, y, z, false);
    }
}

static void gfx_sp_geometry_mode(uint32_t clear, uint32_t set) {
    rsp.geometry_mode &= ~clear;
    rsp.geometry_mode |= set;
}




/* gepc-ref's gfx_update_aspect_mode (D335): under a mode x is scaled by
 * (4/3) / the target's aspect and shifted to its anchor. Applied only in the
 * screen pass (gfx_adjust_x_for_aspect_ratio). */
static inline void gfx_update_aspect_mode(void) {
    const uint32_t side = rsp.aspect_mode & G_ASPECT_CENTER_EXT;
    constexpr float canvas = 4.f / 3.f;   // the game's 320x240 canvas
    const float a = gfx_current_dimensions.aspect_ratio;

    rsp.aspect_scale = canvas;
    if (side == G_ASPECT_LEFT_EXT) {
        rsp.aspect_ofs = 1.f - a / canvas;
    } else if (side == G_ASPECT_RIGHT_EXT) {
        rsp.aspect_ofs = a / canvas - 1.f;
    } else {
        rsp.aspect_ofs = 0.f;
    }
    if (side && (rsp.aspect_mode & G_ASPECT_WIDE_EXT)) {
        constexpr float c = 16.f / 9.f;
        if (a > c) {
            rsp.aspect_ofs *= c / a;
        }
    }
}

static void gfx_sp_extra_geometry_mode(uint32_t clear, uint32_t set) {
    rsp.extra_geometry_mode &= ~clear;
    rsp.extra_geometry_mode |= set;
    rsp.aspect_mode = (rsp.extra_geometry_mode & G_ASPECT_MODE_EXT);
    gfx_update_aspect_mode();
}

/* #399: the watch in one view of a split screen (VR_SCREEN_BOX_BEGIN/END,
 * bondview2.c bondviewRenderWatch). Its pages' screen rectangles and scissors are
 * laid out for the whole screen; in the box they are scaled into the view the game
 * set last, about its centre, at the view's height over the screen's, as the
 * watch's models are by their projections (options.c gevrWatchViewShape). Before,
 * the text kept its full-screen size and place: it ran off a half view's watch. */
static bool s_screenBox;
static float s_screenBoxScale = 1.0f, s_screenBoxCx, s_screenBoxCy;   // 10.2 fixed point
static float s_gameVpLeft, s_gameVpTop, s_gameVpWidth, s_gameVpHeight;   // the game's last viewport, native pixels

static void gfx_screen_box_begin(void) {
    s_screenBox = s_gameVpWidth > 0.0f && s_gameVpHeight > 0.0f;
    s_screenBoxScale = s_gameVpHeight / (float)SCREEN_HEIGHT;
    s_screenBoxCx = (s_gameVpLeft + s_gameVpWidth * 0.5f) * 4.0f;
    s_screenBoxCy = (s_gameVpTop + s_gameVpHeight * 0.5f) * 4.0f;
}

static void gfx_screen_box_map(int32_t& x, int32_t& y) {
    if (!s_screenBox) return;
    x = (int32_t)lroundf(s_screenBoxCx + ((float)x - 2.0f * SCREEN_WIDTH) * s_screenBoxScale);
    y = (int32_t)lroundf(s_screenBoxCy + ((float)y - 2.0f * SCREEN_HEIGHT) * s_screenBoxScale);
}

/* A page of the menus in a part of the screen (hudaspect.h gSPPageBoxEXT): fractions of the
 * target, from its top left; w 0 none. */
static struct { float x, y, w, h; } s_pageBox;

static void gfx_adjust_to_target(XYWidthHeight* area, bool preserve_aspect);

/* a viewport or a scissor, native pixels, to the target's: and into the page's box, its edges
 * out to whole pixels so that two boxes side by side leave no seam */
static void gfx_adjust_viewport_or_scissor(XYWidthHeight* area, bool preserve_aspect = false) {
    gfx_adjust_to_target(area, preserve_aspect && s_pageBox.w <= 0.0f);
    if (s_pageBox.w > 0.0f) {
        const float fboW = gevr_target_width();
        const float fboH = gevr_target_height();
        const float left = s_pageBox.x * fboW + area->x * s_pageBox.w;
        const float foot = fboH * (1.0f - s_pageBox.y - s_pageBox.h) + area->y * s_pageBox.h;   // GL's: from the bottom
        const float right = left + area->width * s_pageBox.w;
        const float top = foot + area->height * s_pageBox.h;
        area->x = (int16_t)floorf(left);
        area->y = (int16_t)floorf(foot);
        area->width = (uint32_t)std::max(0.0f, ceilf(right) - floorf(left));
        area->height = (uint32_t)std::max(0.0f, ceilf(top) - floorf(foot));
    }
}

static void gfx_adjust_to_target(XYWidthHeight* area, bool preserve_aspect) {
    if (gevr_screen_pass && gevr_target_width() * 3 > gevr_target_height() * 4 + 4) {
        // The 2D screen wider than 4:3 (Screen shape 16:9): the canvas is
        // stretched across it, as the vertices are (clip space), so X and Y
        // map apart; a uniform ratio would crop the canvas top and bottom and
        // the room portals' scissors would cut the world.
        const float fboW = gevr_target_width();
        const float fboH = gevr_target_height();
        const float rx = fboW / (float)SCREEN_WIDTH;
        const float ry = fboH / (float)SCREEN_HEIGHT;
        float x = area->x * rx;
        float w = area->width * rx;
        if (preserve_aspect && rsp.aspect_mode) {
            // as gfx_adjust_x_for_aspect_ratio, in pixels about the centre
            const float mid = fboW * 0.5f;
            const float k = rsp.aspect_scale / (fboW / fboH);
            x = mid + ((x - mid) / mid + rsp.aspect_ofs) * k * mid;
            w *= k;
        }
        area->x = (int32_t)floorf(x);
        area->width = (int32_t)ceilf(w);
        area->height = (int32_t)ceilf(area->height * ry);
        area->y = (int32_t)(fboH - area->y * ry);
        return;
    }
    if (vr_is_initialized()) {
        const float fboW = gevr_target_width();
        const float fboH = gevr_target_height();
        const float vrAspect = fboW / fboH;

        const float refWidth  = (float)SCREEN_WIDTH  * g_vr_internal_scale;
        const float refHeight = (float)SCREEN_HEIGHT * g_vr_internal_scale;

        const float vrRatioX = fboW / refWidth;
        const float vrRatioY = fboH / refHeight;
        const float vrUniformRatio = std::max(vrRatioX, vrRatioY);

        const float scaledW = refWidth  * vrUniformRatio;
        const float scaledH = refHeight * vrUniformRatio;
        const float offsetX = (fboW - scaledW) * 0.5f;
        const float offsetY = (fboH - scaledH) * 0.5f;

        area->width  = (int32_t)(area->width  * vrUniformRatio);
        area->height = (int32_t)(area->height * vrUniformRatio);
        area->x      = (int32_t)(area->x * vrUniformRatio + offsetX);
        area->y      = (int32_t)(fboH - (area->y * vrUniformRatio + offsetY));

        if (preserve_aspect && gevr_screen_pass) {   // a 4:3 screen: nothing to anchor
            const float ratio = vrAspect / gfx_current_dimensions.aspect_ratio;
            const float midx  = fboW * 0.5f;
            area->x      = (int32_t)(midx + (area->x - midx) * ratio);
            area->x     += (int32_t)(rsp.aspect_ofs * fboW * 0.5f);
            area->width  = (int32_t)(area->width * ratio);
        }

        return;
    }


}



static Vp_t s_pageBoxVp;            // the last viewport and scissor as the game gave them: set again as a page's box begins or ends
static uint32_t s_pageBoxScissor[5];

static void gfx_calc_and_set_viewport(const Vp_t* viewport) {
    if (viewport != &s_pageBoxVp) s_pageBoxVp = *viewport;
    float width  = 2.0f * viewport->vscale[0] / 4.0f;
    float height = 2.0f * viewport->vscale[1] / 4.0f;
    float x = viewport->vtrans[0] / 4.0f - width / 2.0f;
    float y = viewport->vtrans[1] / 4.0f + height / 2.0f;

    s_gameVpLeft = x;
    s_gameVpTop = y - height;
    s_gameVpWidth = width;
    s_gameVpHeight = height;

    if (gevr_screen_pass) {
        // The screen target is laid out in the game's own native units.
        g_vr_internal_scale = 1.0f;
    } else if (SCREEN_WIDTH > 0 && width > 0.0f) {
        g_vr_internal_scale = width / (float)SCREEN_WIDTH;
    }

    rdp.viewport.x = x;
    rdp.viewport.y = y;
    rdp.viewport.width = width;
    rdp.viewport.height = height;

    if (vr_is_initialized() && !gevr_screen_pass && !gevr_head_hud_depth) {
        // The 3D viewport MUST always cover the entire VR framebuffer:
        // the OpenXR projection matrix is already built to map the entire FOV
        // onto fboW x fboH. Resizing it using any arbitrary ratio
        // systematically introduces distortion again,
        // because OpenGL stretches the clip space [-1,1] to fit the specified viewport.
        rdp.viewport.x = 0;
        rdp.viewport.y = 0;
        rdp.viewport.width  = (int32_t)vr_get_internal_render_width();
        rdp.viewport.height = (int32_t)vr_get_internal_render_height();
    } else {
        gfx_adjust_viewport_or_scissor(&rdp.viewport);
    }

    rdp.viewport_or_scissor_changed = true;
}

static void gfx_sp_movemem(uint8_t index, uint8_t offset, const void* data) {
    switch (index) {
        case G_MV_VIEWPORT:
            gfx_calc_and_set_viewport((const Vp_t*)data);
            break;
        case G_MV_LOOKATY:
        case G_MV_LOOKATX:
            // I think this is only really used for guLookAtReflect
            index = !((index - G_MV_LOOKATY) / 2);
            rsp.lookat[index] = ((const Light *)data)->l;
            rsp.lookat_enabled = (index == 0) || gevrReflectionAxisValid(rsp.lookat[1].dir);
            rsp.lights_changed = true;
            break;
        case G_MV_L0:
        case G_MV_L1:
        case G_MV_L2:
            // NOTE: reads out of bounds if it is an ambient light
            memcpy(rsp.current_lights + (index - G_MV_L0) / 2, data, sizeof(Light_t));
            break;
    }
}

static void gfx_sp_moveword(uint8_t index, uint16_t offset, uintptr_t data) {
    switch (index) {
        case G_MW_NUMLIGHT:
            // Ambient light is included
            // The 31th bit is a flag that lights should be recalculated
            rsp.current_num_lights = (data - 0x80000000U) / 32;
            rsp.lights_changed = 1;
            break;
        case G_MW_FOG:
            rsp.fog_mul = (int16_t)(data >> 16);
            rsp.fog_offset = (int16_t)data;
            break;
        case G_MW_SEGMENT:
            segmentPointers[(offset >> 2) & 0xff] = data;
            if (((offset >> 2) & 0xff) == 3) {
                gevrInterpModelSegment();   // a model's matrices: the tagged prop's next model
            }
            break;
    }
}

static void gfx_sp_texture(uint16_t sc, uint16_t tc, uint8_t level, uint8_t tile, uint8_t on) {
    rsp.texture_scaling_factor.s = sc;
    rsp.texture_scaling_factor.t = tc;
    rdp.tex_max_lod = level;
    if (rdp.first_tile_index != tile) {
        rdp.textures_changed[0] = true;
        rdp.textures_changed[1] = true;
        rdp.first_tile_index = tile;
    }
}


static void gfx_dp_set_scissor(uint32_t mode, uint32_t ulx, uint32_t uly, uint32_t lrx, uint32_t lry) {
    s_pageBoxScissor[0] = mode;
    s_pageBoxScissor[1] = ulx;
    s_pageBoxScissor[2] = uly;
    s_pageBoxScissor[3] = lrx;
    s_pageBoxScissor[4] = lry;
    if (s_screenBox) {   // #399: a watch page's clip, into its view
        int32_t x0 = (int32_t)ulx, y0 = (int32_t)uly, x1 = (int32_t)lrx, y1 = (int32_t)lry;
        gfx_screen_box_map(x0, y0);
        gfx_screen_box_map(x1, y1);
        ulx = (uint32_t)std::max(x0, 0); uly = (uint32_t)std::max(y0, 0);
        lrx = (uint32_t)std::max(x1, 0); lry = (uint32_t)std::max(y1, 0);
    }
    float x = ulx / 4.0f;
    float y = lry / 4.0f;
    float width = lrx > ulx ? (lrx - ulx) / 4.0f : 0.0f;
    float height = lry > uly ? (lry - uly) / 4.0f : 0.0f;


    // ----------------------------------------------------------------------------
    // --- VR: widen the scissor box according to the actual lens offset ---
    //  asymmetry reported by the OpenXR runtime for each eye)
    if (vr_is_initialized() && !gevr_screen_pass) {
        const float offsetRatioL = std::fabs(vr_get_horizontal_fov_offset_ratio(0));
        const float offsetRatioR = std::fabs(vr_get_horizontal_fov_offset_ratio(1));
        const float margin = std::max(offsetRatioL, offsetRatioR) + 0.15f; // +15% de marge de sécurité
        x -= width * margin;
        width += width * margin * 2.0f;

        // GoldenEye stereo: a room scissor clamped to the viewport edge (bg.c
        // bgScissorCurrentPlayerView) belongs to a room that goes on past it,
        // where the sheared eye can see; carry that edge out by a quarter of
        // the screen, matching the widened portal test (bg.c).
        if (gevrVrScreenMode == 0) {
            // The shader also shifts each eye vertically (asymmetric OpenXR
            // centres, eyeOffset.w), which PD's horizontal-only widening
            // leaves uncovered: a room seen through a doorway lost a strip at
            // its top or bottom edge and the sky showed through. Widen the
            // height by the same kind of margin.
            const float vmargin = 0.1f;
            y += height * vmargin;
            height += height * vmargin * 2.0f;

            const float extend = SCREEN_WIDTH * 0.25f;
            if (ulx <= 4) {
                x -= extend;
                width += extend;
            }
            if (lrx >= (uint32_t)(SCREEN_WIDTH - 1) * 4) {
                width += extend;
            }
        }
    }
    // -------------------------------------------------------------------


    rdp.scissor.x = x;
    rdp.scissor.y = y;
    rdp.scissor.width = width;
    rdp.scissor.height = height;

    gfx_adjust_viewport_or_scissor(&rdp.scissor, rsp.aspect_mode != 0);

    rdp.viewport_or_scissor_changed = true;
}


static void gfx_sp_page_box(uint32_t x, uint32_t y, uint32_t w, uint32_t h) {
    const float unit = 1.0f / 3600.0f;   // GE_PAGE_BOX_UNITS
    s_pageBox = { x * unit, y * unit, h > 0 ? w * unit : 0.0f, h * unit };
    if (s_pageBoxVp.vscale[0] != 0) gfx_calc_and_set_viewport(&s_pageBoxVp);
    gfx_dp_set_scissor(s_pageBoxScissor[0], s_pageBoxScissor[1], s_pageBoxScissor[2], s_pageBoxScissor[3], s_pageBoxScissor[4]);
}

static void gfx_dp_set_texture_image(uint32_t format, uint32_t size, uint32_t width, uint32_t tex_flags, const void* addr) {
    if (s_depthPullList == 1) {   /* VR_DEPTH_PULL_NEXT: the first list's later pictures, a level on */
        if (!s_depthPullFirstPicture) s_depthPullFirstPicture = addr;
        else if (addr != s_depthPullFirstPicture) s_depthPull = 1;
    }
    rdp.texture_to_load.addr = (const uint8_t*)addr;
    rdp.texture_to_load.fmt = (uint8_t)format; /* gepc-ref D229 */
    rdp.texture_to_load.siz = size;
    rdp.texture_to_load.width = width;
    rdp.texture_to_load.tex_flags = tex_flags;
}

static void gfx_dp_set_texture_info(uint8_t type, uint8_t id_mask, uint16_t id, uint32_t texnum) {
	rdp.texture_to_load.type = type;
	rdp.texture_to_load.texnum = texnum;
	rdp.texture_to_load.id = id;
	rdp.texture_to_load.id_mask = id_mask << 8;
}

static void gfx_dp_set_tile(uint8_t fmt, uint32_t siz, uint32_t line, uint32_t tmem, uint8_t tile, uint32_t palette,
                            uint32_t cmt, uint32_t maskt, uint32_t shiftt, uint32_t cms, uint32_t masks,
                            uint32_t shifts) {
    // OTRTODO:
    // SUPPORT_CHECK(tmem == 0 || tmem == 256);
    static uint32_t max_tmem = 0;
    rdp.texture_tile[tile].masks = masks;
    rdp.texture_tile[tile].maskt = maskt;
    rdp.texture_tile[tile].orig_fmt = fmt;
    rdp.texture_tile[tile].orig_siz = siz;
    rdp.texture_tile[tile].orig_cms = cms;
    rdp.texture_tile[tile].orig_cmt = cmt;
    if (cms == G_TX_WRAP && masks == G_TX_NOMASK) {
        cms = G_TX_CLAMP;
    }
    if (cmt == G_TX_WRAP && maskt == G_TX_NOMASK) {
        cmt = G_TX_CLAMP;
    }

    if (fmt == G_IM_FMT_RGBA && siz < G_IM_SIZ_16b) {
        // HACK: sometimes the game will submit G_IM_FMT_RGBA, G_IM_SIZ_8b/4b, intending it to read as CI8/CI4 with RGBA16 palette
        fmt = G_IM_FMT_CI;
    } else if (fmt == G_IM_FMT_IA && siz == G_IM_SIZ_32b) {
        // HACK: ... and sometimes it submits this, apparently intending it to be I8
        fmt = G_IM_FMT_I;
        siz = G_IM_SIZ_8b;
    }

    rdp.texture_tile[tile].palette = palette; // palette should set upper 4 bits of color index in 4b mode
    rdp.texture_tile[tile].fmt = fmt;
    rdp.texture_tile[tile].siz = siz;
    rdp.texture_tile[tile].cms = cms;
    rdp.texture_tile[tile].cmt = cmt;
    rdp.texture_tile[tile].shifts = shifts;
    rdp.texture_tile[tile].shiftt = shiftt;
    rdp.texture_tile[tile].line_size_bytes = line * 8;
    rdp.texture_tile[tile].tmem = tmem;

    rdp.textures_changed[0] = true;
    rdp.textures_changed[1] = true;
}

static void gfx_dp_set_tile_size(uint8_t tile, uint16_t uls, uint16_t ult, uint16_t lrs, uint16_t lrt) {
    rdp.texture_tile[tile].uls = uls;
    rdp.texture_tile[tile].ult = ult;
    rdp.texture_tile[tile].lrs = lrs;
    rdp.texture_tile[tile].lrt = lrt;
    rdp.texture_tile[tile].width = (lrs - uls + 4) / 4;
    rdp.texture_tile[tile].height = (lrt - ult + 4) / 4;
    rdp.texture_tile[tile].from_block = false;
    rdp.textures_changed[0] = true;
    rdp.textures_changed[1] = true;
}

static void load_tlut(const uint16_t* base, uint8_t tile, uint32_t count) {
	if (rdp.texture_tile[tile].tmem == 256) {
		rdp.palette_addrs[0] = (const uint8_t *)base;
		if (count >= 256) {
			rdp.palette_addrs[1] = (const uint8_t *)(base + 128);
		}
	} else {
		rdp.palette_addrs[1] = (const uint8_t *)base;
	}

	const uint32_t palofs = rdp.texture_tile[tile].tmem - 256;
#ifdef GEVR
	/* a TLUT load the palette half of TMEM (256-511) does not hold, from a hack's
	 * list: the RDP writes those words into texture memory, so the palette takes
	 * only what lands in its half */
	if (rdp.texture_tile[tile].tmem < 256 || palofs + count > 256) {
		/* GoldenEye and the built-in campaigns: v0.6.4 wrote past the palette; a fatal now */
		sysFatalUnlessHack("a TLUT load of %u colours at TMEM %u runs past the palette (256-511)",
						   count, (unsigned)rdp.texture_tile[tile].tmem);
		static bool said;
		if (!said) {
			said = true;
			sysLogHackData("a TLUT load of %u colours at TMEM %u runs past the palette (256-511); the palette keeps what fits",
						   count, (unsigned)rdp.texture_tile[tile].tmem);
		}
		if (rdp.texture_tile[tile].tmem < 256) {
			return;
		}
		count = 256 - palofs;
	}
#endif

#ifdef GEVR
	{
		extern void gevr_tlut_note(uint32_t palofs, uint32_t count, const void *base);
		gevr_tlut_note(palofs, count, base);
	}
#endif
	const uint16_t *src = base;
	uint16_t *dst = rdp.palette + palofs;
	for (uint32_t i = 0; i < count; ++i) {
		*dst++ = PD_BE16(*src++);
	}
    rdp.palette_hash = 2166136261u;
    for (uint16_t entry : rdp.palette) {
        rdp.palette_hash = (rdp.palette_hash ^ entry) * 16777619u;
    }
#ifdef GEVR
    if (palofs == 0) {
        s_gevrTlutEnd = count < 256 ? count : 256;   /* a CI8 palette's own entries (gevr_palette_key_hash) */
    }
#endif

	rdp.textures_changed[0] = rdp.textures_changed[1] = true;
}
static void gfx_dp_load_tlut(uint8_t tile, uint32_t uls, uint32_t ult, uint32_t lrs, uint32_t lrt) {
	// SUPPORT_CHECK(tile == G_TX_LOADTILE);
	SUPPORT_CHECK(rdp.texture_to_load.siz == G_IM_SIZ_16b);

	rdp.texture_tile[tile].uls = uls;
	rdp.texture_tile[tile].ult = ult;
	rdp.texture_tile[tile].lrs = lrs;
	rdp.texture_tile[tile].lrt = lrt;

	const uint32_t width = (lrs - uls + 1);
	const uint32_t height = (lrt - ult + 1);
	const uint32_t pitch = rdp.texture_to_load.width + 1;
	const uint32_t count =  width * height;
	const uint16_t *base = (const uint16_t *)rdp.texture_to_load.addr + pitch * ult + uls;

	load_tlut(base, tile, count);
}

static void gfx_dp_load_tlut2(uint32_t offset, uint32_t count) {
	uint8_t tile = 6;
    SUPPORT_CHECK(rdp.texture_to_load.siz == G_IM_SIZ_16b);

    const uint16_t *base = (const uint16_t *)rdp.texture_to_load.addr + offset/2;
	load_tlut(base, tile, count);
}

static inline uint64_t make_key(bool external, uint64_t type, uint64_t id, uint32_t texnum) {
	return (uint64_t)external << 7*8 | type << 6*8 | id << 4*8 | texnum;
}

//VR ext textures
void gfx_texture_cache_invalidate_ext(u8 type, u16 id, u32 texnum)
{
    gfx_flush();
    uint64_t extkey = make_key(1, type, id, texnum);
    for (auto it = gfx_texture_cache.map.begin(); it != gfx_texture_cache.map.end(); ) {
        if (it->first.ext_key == extkey) {
            gfx_texture_cache.lru.erase(it->second.lru_location);
            gfx_texture_cache.free_texture_ids.push_back(it->second.texture_id);
            it = gfx_texture_cache.map.erase(it);
        } else {
            ++it;
        }
    }
    rdp.textures_changed[0] = rdp.textures_changed[1] = true;
    rendering_state.textures[0] = rendering_state.textures[1] = nullptr;   // they may be among the erased
}

static void gfx_dp_load_block(uint8_t tile, uint32_t uls, uint32_t ult, uint32_t lrs, uint32_t dxt) {
    // SUPPORT_CHECK(tile == G_TX_LOADTILE);
    SUPPORT_CHECK(uls == 0);
    SUPPORT_CHECK(ult == 0);

    // The lrs field rather seems to be number of pixels to load
    uint32_t orig_size_bytes = (lrs + 1) << rdp.texture_to_load.siz >> 1;
    uint32_t size_bytes = orig_size_bytes;
    if (rdp.texture_to_load.raw_tex_metadata.h_byte_scale != 1 ||
        rdp.texture_to_load.raw_tex_metadata.v_pixel_scale != 1) {
        size_bytes *= rdp.texture_to_load.raw_tex_metadata.h_byte_scale;
        size_bytes *= rdp.texture_to_load.raw_tex_metadata.v_pixel_scale;
    }

    LoadedTexture& loaded_texture = rdp.loaded_texture[rdp.texture_tile[tile].tmem];
    loaded_texture.orig_size_bytes = orig_size_bytes;
    loaded_texture.size_bytes = size_bytes;
    loaded_texture.full_size_bytes = size_bytes;
    loaded_texture.line_size_bytes = size_bytes;
    loaded_texture.full_image_line_size_bytes = size_bytes;
    loaded_texture.tex_flags = rdp.texture_to_load.tex_flags;
    loaded_texture.raw_tex_metadata = rdp.texture_to_load.raw_tex_metadata;
    loaded_texture.loaded_by_tile = false;
    loaded_texture.tmem_swizzled = (dxt == 0);
    loaded_texture.load_type = 1;
    loaded_texture.img_addr = rdp.texture_to_load.addr;
    loaded_texture.img_siz = rdp.texture_to_load.siz;
    loaded_texture.dxt = dxt;

	auto& tex_to_load = rdp.texture_to_load;
	uint8_t type = tex_to_load.type;
	uint16_t id = tex_to_load.id;
	uint16_t id_mask = tex_to_load.id_mask;
	uint32_t texnum = tex_to_load.texnum;

// Always available as a fallback, even if an external texture exists for this slot.
    loaded_texture.addr = rdp.texture_to_load.addr;
    loaded_texture.src_fmt = rdp.texture_to_load.fmt; /* gepc-ref D229 */

    if (!gevrBeanIsEnabled() && gfx_external_textures_enabled && extTexExists(type, id, texnum)) {
        loaded_texture.type = type;
        loaded_texture.id = id;
        loaded_texture.texnum = texnum;
        loaded_texture.id_mask = id_mask;
        loaded_texture.ext_key = make_key(1, type, id, texnum);
        if (id_mask != 0 && !extTexExists(type, id & id_mask, texnum))
            loaded_texture.id_mask = 0;
    } else {
        loaded_texture.ext_key = make_key(0, type, id, texnum);
    }

    rdp.textures_changed[0] = rdp.textures_changed[1] = true;
}

static void gfx_dp_load_tile(uint8_t tile, uint32_t uls, uint32_t ult, uint32_t lrs, uint32_t lrt) {
    SUPPORT_CHECK(tile == G_TX_LOADTILE);

    uint32_t offset_x = uls >> G_TEXTURE_IMAGE_FRAC;
    uint32_t offset_y = ult >> G_TEXTURE_IMAGE_FRAC;
    uint32_t tile_width = ((lrs - uls) >> G_TEXTURE_IMAGE_FRAC) + 1;
    uint32_t tile_height = ((lrt - ult) >> G_TEXTURE_IMAGE_FRAC) + 1;
    uint32_t full_image_width = rdp.texture_to_load.width + 1;

    uint32_t offset_x_in_bytes = offset_x << rdp.texture_to_load.siz >> 1;
    uint32_t tile_line_size_bytes = tile_width << rdp.texture_to_load.siz >> 1;
    uint32_t full_image_line_size_bytes = full_image_width << rdp.texture_to_load.siz >> 1;

    uint32_t orig_size_bytes = tile_line_size_bytes * tile_height;
    uint32_t size_bytes = orig_size_bytes;
    uint32_t start_offset_bytes = full_image_line_size_bytes * offset_y + offset_x_in_bytes;

    float h_byte_scale = rdp.texture_to_load.raw_tex_metadata.h_byte_scale;
    float v_pixel_scale = rdp.texture_to_load.raw_tex_metadata.v_pixel_scale;

    if (h_byte_scale != 1 || v_pixel_scale != 1) {
        start_offset_bytes = h_byte_scale * (v_pixel_scale * offset_y * full_image_line_size_bytes + offset_x_in_bytes);
        size_bytes *= h_byte_scale * v_pixel_scale;
        full_image_line_size_bytes *= h_byte_scale;
        tile_line_size_bytes *= h_byte_scale;
    }

    LoadedTexture& loaded_texture = rdp.loaded_texture[rdp.texture_tile[tile].tmem];
    loaded_texture.orig_size_bytes = orig_size_bytes;
    loaded_texture.size_bytes = size_bytes;
    loaded_texture.full_size_bytes = full_image_line_size_bytes * tile_height;
    loaded_texture.full_image_line_size_bytes = full_image_line_size_bytes;
    loaded_texture.line_size_bytes = tile_line_size_bytes;
    loaded_texture.tex_flags = rdp.texture_to_load.tex_flags;
    loaded_texture.raw_tex_metadata = rdp.texture_to_load.raw_tex_metadata;
    loaded_texture.addr = rdp.texture_to_load.addr + start_offset_bytes;
    loaded_texture.src_fmt = rdp.texture_to_load.fmt; /* gepc-ref D229 */
    loaded_texture.loaded_by_tile = true;
    loaded_texture.tmem_swizzled = false;
    loaded_texture.load_type = 2;
    loaded_texture.img_addr = rdp.texture_to_load.addr;
    loaded_texture.img_width = full_image_width;
    loaded_texture.img_siz = rdp.texture_to_load.siz;
    loaded_texture.load_uls = (uint16_t)(uls >> 2);
    loaded_texture.load_ult = (uint16_t)(ult >> 2);
    loaded_texture.load_w = (uint16_t)(((lrs >> 2) - (uls >> 2) + 1) & 0x3FF);
    loaded_texture.load_h = (uint16_t)(((lrt >> 2) - (ult >> 2) + 1) & 0x3FF);
    loaded_texture.load_masks = rdp.texture_tile[tile].masks;
    loaded_texture.load_maskt = rdp.texture_tile[tile].maskt;

    rdp.texture_tile[tile].uls = uls;
    rdp.texture_tile[tile].ult = ult;
    rdp.texture_tile[tile].lrs = lrs;
    rdp.texture_tile[tile].lrt = lrt;
    rdp.texture_tile[tile].width = ((lrs - uls) >> G_TEXTURE_IMAGE_FRAC) + 1;
    rdp.texture_tile[tile].height = ((lrt - ult) >> G_TEXTURE_IMAGE_FRAC) + 1;

    rdp.textures_changed[0] = rdp.textures_changed[1] = true;
}

static void gfx_dp_set_combine_mode(uint32_t rgb, uint32_t alpha, uint32_t rgb_cyc2, uint32_t alpha_cyc2) {
    rdp.combine_mode = rgb | (alpha << 16) | ((uint64_t)rgb_cyc2 << 28) | ((uint64_t)alpha_cyc2 << 44);
}

static inline uint32_t color_comb(uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    return (a & 0xf) | ((b & 0xf) << 4) | ((c & 0x1f) << 8) | ((d & 7) << 13);
}

static inline uint32_t alpha_comb(uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    return (a & 7) | ((b & 7) << 3) | ((c & 7) << 6) | ((d & 7) << 9);
}

static void gfx_dp_set_grayscale_color(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    rdp.grayscale_color.r = r;
    rdp.grayscale_color.g = g;
    rdp.grayscale_color.b = b;
    rdp.grayscale_color.a = a;
}

static void gfx_dp_set_env_color(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    rdp.env_color.r = r;
    rdp.env_color.g = g;
    rdp.env_color.b = b;
    rdp.env_color.a = a;
}

static void gfx_dp_set_prim_color(uint8_t m, uint8_t l, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    rdp.prim_lod_fraction = l;
    rdp.prim_color.r = r;
    rdp.prim_color.g = g;
    rdp.prim_color.b = b;
    rdp.prim_color.a = a;
    rdp.fill_color.r = r;
    rdp.fill_color.g = g;
    rdp.fill_color.b = b;
    rdp.fill_color.a = a;
    rdp.tex_min_lod = m;

}

static void gfx_dp_set_fog_color(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    rdp.fog_color.r = r;
    rdp.fog_color.g = g;
    rdp.fog_color.b = b;
    rdp.fog_color.a = a;
}

static void gfx_dp_set_fill_color(uint32_t packed_color) {
    uint16_t col16 = (uint16_t)packed_color;
    uint32_t r = col16 >> 11;
    uint32_t g = (col16 >> 6) & 0x1f;
    uint32_t b = (col16 >> 1) & 0x1f;
    uint32_t a = col16 & 1;
    rdp.fill_color.r = SCALE_5_8(r);
    rdp.fill_color.g = SCALE_5_8(g);
    rdp.fill_color.b = SCALE_5_8(b);
    rdp.fill_color.a = a * 255;
}

static void gfx_dp_set_subpixel_offset(int16_t x, int16_t y) {
    rdp.subpixel_ofs_x = x;
    rdp.subpixel_ofs_y = y;
}


static void gfx_draw_rectangle(int32_t ulx, int32_t uly, int32_t lrx, int32_t lry) {
    uint32_t saved_other_mode_h = rdp.other_mode_h;
    uint32_t cycle_type = (rdp.other_mode_h & (3U << G_MDSFT_CYCLETYPE));

    if (cycle_type == G_CYC_COPY) {
        rdp.other_mode_h = (rdp.other_mode_h & ~(3U << G_MDSFT_TEXTFILT)) | G_TF_POINT;
    }

    gfx_screen_box_map(ulx, uly);   // #399: a watch page's text and bars, into its view
    gfx_screen_box_map(lrx, lry);

    ulx += rdp.subpixel_ofs_x;
    lrx += rdp.subpixel_ofs_x;
    uly += rdp.subpixel_ofs_y;
    lry += rdp.subpixel_ofs_y;

    // U10.2 coordinates
    float ulxf = ulx;
    float ulyf = uly;
    float lrxf = lrx;
    float lryf = lry;

    ulxf = ulxf / (4.0f * HALF_SCREEN_WIDTH) - 1.0f;
    ulyf = -(ulyf / (4.0f * HALF_SCREEN_HEIGHT)) + 1.0f;
    lrxf = lrxf / (4.0f * HALF_SCREEN_WIDTH) - 1.0f;
    lryf = -(lryf / (4.0f * HALF_SCREEN_HEIGHT)) + 1.0f;

    ulxf = gfx_adjust_x_for_aspect_ratio(ulxf);
    lrxf = gfx_adjust_x_for_aspect_ratio(lrxf);


    struct LoadedVertex* ul = &rsp.loaded_vertices[MAX_VERTICES + 0];
    struct LoadedVertex* ll = &rsp.loaded_vertices[MAX_VERTICES + 1];
    struct LoadedVertex* lr = &rsp.loaded_vertices[MAX_VERTICES + 2];
    struct LoadedVertex* ur = &rsp.loaded_vertices[MAX_VERTICES + 3];
    ul->slot = ll->slot = lr->slot = ur->slot = 0;   // screen rectangles never move with a prop


    ul->x = ulxf; ul->y = ulyf; ul->z = -1.0f; ul->w = 1.0f;
    ll->x = ulxf; ll->y = lryf; ll->z = -1.0f; ll->w = 1.0f;
    lr->x = lrxf; lr->y = lryf; lr->z = -1.0f; lr->w = 1.0f;
    ur->x = lrxf; ur->y = ulyf; ur->z = -1.0f; ur->w = 1.0f;

    // The coordinates for texture rectangle shall bypass the viewport setting
    struct XYWidthHeight default_viewport = {
            0,
            (int16_t)(SCREEN_HEIGHT * g_vr_internal_scale),
            (uint32_t)(SCREEN_WIDTH  * g_vr_internal_scale),
            (uint32_t)(SCREEN_HEIGHT * g_vr_internal_scale)
    };

    struct XYWidthHeight viewport_saved = rdp.viewport;
    uint32_t geometry_mode_saved = rsp.geometry_mode;


    if (vr_is_initialized() && s_gevrWeaponPanelCapture) {
        // the wheel's ring is drawn over the whole target (gfx_calc_and_set_viewport); the
        // uniform fit below would stretch its text sideways by (4:3 / the target's aspect)
        default_viewport = { 0, 0, (uint32_t)vr_get_internal_render_width(), (uint32_t)vr_get_internal_render_height() };
    } else {
        gfx_adjust_viewport_or_scissor(&default_viewport, false);
    }
    rdp.viewport = default_viewport;
    rdp.viewport_or_scissor_changed = true;
    rsp.geometry_mode = 0;


    gfx_sp_tri1(MAX_VERTICES + 0, MAX_VERTICES + 1, MAX_VERTICES + 3, true);
    gfx_sp_tri1(MAX_VERTICES + 1, MAX_VERTICES + 2, MAX_VERTICES + 3, true);


    rsp.geometry_mode = geometry_mode_saved;
    rdp.viewport = viewport_saved;
    rdp.viewport_or_scissor_changed = true;

    if (cycle_type == G_CYC_COPY) {
        rdp.other_mode_h = saved_other_mode_h;
    }
}

static void gfx_dp_texture_rectangle(int32_t ulx, int32_t uly, int32_t lrx, int32_t lry, uint8_t tile, int16_t uls,
                                     int16_t ult, int16_t dsdx, int16_t dtdy, bool flip) {
    uint64_t saved_combine_mode = rdp.combine_mode;
    if ((rdp.other_mode_h & (3U << G_MDSFT_CYCLETYPE)) == G_CYC_COPY) {
        // Per RDP Command Summary Set Tile's shift s and this dsdx should be set to 4 texels
        // Divide by 4 to get 1 instead
        dsdx >>= 2;

        // Color combiner is turned off in copy mode
        gfx_dp_set_combine_mode(color_comb(0, 0, 0, G_CCMUX_TEXEL0), alpha_comb(0, 0, 0, G_ACMUX_TEXEL0), 0, 0);

        // Per documentation one extra pixel is added in this modes to each edge
        lrx += 1 << 2;
        lry += 1 << 2;
    }

    // uls and ult are S10.5
    // dsdx and dtdy are S5.10
    // lrx, lry, ulx, uly are U10.2
    // lrs, lrt are S10.5


    const int16_t width = flip ? lry - uly : lrx - ulx;
    const int16_t height = flip ? lrx - ulx : lry - uly;
    float lrs = ((uls << 7) + dsdx * width) >> 7;
    float lrt = ((ult << 7) + dtdy * height) >> 7;
#ifdef GEVR
    /*
     * A picture drawn turned over (a negative step: draw_textured_rectangle's
     * flipX/flipY, the front end's crosshair, its Copy/Erase icons, the HUD
     * sight) starts at the far side of its first texel. The RDP samples each
     * pixel at its corner, texel n at whole n, so its first pixel shows texel
     * uls whichever way the step goes. This quad is sampled at pixel centres
     * over texel areas, texel n covering n..n+1: a positive step enters texel
     * uls at uls, a negative one at uls + 1. Left at uls, the turned-over
     * picture sat a whole texel over, and its last row read texel -1: under a
     * wrap the picture's opposite edge (the red sliver under the crosshair),
     * under a clamp its edge row again.
     */
    float sOfs = 0.0f, tOfs = 0.0f;
    {
        const auto texel = [](uint8_t shift) {   // one texel in S10.5, past the tile's shift
            return shift == 0 ? 32.0f : shift <= 10 ? (float)(32 << shift) : 32.0f / (float)(1 << (16 - shift));
        };
        if (dsdx < 0) sOfs = texel(rdp.texture_tile[tile].shifts);
        if (dtdy < 0) tOfs = texel(rdp.texture_tile[tile].shiftt);
        lrs += sOfs;
        lrt += tOfs;
    }
#else
    const float sOfs = 0.0f, tOfs = 0.0f;
#endif

    struct LoadedVertex* ul = &rsp.loaded_vertices[MAX_VERTICES + 0];
    struct LoadedVertex* ll = &rsp.loaded_vertices[MAX_VERTICES + 1];
    struct LoadedVertex* lr = &rsp.loaded_vertices[MAX_VERTICES + 2];
    struct LoadedVertex* ur = &rsp.loaded_vertices[MAX_VERTICES + 3];
    ul->slot = ll->slot = lr->slot = ur->slot = 0;   // screen rectangles never move with a prop
    ul->u = uls + sOfs;
    ul->v = ult + tOfs;
    lr->u = lrs;
    lr->v = lrt;
    if (!flip) {
        ll->u = uls + sOfs;
        ll->v = lrt;
        ur->u = lrs;
        ur->v = ult + tOfs;
    } else {
        ll->u = lrs;
        ll->v = ult + tOfs;
        ur->u = uls + sOfs;
        ur->v = lrt;
    }

    uint8_t saved_tile = rdp.first_tile_index;
    if (saved_tile != tile) {
        rdp.textures_changed[0] = true;
        rdp.textures_changed[1] = true;
    }
    rdp.first_tile_index = tile;

    gfx_draw_rectangle(ulx, uly, lrx, lry);
    if (saved_tile != tile) {
        rdp.textures_changed[0] = true;
        rdp.textures_changed[1] = true;
    }
    rdp.first_tile_index = saved_tile;
    rdp.combine_mode = saved_combine_mode;
}

static void gfx_dp_image_rectangle(int32_t tile, int32_t w, int32_t h,
                                   int32_t ulx, int32_t uly, int16_t uls, int16_t ult,
                                   int32_t lrx, int32_t lry, int16_t lrs, int16_t lrt) {
    uint64_t saved_combine_mode = rdp.combine_mode;

    // The captured frame this opcode draws is sampled over whatever source
    // region the caller asks for. When that region runs past the edge of the
    // capture -- which it does when a VR caller deliberately draws the frame
    // wider than the viewport, to cover a field of view the viewport falls
    // short of -- wrapping would tile visible copies of the scene into the
    // margins. Clamp instead, so the frame's edge pixels carry outward.
    const bool sampling_past_capture = (uls < 0 || ult < 0 || lrs > w || lrt > h);

    struct LoadedVertex* ul = &rsp.loaded_vertices[MAX_VERTICES + 0];
    struct LoadedVertex* ll = &rsp.loaded_vertices[MAX_VERTICES + 1];
    struct LoadedVertex* lr = &rsp.loaded_vertices[MAX_VERTICES + 2];
    struct LoadedVertex* ur = &rsp.loaded_vertices[MAX_VERTICES + 3];
    ul->slot = ll->slot = lr->slot = ur->slot = 0;   // screen rectangles never move with a prop
    ul->u = uls * 32;
    ul->v = ult * 32;
    lr->u = lrs * 32;
    lr->v = lrt * 32;
    ll->u = uls * 32;
    ll->v = lrt * 32;
    ur->u = lrs * 32;
    ur->v = ult * 32;

    // ensure we have the correct texture size
    rdp.texture_tile[tile].line_size_bytes = w << rdp.texture_tile[tile].siz >> 1;
    rdp.texture_tile[tile].width = w;
    rdp.texture_tile[tile].height = h;
    rdp.texture_tile[tile].cms = sampling_past_capture ? G_TX_CLAMP : 0;
    rdp.texture_tile[tile].cmt = sampling_past_capture ? G_TX_CLAMP : 0;
    rdp.texture_tile[tile].shifts = 0;
    rdp.texture_tile[tile].shiftt = 0;
    auto& loadtex = rdp.loaded_texture[rdp.texture_tile[tile].tmem];
    loadtex.full_image_line_size_bytes = loadtex.line_size_bytes = rdp.texture_tile[tile].line_size_bytes;
    loadtex.size_bytes = loadtex.orig_size_bytes = loadtex.full_size_bytes = loadtex.line_size_bytes * h;

    uint8_t saved_tile = rdp.first_tile_index;
    if (saved_tile != tile) {
        rdp.textures_changed[0] = true;
        rdp.textures_changed[1] = true;
    }
    rdp.first_tile_index = tile;

    gfx_draw_rectangle(ulx, uly, lrx, lry);
    if (saved_tile != tile) {
        rdp.textures_changed[0] = true;
        rdp.textures_changed[1] = true;
    }
    rdp.first_tile_index = saved_tile;

    rdp.combine_mode = saved_combine_mode;
}

static void gfx_dp_fill_rectangle(int32_t ulx, int32_t uly, int32_t lrx, int32_t lry) {
    if (rdp.color_image_address == rdp.z_buf_address) {
        // Don't clear Z buffer here since we already did it with glClear
        return;
    }
    uint32_t mode = (rdp.other_mode_h & (3U << G_MDSFT_CYCLETYPE));

    // A fill rect covering the whole viewport is a screen-wide effect -- a fade,
    // a damage flash, a wash -- so widen it well past the viewport. Widescreen
    // needs that to reach the corners; a headset needs it more, because it sees
    // past the viewport entirely and a rect stopping there leaves a visible edge
    // in your periphery.
    //
    // These are 10.2 fixed point coordinates that gfx_draw_rectangle maps to NDC
    // through HALF_SCREEN_WIDTH, so the old fixed -1024..2048 was really "-2.6 to
    // +2.2 in NDC" only at a 320-wide native viewport. At 576 the same numbers
    // land the right edge at +0.78 -- inside the screen, hence a strip along the
    // right that no full-screen effect ever covered. Expressed in screens it
    // holds at any native size.
    // GoldenEye stereo: first-person play letterboxes its viewport to rows
    // 10..230, so the damage flash and the level fade (bondview2.c, a fill
    // over the player's viewport) never reached the screen edges and showed
    // as a square floating in the world. In stereo, covering the player's
    // viewport is covering the view.
    const bool gevrStereoViewportFill = vr_is_initialized() && !gevr_screen_pass && gevrVrScreenMode == 0
            && ulx <= 4 && uly <= 11 * 4 && lrx >= (SCREEN_WIDTH - 1) * 4 && lry >= (SCREEN_HEIGHT - 11) * 4;
    if ((ulx == 0 && uly == 0 && lrx == 319 * 4 && lry == 239 * 4)
            || gevrStereoViewportFill
            || (vr_is_initialized()
                && ulx <= 0 && uly <= 0
                && lrx >= (SCREEN_WIDTH - 1) * 4 && lry >= (SCREEN_HEIGHT - 1) * 4)) {
        ulx = -2 * 4 * SCREEN_WIDTH;
        uly = -2 * 4 * SCREEN_HEIGHT;
        lrx =  3 * 4 * SCREEN_WIDTH;
        lry =  3 * 4 * SCREEN_HEIGHT;
    }

    if (mode == G_CYC_COPY || mode == G_CYC_FILL) {
        // Per documentation one extra pixel is added in this modes to each edge
        lrx += 1 << 2;
        lry += 1 << 2;
    }

    for (int i = MAX_VERTICES; i < MAX_VERTICES + 4; i++) {
        struct LoadedVertex* v = &rsp.loaded_vertices[i];
        v->color = rdp.fill_color;
    }

    uint64_t saved_combine_mode = rdp.combine_mode;

    if (mode == G_CYC_FILL) {
        gfx_dp_set_combine_mode(color_comb(0, 0, 0, G_CCMUX_SHADE), alpha_comb(0, 0, 0, G_ACMUX_SHADE), 0, 0);
    }

    gfx_draw_rectangle(ulx, uly, lrx, lry);
    rdp.combine_mode = saved_combine_mode;
}

static void gfx_dp_set_z_image(void* z_buf_address) {
    rdp.z_buf_address = z_buf_address;
}

static void gfx_dp_set_color_image(uint32_t format, uint32_t size, uint32_t width, void* address) {
    rdp.color_image_address = address;
}

/*
 * VR_DEPTH_PULL_NEXT (model.c modelApplyRenderModeType3): GoldenEye draws
 * the first-person gun without depth, in painter's order - within a list,
 * then a node's second list (its labels and stencils, a KF7's wood) over
 * the first. The port draws it depth-tested (#9 stereo, #238 the flat
 * screen), and faces lying on each other tied and flickered: the rocket
 * launcher's labels on its tube, and its grip's green pattern over its grey
 * (both the first list; user 2026-11-19). The tag arms the render mode set
 * next, its low byte which list it is: in the first, its first picture
 * draws as it is and any other picture a level on (1); the second list is
 * level 2. Each level a step of slope and depth: no more, as levels to 15
 * with a slope each split the hands and sleeves at their joins and let
 * the view through (user). It lasts until the render mode is set
 * again, so it can't outlive the list.
 */
static void gfx_sp_set_other_mode(uint32_t shift, uint32_t num_bits, uint64_t mode) {
    if (shift <= G_MDSFT_RENDERMODE && shift + num_bits > G_MDSFT_RENDERMODE) {
        s_depthPullList = s_depthPullArmed;
        s_depthPull = s_depthPullList == 2 ? 2 : 0;
        s_depthPullFirstPicture = NULL;
        s_depthPullArmed = 0;
    }
    uint64_t mask = (((uint64_t)1 << num_bits) - 1) << shift;
    uint64_t om = rdp.other_mode_l | ((uint64_t)rdp.other_mode_h << 32);
    om = (om & ~mask) | mode;
    rdp.other_mode_l = (uint32_t)om;
    rdp.other_mode_h = (uint32_t)(om >> 32);
    const uint32_t palette_fmt = rdp.other_mode_h & (3U << G_MDSFT_TEXTLUT);
    if (palette_fmt != rdp.palette_fmt) {
        rdp.textures_changed[0] = rdp.textures_changed[1] = true;
    }
    rdp.palette_fmt = palette_fmt;
    rdp.tex_lod = (rdp.other_mode_h & G_TL_LOD) != 0;
    rdp.tex_detail = (rdp.other_mode_h & (2U << G_MDSFT_TEXTDETAIL)) == G_TD_DETAIL;
}

static void gfx_sp_set_vertex_colors(uint32_t count, const struct NormalColor *vcn) {
    // common sense dictates that we should copy the colors as the command is supposed to do,
    // but it actually doesn't seem to matter
    // SUPPORT_CHECK(count <= sizeof(rsp.vertex_colors) / sizeof(rsp.vertex_colors[0]));
    // for (uint32_t i = 0; i < count; ++i) {
    //     rsp.vertex_colors[i] = vcn[i];
    // }
    rsp.vertex_colors = vcn;
}

static void gfx_dp_set_other_mode(uint32_t h, uint32_t l) {
    s_depthPullList = s_depthPullArmed;   /* the render mode set: VR_DEPTH_PULL_NEXT */
    s_depthPull = s_depthPullList == 2 ? 2 : 0;
    s_depthPullFirstPicture = NULL;
    s_depthPullArmed = 0;
    rdp.other_mode_h = h;
    rdp.other_mode_l = l;
}

static bool s_beanNodeOnTop;   /* GEVR_NODE_ONTOP */
static void gfx_bean_node_state(uint32_t w0, uint32_t ownMode) {
    static struct RGBA s_beanNodePrim;
    switch (w0 & 0xff) {
        case GEVR_NODE_ON:
        case GEVR_NODE_OFF:
            s_beanNodeOn = (w0 & 0xff) == GEVR_NODE_ON;
            break;
        case GEVR_NODE_CULL:
            s_beanModelCull = ownMode != 0;
            break;
        case GEVR_NODE_CORE:
            s_beanAlphaCore = ownMode != 0;
            break;
        case GEVR_NODE_ONTOP:
            s_beanNodeOnTop = ownMode != 0;
            break;
        case GEVR_NODE_PASS:
            s_beanPass = (uint8_t)ownMode;
            s_beanBatchXlu = false;
            s_beanPassSkip = s_beanPass == 2;
            break;
        case GEVR_NODE_SAVE:
            // a one-cycle node (type 1: no shade, no fade) leaves the list its own state
            s_beanNodeSaved = s_beanNodeOn && (rdp.other_mode_h & (3U << G_MDSFT_CYCLETYPE)) == G_CYC_2CYCLE;
            s_beanNodePrimTouched = false;
            if (s_beanNodeSaved) {
                s_beanNodeCombine = rdp.combine_mode;
                s_beanNodeMode = rdp.other_mode_l;
                s_beanNodeFog = rsp.geometry_mode & G_FOG;
                s_beanNodeLod = rdp.other_mode_h & G_TL_LOD;
                s_beanNodePrim = rdp.prim_color;
            }
            break;
        case GEVR_NODE_APPLY: {
            s_beanBatchXlu = (w0 & GEVR_NODE_XLU) != 0;
            s_beanPassSkip = s_beanPass && s_beanBatchXlu != (s_beanPass == 2);
            if (!s_beanNodeSaved) break;
            /* A span: the list's second blender cycle (cut-out edge, decal,
             * translucent surface) under the node's first (its shade). A fading
             * node keeps its own blend for everything but translucent batches. */
            const bool nodeXlu = (s_beanNodeMode & FORCE_BL) != 0;
            uint32_t mode = s_beanNodeMode;
            if ((w0 & GEVR_NODE_SPAN) && (!nodeXlu || (w0 & GEVR_NODE_XLU))) {
                mode = (s_beanNodeMode & 0xcccc0000u) | (ownMode & 0x3333fff8u);
            }
            /* A node mode without a depth test (the first-person hands: the N64 drew
             * them over everything) leaves the list its own depth test and write;
             * under it Bean's arm drew over the watch on the wrist (user, 2026-10-14). */
            /* ...but not a prop the game flags to draw on top (Cuba's jungle
             * plants, GEVR_NODE_ONTOP): its lists draw over what is there, as
             * GoldenEye's do and DAB's follow (xblamesh.c zbufferenabled) */
            if (!(s_beanNodeMode & Z_CMP) && !s_beanNodeOnTop) {
                const uint32_t depth = Z_CMP | Z_UPD | ZMODE_DEC;
                mode = (mode & ~depth) | (ownMode & depth);
            }
            gfx_sp_set_other_mode(3, 29, mode & ~7u);
            if (s_beanModelCull) rsp.geometry_mode = (rsp.geometry_mode & ~G_CULL_BOTH) | G_CULL_BACK;
            /* Tile 1 is tile 0's picture, so the nodes' LOD blend changes nothing;
             * without it the list keeps the GPU mesh path (gevr_mesh_params). */
            gfx_sp_set_other_mode(G_MDSFT_TEXTLOD + 32, 1, G_TL_TILE);
            if (w0 & GEVR_NODE_COMBINE) {
                rdp.combine_mode = s_beanNodeCombine;
            }
            // props' PropType 9 adds prim alpha to the cover (DAB: zeroed around cut-outs)
            if (w0 & GEVR_NODE_CUT) {
                if (!s_beanNodePrimTouched) s_beanNodePrimA = rdp.prim_color.a;
                s_beanNodePrimTouched = true;
                rdp.prim_color.a = 0;
            } else if (s_beanNodePrimTouched) {
                rdp.prim_color.a = s_beanNodePrimA;
                s_beanNodePrimTouched = false;
            }
            break;
        }
        case GEVR_NODE_END:
            if (!s_beanNodeSaved) break;
            rdp.combine_mode = s_beanNodeCombine;
            gfx_sp_set_other_mode(3, 29, s_beanNodeMode & ~7u);
            gfx_sp_set_other_mode(G_MDSFT_TEXTLOD + 32, 1, (uint64_t)s_beanNodeLod << 32);
            rsp.geometry_mode = (rsp.geometry_mode & ~G_FOG) | s_beanNodeFog;
            rdp.prim_color = s_beanNodePrim;
            s_beanNodeSaved = s_beanNodePrimTouched = false;
            break;
    }
}

static inline void *seg_addr(uintptr_t w1) {
    // Segmented addresses converted by the port's preprocess carry the least
    // significant bit as a tag. GoldenEye also hands over untagged ones: its
    // model records keep display lists and vertices as raw 0x0Nxxxxxx segment
    // offsets that the game itself masks with 0xffffff, so they cannot be
    // tagged in the data. A segment offset is below 0x10000000; no host pointer
    // is: native 64-bit hosts place them above 4 GB, and the browser build
    // starts its memory at 0x10000000 (CMakeLists.txt GLOBAL_BASE, wasm64 lives
    // below 4 GB). So a word under 0x10000000 with a segment byte is segmented.
    const bool tagged = (w1 & 1) != 0;
    const bool untagged32 = sizeof(uintptr_t) == 4 ? false : ((w1 >> 28) == 0 && (w1 & 0x0f000000) != 0);
    if (tagged || untagged32) {
        // seg 0 is reserved and doesn't count here
        const uintptr_t seg = (w1 & 0x0f000000) >> 24;
        if (seg && segmentPointers[seg]) {
            const uintptr_t addr = (w1 & 0x00fffffe);
            return (void *)(segmentPointers[seg] + addr);
        }
    }
    return (void *)w1;
}

uintptr_t clearMtx;

// Save the interpreter's boxes as well as the renderer's GL state. Otherwise
// a capture can leave its scissor cached as if it belonged to the eye pass.
static void gevr_capture_rdp_state(unsigned target, bool begin) {
    static struct {
        XYWidthHeight viewport, scissor, appliedViewport, appliedScissor;
        unsigned depth;
        float internalScale;
    } saved[4];
    auto &state = saved[target];
    gfx_flush();
    if (begin) {
        if (target == 2) ++gevr_head_hud_depth;
        if (state.depth++ != 0) return;
        state.internalScale = g_vr_internal_scale;
        state.viewport = rdp.viewport; state.scissor = rdp.scissor;
        state.appliedViewport = rendering_state.viewport;
        state.appliedScissor = rendering_state.scissor;
    } else {
        if (target == 2 && gevr_head_hud_depth) --gevr_head_hud_depth;
        if (!state.depth || --state.depth != 0) return;
        g_vr_internal_scale = state.internalScale;
        rdp.viewport = state.viewport; rdp.scissor = state.scissor;
        rendering_state.viewport = state.appliedViewport;
        rendering_state.scissor = state.appliedScissor;
        rdp.viewport_or_scissor_changed = true;
    }
}

/*
 * Static meshes (gevr_static_mesh.h). The mesh path is off with
 * files/gevr_nomesh.txt (re-read every ~2 s, to compare in the headset).
 * A mesh's buffers are made when first drawn and given back between frames;
 * while Bean is off nothing draws them, so they go until it is on again.
 */
static bool s_gevrMeshOn = true, s_gevrSkinOn = true;
static uint32_t s_gevrSkinDraws, s_gevrSkinTris, s_gevrSkinPoses;
static uint32_t s_gevrMeshCulled, s_gevrMeshCulledTris;
static std::vector<GevrStaticMesh*> s_gevrMeshLive;
static std::vector<void*> s_gevrMeshDead;
static uint32_t s_gevrMeshDraws, s_gevrMeshTris, s_gevrMeshFallbacks;   // logged with the gfx: line
extern "C" void gfx_static_mesh_release(GevrStaticMesh* m) {
    if (m == nullptr) {
        return;
    }
    auto it = std::find(s_gevrMeshLive.begin(), s_gevrMeshLive.end(), m);
    if (it != s_gevrMeshLive.end()) {
        s_gevrMeshLive.erase(it);
    }
    if (m->gpu != nullptr) {
        s_gevrMeshDead.push_back(m->gpu);
        m->gpu = nullptr;
    }
}

static void gevr_mesh_frame(void) {
    static unsigned n;
    if ((n++ % 240) == 0) {
#ifdef ANDROID
        FILE* f = gevrControlOpen("/sdcard/Android/data/com.gevr.port/files/gevr_nomesh.txt", "r");
#else
        FILE* f = gevrControlOpen("gevr_nomesh.txt", "r");   // the PC and Apple games' own folder
#endif
        const bool on = f == nullptr;
        if (f != nullptr) {
            fclose(f);
        }
#ifdef ANDROID
        FILE* skin = gevrControlOpen("/sdcard/Android/data/com.gevr.port/files/gevr_noskin.txt", "r");
#else
        FILE* skin = gevrControlOpen("gevr_noskin.txt", "r");
#endif
        const bool skinOn = skin == nullptr;
        if (skin) fclose(skin);
        if (skinOn != s_gevrSkinOn) {
            s_gevrSkinOn = skinOn;
            sysLogPrintf(LOG_NOTE, "mesh: GPU skinning %s", skinOn ? "on" : "off (gevr_noskin.txt)");
        }
        if (on != s_gevrMeshOn) {
            s_gevrMeshOn = on;
            sysLogPrintf(LOG_NOTE, "mesh: static meshes %s", on ? "on" : "off (gevr_nomesh.txt)");
        }
    }
    if (!s_gevrMeshLive.empty() && (!s_gevrMeshOn || !gevrBeanIsEnabled())) {
        // Bean's meshes go with Bean; one that is not Bean's (keepWithoutBean) only with the switch
        for (auto it = s_gevrMeshLive.begin(); it != s_gevrMeshLive.end();) {
            GevrStaticMesh* m = *it;
            if (s_gevrMeshOn && m->keepWithoutBean) {
                ++it;
                continue;
            }
            if (m->gpu != nullptr) {
                s_gevrMeshDead.push_back(m->gpu);
                m->gpu = nullptr;
            }
            it = s_gevrMeshLive.erase(it);
        }
    }
    if (gfx_rapi->delete_mesh != nullptr) {
        for (void* gpu : s_gevrMeshDead) {
            gfx_rapi->delete_mesh(gpu);
        }
    }
    s_gevrMeshDead.clear();
}

/*
 * What gfx_sp_vertex and gfx_sp_tri1 would put in each vertex's floats, as
 * the mesh shader's uniforms over the mesh's own Vtx (DAB's gfx_mesh_params):
 * the clip position, each texture coordinate (an affine function of s, t),
 * and each combiner input, byte by byte either a colour byte of the vertex or
 * a constant. false for what the shader does not do: the LOD fraction by w.
 */
/* A picture's motion only changes between game ticks, never inside a list:
 * kept for the record (run_display_list) per tile and picture, as gfx_sp_tri1
 * asks for it on every triangle. Two Bean lookups a triangle were 4% of the
 * render thread under Jungle's foliage (17K CPU triangles a frame). */
static uint32_t s_beanTransformPass = 1;
static void gevr_bean_transform(int t, float matrix[6])
{
    static struct { uint32_t pass; const void* addr; float m[6]; } cache[2];
    const auto& tile = rdp.texture_tile[rdp.first_tile_index + gfx_lod_tile_offset(t)];
    const void* addr = rdp.loaded_texture[tile.tmem].addr;
    if (cache[t].pass == s_beanTransformPass && cache[t].addr == addr) {
        memcpy(matrix, cache[t].m, sizeof(cache[t].m));
        return;
    }
    if (!gevrBeanWaterTransform(addr, t, matrix))
        gevrBeanTextureTransform(addr, g_GlobalTimer / 60.0f, matrix);
    cache[t].pass = s_beanTransformPass;
    cache[t].addr = addr;
    memcpy(cache[t].m, matrix, sizeof(cache[t].m));
}

static bool gevr_mesh_params(struct GfxMeshDrawParams* p) {
    memset(p, 0, sizeof(*p));
    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 4; c++) {
            p->mp[r * 4 + c] = rsp.MP_matrix[r][c];
        }
        if (s_gevrMeshState.clip.invert_y) {
            p->mp[r * 4 + 1] = -p->mp[r * 4 + 1];
        }
    }
    gfx_adjust_mp_for_aspect_ratio(p->mp);   // as gfx_sp_vertex's x
    for (int t = 0; t < 2; t++) {
        if (!s_gevrMeshState.used_textures[t]) {
            continue;
        }
        const auto& tile = rdp.texture_tile[rdp.first_tile_index + gfx_lod_tile_offset(t)];
        // U = s * (scale + 1) / 65536 (gfx_sp_vertex), then gfx_sp_tri1's u = U / 32
        float k[2] = { (rsp.texture_scaling_factor.s + 1) / 65536.0f / 32.0f,
                       (rsp.texture_scaling_factor.t + 1) / 65536.0f / 32.0f };
        float o[2] = { -(tile.uls / 4.0f), -(tile.ult / 4.0f) };
        const int shift[2] = { tile.shifts, tile.shiftt };
        for (int a = 0; a < 2; a++) {
            if (shift[a] != 0) {
                k[a] *= shift[a] <= 10 ? 1.0f / (float)(1 << shift[a]) : (float)(1 << (16 - shift[a]));
            }
            if (!(rdp.other_mode_h & G_TP_PERSP)) {
                k[a] *= 0.5f;
                o[a] *= 0.5f;
            }
            if ((rdp.other_mode_h & (3U << G_MDSFT_TEXTFILT)) != G_TF_POINT) {
                o[a] += 0.5f;
            }
        }
        const uint32_t w = s_gevrMeshState.tex_from_block[t] ? s_gevrMeshState.tex_width[t] : s_gevrMeshState.tex_width2[t];
        const uint32_t h = s_gevrMeshState.tex_from_block[t] ? s_gevrMeshState.tex_height[t] : s_gevrMeshState.tex_height2[t];
        p->tex[t][0] = k[0] / w;
        p->tex[t][1] = k[1] / h;
        p->tex[t][2] = o[0] / w;
        p->tex[t][3] = o[1] / h;
        float motion[6]; gevr_bean_transform(t, motion);
        p->tex_rotation[t][0] = motion[0]; p->tex_rotation[t][1] = motion[1];
        p->tex[t][2] = motion[0]*o[0]/w + motion[2]*o[1]/h + motion[4];
        p->tex[t][3] = motion[1]*o[0]/w + motion[3]*o[1]/h + motion[5];
    }
    // gfx_sp_tri1's input loop, a byte at a time: ch is the vertex colour's byte, or -1 for v
    struct Byte { int ch; uint8_t v; };
    const Byte none[4] = { { -1, 0 }, { -1, 0 }, { -1, 0 }, { -1, 0 } };
    auto constant = [](const struct RGBA& c, Byte out[4]) {
        out[0] = { -1, c.r };
        out[1] = { -1, c.g };
        out[2] = { -1, c.b };
        out[3] = { -1, c.a };
    };
    p->normal_tex1=s_beanNormalTex1;
    if(p->normal_tex1) gevr_reflect_frame(p->normal_axis);
    p->num_inputs = s_gevrMeshState.num_inputs;
    for (int j = 0; j < s_gevrMeshState.num_inputs; j++) {
        Byte color[4], tmp[4];
        memcpy(tmp, none, sizeof(tmp));
        const Byte* c = tmp;
        for (int k = 0; k < 1 + (s_gevrMeshState.use_alpha ? 1 : 0); k++) {
            switch (s_gevrMeshState.comb->shader_input_mapping[k][j]) {
                case G_CCMUX_PRIMITIVE:
                    constant(rdp.prim_color, color);
                    c = color;
                    break;
                case G_CCMUX_SHADE:
                    for (int b = 0; b < 4; b++) {
                        color[b] = { b, 0 };
                    }
                    c = color;
                    break;
                case G_CCMUX_SHADE_ALPHA:
                    tmp[0] = tmp[1] = tmp[2] = { 3, 0 };
                    c = tmp;
                    break;
                case G_CCMUX_ENVIRONMENT:
                    constant(rdp.env_color, color);
                    c = color;
                    break;
                case G_CCMUX_PRIMITIVE_ALPHA:
                    tmp[0] = tmp[1] = tmp[2] = { -1, rdp.prim_color.a };
                    c = tmp;
                    break;
                case G_CCMUX_ENV_ALPHA:
                    tmp[0] = tmp[1] = tmp[2] = { -1, rdp.env_color.a };
                    c = tmp;
                    break;
                case G_CCMUX_PRIM_LOD_FRAC:
                    tmp[0] = tmp[1] = tmp[2] = { -1, rdp.prim_lod_fraction };
                    c = tmp;
                    break;
                case G_CCMUX_LOD_FRACTION:
                    if (rdp.other_mode_h & G_TL_LOD) {
                        return false;   // by w, per vertex
                    }
                    tmp[0] = tmp[1] = tmp[2] = tmp[3] = { -1, 255 };
                    c = tmp;
                    break;
                case G_ACMUX_PRIM_LOD_FRAC:
                    tmp[3] = { -1, rdp.prim_lod_fraction };
                    c = tmp;
                    break;
                default:
                    memcpy(tmp, none, sizeof(tmp));
                    c = tmp;
                    break;
            }
            for (int b = (k == 0 ? 0 : 3); b < (k == 0 ? 3 : 4); b++) {
                if (c[b].ch >= 0) {
                    p->in_sel[j][c[b].ch * 4 + b] = 1.0f;   // column ch, row b
                } else {
                    p->in_const[j][b] = c[b].v / 255.0f;
                }
            }
        }
    }
    return true;
}

/*
 * One run of a static mesh in place of its G_VTX/G_TRI1 commands. false when
 * it cannot be drawn so, and gfx_run_dl runs the commands as before. The state
 * is set up by gfx_sp_tri1 itself, probed on a triangle it accepts (the rect
 * slots, w = 1: inside, never hidden, not presented), so textures, the
 * combiner, depth, viewport and blending are exactly what the run would get.
 */
static bool gevr_mesh_run_visible(const GevrStaticMeshRun* run)
{
    float mp[16];
    memcpy(mp, rsp.MP_matrix, sizeof(mp));
    gfx_adjust_mp_for_aspect_ratio(mp);   // where the draw will put it
    if (gevrMeshBoundsVisible(run->lo, run->hi, mp, vr_clip_margin_x_const,
                             vr_clip_margin_x_w, vr_clip_margin_y_w, GEVR_FAR_DEPTH_SCALE)) return true;
    if (s_gevrPresentReady) {
        float presented[16];
        for (int c = 0; c < 4; c++)
            for (int r = 0; r < 4; r++)
                presented[c*4+r] = s_gevrPresentA[r][0]*mp[c*4] + s_gevrPresentA[r][1]*mp[c*4+1] +
                                   s_gevrPresentA[r][3]*mp[c*4+3] + (c == 3 ? s_gevrPresentB[r] : 0);
        if (gevrMeshBoundsVisible(run->lo, run->hi, presented, vr_clip_margin_x_const,
                                 vr_clip_margin_x_w, vr_clip_margin_y_w, GEVR_FAR_DEPTH_SCALE)) return true;
    }
    if (gfx_rapi->get_clip_parameters().invert_y)
        for (int c = 0; c < 4; c++) mp[c*4+1] = -mp[c*4+1];
    return gfx_rapi->scope_sees_mesh && gfx_rapi->scope_sees_mesh(mp, run->lo, run->hi);
}

static bool gevr_mesh_draw_run(GevrStaticMesh* m, const GevrStaticMeshRun* run, GevrSkinDraw* skin) {
    // These runs cannot contribute a pixel. Consuming them here avoids posing
    // every Bean vertex on the CPU before gfx_sp_tri1 discards the triangles.
    if (rsp.modelview_hidden_stack[rsp.modelview_matrix_stack_size - 1] ||
        (!gevrCullOff && (rsp.geometry_mode & G_CULL_BOTH) == G_CULL_BOTH)) {
        s_gevrMeshCulled++;
        s_gevrMeshCulledTris += run->indexCount / 3;
        return true;
    }
    if (!s_gevrMeshOn || (skin && !s_gevrSkinOn) || gfx_rapi->draw_mesh == nullptr || run->indexCount == 0 ||
        s_beanFadeAlpha < 255) {   // a fading body's few draws take the CPU path, which fades
        return false;
    }
    if (!skin && run->hasBounds && (fbActive || vr_is_initialized()) &&
        !rsp.modelview_hidden_stack[rsp.modelview_matrix_stack_size - 1] && !gevrCullOff && !gevrCullMirror &&
        !gevr_mesh_run_visible(run)) {
        s_gevrMeshCulled++;
        s_gevrMeshCulledTris += run->indexCount / 3;
        return true; // consume the run without a GPU draw or CPU vertex walk
    }
    // Rooms remain unlit. Skins supply fitted influences, lights and culling;
    // colour tables, generated UVs and backface depth pushes use the CPU.
    if ((!skin && (rsp.geometry_mode & (G_LIGHTING | G_CULL_FRONT))) ||
        (rsp.geometry_mode & G_TEXTURE_GEN) ||
        (rsp.geometry_mode & G_CULL_BOTH) == G_CULL_BOTH || rsp.vertex_colors != nullptr ||
        rsp.modelview_hidden_stack[rsp.modelview_matrix_stack_size - 1] ||
        ((gevrCullOff || (!skin && gevrCullMirror)) && (rsp.geometry_mode & G_CULL_BOTH)) ||
        !(fbActive || vr_is_initialized())) {
        s_gevrMeshFallbacks++;
        return false;
    }
    for (int i = 0; i < 3; i++) {
        struct LoadedVertex* d = &rsp.loaded_vertices[MAX_VERTICES + i];
        memset(d, 0, sizeof(*d));
        d->x = i == 1 ? 0.5f : 0.0f;
        d->y = i == 2 ? 0.5f : 0.0f;
        d->w = 1.0f;
    }
    s_gevrMeshState.ok = false;
    s_gevrMeshProbe = true;
    const uint32_t geometry = rsp.geometry_mode;
    rsp.geometry_mode &= ~G_CULL_BOTH; // the probe establishes state; GL culls real vertices
    gfx_sp_tri1(MAX_VERTICES, MAX_VERTICES + 1, MAX_VERTICES + 2, false);
    s_gevrMeshProbe = false;
    rsp.geometry_mode = geometry;
    --gevr_perf_tri_calls;
    struct GfxMeshDrawParams params;
    if (!s_gevrMeshState.ok || s_gevrMeshState.use_grayscale ||
        s_gevrMeshState.num_inputs > GFX_MESH_MAX_INPUTS || s_gevrMeshState.clip.z_is_from_0_to_1 ||
        !gevr_mesh_params(&params)) {
        s_gevrMeshFallbacks++;
        return false;
    }
    params.world_vertices = m->worldVertices != 0;
    if (skin) {
        params.skinned = true;
        params.palette = skin->palette;
        {
            // the pose on the delayed timeline too, not only the body (gevr_interp.h)
            const float* shown = nullptr;
            static_assert(sizeof(params.palette.rows) == sizeof(float) * GEVR_INTERP_BONES * 12, "bones");
            s_interpSkin = gevrInterpSkin(s_interpSlot, &skin->palette.rows[0][0], skin->palette.valid, &shown);
            if (shown != nullptr) memcpy(params.palette.rows, shown, sizeof(params.palette.rows));
        }
        params.num_wounds = skin->numWounds < 0 ? 0 : skin->numWounds > GEVR_SKIN_WOUNDS ? GEVR_SKIN_WOUNDS : skin->numWounds;
        memcpy(params.wounds, skin->wounds, sizeof(params.wounds));
        params.cull = (geometry & G_CULL_BACK) ? 1 : (geometry & G_CULL_FRONT) ? 2 : 0;
        // a cut body draws both faces (GevrSkinDraw.twoSided)
        if (skin->twoSided) params.cull = 0;
        // Mirrored controller roles reverse winding just as the CPU path does.
        if (params.cull && gevrCullMirror) params.cull = params.cull == 1 ? 2 : 1;
        // The MP uniform negates y on an inverted target, reversing winding.
        if (params.cull && s_gevrMeshState.clip.invert_y) params.cull = -params.cull;
        params.lit = (geometry & G_LIGHTING) != 0;
        params.authored_color = skin->authoredColor != 0;
        if (params.lit) {
            if (rsp.current_num_lights < 1 || rsp.current_num_lights > MAX_LIGHTS + 1) return false;
            params.num_lights = rsp.current_num_lights - 1;
            for (int k = 0; k < 3; k++)
                params.ambient[k] = rsp.current_lights[params.num_lights].col[k];
            for (int i = 0; i < params.num_lights; i++) {
                calculate_normal_dir(&rsp.current_lights[i], params.light_dir[i]);
                for (int k = 0; k < 3; k++) params.light_color[i][k] = rsp.current_lights[i].col[k];
            }
        }
    }
    {
        params.fog[0] = rdp.fog_color.r / 255.0f;
        params.fog[1] = rdp.fog_color.g / 255.0f;
        params.fog[2] = rdp.fog_color.b / 255.0f;
        params.fog[3] = rdp.fog_color.a / 255.0f;
        params.fog_enabled = (geometry & G_FOG) != 0;
        params.fog_mul = rsp.fog_mul;
        params.fog_offset = rsp.fog_offset;
        params.fog_linear = s_beanRoomFogLinear;
        if (params.fog_linear) { params.fog_mul = s_beanRoomFogLine[0]; params.fog_offset = s_beanRoomFogLine[1]; }
        memset(params.fog_radial, 0, sizeof(params.fog_radial));
        if (params.fog_linear && s_beanRoomFogRadial) { gevr_fog_radial_scale(params.fog_radial); params.fog_radial[3] = 1.0f; }
        // Bean's line unclamped at the corners, flat and stereo (the fragment clamps, see gfx_sp_vertex)
        // (uMeshFogEye.z, gfx_opengl.cpp)
        params.fog_radial[2] = params.fog_linear ? 1.0f : 0.0f;
        if (!gevr_fog_on() && params.fog_enabled) {   // Fog Off: a line of nothing
            params.fog_linear = true;
            params.fog_mul = 0.0f;
            params.fog_offset = 0.0f;
            memset(params.fog_radial, 0, sizeof(params.fog_radial));
        }
    }
    if (!skin) {
        // an HD room seen from outside the level (G_GEVR_ROOM_STATE): its backs culled
        params.cull = (geometry & G_CULL_BACK) ? 1 : 0;
        if (params.cull && s_gevrMeshState.clip.invert_y) params.cull = -params.cull;
    }
    params.invert_y = s_gevrMeshState.clip.invert_y;
    params.has_bounds = !skin && run->hasBounds;
    memcpy(params.lo, run->lo, sizeof(params.lo));
    memcpy(params.hi, run->hi, sizeof(params.hi));
    gfx_flush();   // what came before draws first
    const bool made = m->gpu == nullptr;
    const bool shared = m->gpuVertices != nullptr;   // each distinct vertex once (Bean skins)
    gfx_opengl_interp_mesh_slot(s_interpSlot, skin ? s_interpSkin : 0);   // its matrix is the slot's (gevr_interp_fix_mp)
    s_interpSkin = 0;
    if (!gfx_rapi->draw_mesh(&m->gpu, shared ? m->gpuVertices : m->vertices,
                             shared ? m->numGpuVertices : m->numVertices,
                             shared ? m->gpuIndices : m->indices, m->numIndices,
                             run->firstIndex, run->indexCount, &params)) {
        s_gevrMeshFallbacks++;
        return false;
    }
    if (made && m->gpu != nullptr) {
        s_gevrMeshLive.push_back(m);
    }
    const uint32_t tris = run->indexCount / 3;
    gevr_perf_draws++;
    gevr_perf_tris += tris;
    g_gevrTrisThisFrame += tris;
    if (gevrRoomDl) {
        gevr_perf_room_tris += tris;
    }
    s_gevrMeshDraws++;
    s_gevrMeshTris += tris;
    if (skin) { s_gevrSkinDraws++; s_gevrSkinTris += tris; }
    return true;
}

extern "C" void gfx_opengl_mesh_settle(void);
/*
 * Crash context (reports repo #19/#20, 2026-11-12: a vertex load read freed
 * heap memory, and the tombstone held nothing of the list that asked for it).
 * Each open display list's start and current command, a store a command; a
 * crash on the thread running them logs the commands around the one that ran,
 * the segments and the game heap (port/src/crash.c calls gevrGfxCrashContext
 * before the system's crash report), so the next report shows what wrote it.
 * Nothing is skipped or recovered: the crash goes on as before.
 */
#include "system.h"
#include <csignal>
extern "C" unsigned long gevrCrashThreadId(void);              // crash.c
extern "C" void* gevrCrashNoAccessPage(void);                   // crash.c: the crash test's target
extern "C" void gevrCrashLogMaps(const char* what, const void* addr);   // crash.c
extern "C" void gevrCrashLog(const char* fmt, ...);            // crash.c: a crash-time log line
extern "C" unsigned char* gevrHeapTlbBlock(void);               // gevr_romload.c: the 16 MB game heap's end
#define GEVR_DL_TRACK 8
static const Gfx* volatile s_dlStart[GEVR_DL_TRACK];   // each open list's start (a branch's target after one)
static const Gfx* volatile s_dlAt[GEVR_DL_TRACK];      // and the command it runs
static volatile int s_dlDepth;                          // lists open now: 0 = not drawing
static volatile unsigned long s_dlThread;               // the thread drawing them
static const void* volatile s_dlVtx;                    // the last vertex load's resolved address
static volatile int s_gevrCrashTest;                    // gevr_crashtest.txt: the next top-level load faults
static int s_gevrHangTest;                              // gevr_crashtest.txt "hang": a frame stops for 9 s
static int s_gevrHackDataTest;                          // gevr_crashtest.txt "d": gevr_hackdata.txt's lines logged
static int s_gevrVertexTest;                            // gevr_crashtest.txt "v": a vertex load past the buffer
struct GevrDlTrack {
    const int depth;
    explicit GevrDlTrack(const Gfx* start) : depth(s_dlDepth) {
        s_dlDepth = depth + 1;
        if (depth < GEVR_DL_TRACK) s_dlStart[depth] = start;
    }
    ~GevrDlTrack() { s_dlDepth = depth; }
    void at(const Gfx* cmd) const {
        if (depth < GEVR_DL_TRACK) s_dlAt[depth] = cmd;
    }
    void branch(const Gfx* to) const {
        if (depth < GEVR_DL_TRACK) s_dlStart[depth] = to;
    }
};

static const char* gevrDlOpName(uint8_t op) {
    switch (op) {
        case (uint8_t)G_VTX: return "VTX";
        case (uint8_t)G_GEVR_WORLD_VTX: return "GEVR_WORLD_VTX";
        case (uint8_t)G_DL: return "DL";
        case (uint8_t)G_ENDDL: return "ENDDL";
        case (uint8_t)G_MTX: return "MTX";
        case (uint8_t)G_POPMTX: return "POPMTX";
        case (uint8_t)G_TRI1: return "TRI1";
        case (uint8_t)G_TRI4: return "TRI4";
        case (uint8_t)G_TEXTURE: return "TEXTURE";
        case (uint8_t)G_SETTIMG: return "SETTIMG";
        case (uint8_t)G_SETTILE: return "SETTILE";
        case (uint8_t)G_SETTILESIZE: return "SETTILESIZE";
        case (uint8_t)G_LOADBLOCK: return "LOADBLOCK";
        case (uint8_t)G_LOADTILE: return "LOADTILE";
        case (uint8_t)G_LOADTLUT: return "LOADTLUT";
        case (uint8_t)G_SETCOMBINE: return "SETCOMBINE";
        case (uint8_t)G_SETOTHERMODE_L: return "SETOTHERMODE_L";
        case (uint8_t)G_SETOTHERMODE_H: return "SETOTHERMODE_H";
        case (uint8_t)G_SETGEOMETRYMODE: return "SETGEOMETRYMODE";
        case (uint8_t)G_CLEARGEOMETRYMODE: return "CLEARGEOMETRYMODE";
        case (uint8_t)G_MOVEWORD: return "MOVEWORD";
        case (uint8_t)G_MOVEMEM: return "MOVEMEM";
        case (uint8_t)G_SETPRIMCOLOR: return "SETPRIMCOLOR";
        case (uint8_t)G_SETENVCOLOR: return "SETENVCOLOR";
        case (uint8_t)G_SETFOGCOLOR: return "SETFOGCOLOR";
        case (uint8_t)G_SETBLENDCOLOR: return "SETBLENDCOLOR";
        case (uint8_t)G_NOOP: return "NOOP";
        case (uint8_t)G_RDPPIPESYNC: return "RDPPIPESYNC";
        case (uint8_t)G_RDPTILESYNC: return "RDPTILESYNC";
        case (uint8_t)G_RDPLOADSYNC: return "RDPLOADSYNC";
        case (uint8_t)G_TEXRECT: return "TEXRECT";
        case (uint8_t)G_TEXRECTFLIP: return "TEXRECTFLIP";
        case (uint8_t)G_SETCIMG: return "SETCIMG";
        case (uint8_t)G_SETZIMG: return "SETZIMG";
        case (uint8_t)G_SETSCISSOR: return "SETSCISSOR";
        case (uint8_t)G_SETFILLCOLOR: return "SETFILLCOLOR";
        case (uint8_t)G_FILLRECT: return "FILLRECT";
        case (uint8_t)G_SETPRIMDEPTH: return "SETPRIMDEPTH";
        case (uint8_t)G_RDPFULLSYNC: return "RDPFULLSYNC";
        case (uint8_t)G_LOADTLUT2: return "LOADTLUT2";
        case (uint8_t)G_GEVR_SKIN: return "GEVR_SKIN";
        case (uint8_t)G_GEVR_MESH: return "GEVR_MESH";
        default: return "";
    }
}

static void gevrDlLogCommand(int depth, const Gfx* start, const Gfx* c, const char* mark) {
    const uint8_t op = (uint8_t)(c->words.w0 >> 24);
    gevrCrashLog("crashdl: %d %s+0x%05llx %08x %016llx %s", depth, mark,
                 (unsigned long long)((const char*)c - (const char*)start), (unsigned)c->words.w0,
                 (unsigned long long)c->words.w1, gevrDlOpName(op));
}

/* From crash.c's handler on the crashing thread: 1 when it was drawing. */
extern "C" int gevrGfxCrashContext(const void* fault) {
    const int depth = s_dlDepth;
    if (depth <= 0 || s_dlThread != gevrCrashThreadId()) return 0;
    const unsigned char* heapEnd = gevrHeapTlbBlock();
    const unsigned char* heap = heapEnd ? heapEnd - 16 * 1024 * 1024 : nullptr;
    gevrCrashLog("crashdl: crashed drawing: fault %p, %d list%s deep, last vertex load %p, game heap %p-%p",
                 fault, depth, depth == 1 ? "" : "s", s_dlVtx, (const void*)heap, (const void*)heapEnd);
    const int shown = depth < GEVR_DL_TRACK ? depth : GEVR_DL_TRACK;
    for (int d = 0; d < shown; d++) {
        const Gfx* start = s_dlStart[d];
        const Gfx* at = s_dlAt[d];
        if (!start || !at || at < start) continue;
        const bool inner = d == shown - 1;
        gevrCrashLog("crashdl: list %d at %p, command %lld", d, (const void*)start, (long long)(at - start));
        // the latest game tag (G_NOOP 0x4745xxxx) before the command, however far back
        for (const Gfx* c = at; c >= start; c--) {
            if ((uint8_t)(c->words.w0 >> 24) == (uint8_t)G_NOOP && ((uint32_t)c->words.w1 & 0xffff0000u) == 0x47450000u) {
                gevrDlLogCommand(d, start, c, "tag ");
                break;
            }
        }
        // the commands it ran before this one (all of them were read, so readable), it, and a few after
        const int before = inner ? 40 : 6;
        const Gfx* from = at - start > before ? at - before : start;
        for (const Gfx* c = from; c < at; c++) gevrDlLogCommand(d, start, c, "    ");
        gevrDlLogCommand(d, start, at, ">>> ");
        if (inner && (uint8_t)(at->words.w0 >> 24) != (uint8_t)G_ENDDL) {
            for (const Gfx* c = at + 1; c <= at + 4; c++) {
                gevrDlLogCommand(d, start, c, "    ");
                if ((uint8_t)(c->words.w0 >> 24) == (uint8_t)G_ENDDL) break;
            }
        }
    }
    {
        char line[400];
        int len = 0;
        for (int i = 0; i < 16; i++) {
            if (segmentPointers[i] && len < (int)sizeof(line) - 32)
                len += snprintf(line + len, sizeof(line) - len, " %d=%p", i, (void*)segmentPointers[i]);
        }
        gevrCrashLog("crashdl: segments%s", len ? line : " none");
    }
    gevrCrashLogMaps("fault", fault);
    if (s_dlVtx && ((uintptr_t)s_dlVtx >> 12) != ((uintptr_t)fault >> 12)) gevrCrashLogMaps("last vertex load", s_dlVtx);
    return 1;
}

/* The crash test: with gevr_crashtest.txt in the files folder (the PC: beside the
 * exe) when the game starts, the first top-level vertex load reads a page no one
 * may read; the crash report then shows crashdl lines before the system's own. A
 * file saying "tkill" instead sends this thread SIGSEGV, as the watchdog does (no
 * crashdl lines: the system's report must still come). Looked for once, at the
 * first frame: no file is polled while the game runs (on the Quest /sdcard is
 * FUSE, where even a missing file is a trip through its daemon). */
static void gevrMaybeCrashTest(void) {
    static bool checked;
    if (checked) return;
    checked = true;
#ifdef ANDROID
    const char* marker = "/sdcard/Android/data/com.gevr.port/files/gevr_crashtest.txt";
#else
    const char* marker = "gevr_crashtest.txt";
#endif
    if (FILE* f = gevrControlOpen(marker, "rb")) {
        const int first = fgetc(f);
        const int tkill = first == 't';
        fclose(f);
        remove(marker);
        sysLogPrintf(LOG_ERROR, "crashdl: crash test armed (%s%s)", marker, tkill ? ", tkill" : first == 'h' ? ", hang"
                     : first == 'd' ? ", hack data" : first == 'v' ? ", vertex load" : "");
        if (first == 'v') {
            s_gevrVertexTest = 1;   // gevrMaybeVertexTest: a real fallback site, no fault of its own
            return;
        }
        if (first == 'd') {
            s_gevrHackDataTest = 1;   // gevrMaybeHackDataTest: no fault, "hack data: " lines
            return;
        }
        if (first == 'h') {
            s_gevrHangTest = 1;   // gevrMaybeHangTest: no fault, a stop
            return;
        }
#ifndef _WIN32
        if (tkill) raise(SIGSEGV);
#endif
        s_gevrCrashTest = 1;
    }
}

/* The frame watchdog's test (gevr_engine_shim.c, test_pc_watchdog.py): a file
 * saying "hang" stops the game thread for 9 s at its 300th frame, in this
 * function, which the watchdog's stack of the game thread must then show. */
extern "C" __attribute__((noinline)) void gevrCrashTestHang(void) {
    sysLogPrintf(LOG_ERROR, "crashdl: hang test: the game thread stops for 9 s in gevrCrashTestHang at %p",
                 (void*)&gevrCrashTestHang);
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(9);
    while (std::chrono::steady_clock::now() < until) {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
}

/* The community hack exit's test (gevr_modpack.h, test_hack_reports.py): with
 * gevr_crashtest.txt saying "d" at the start, gevr_hackdata.txt (beside it) is
 * looked for every quarter second; each of its lines is logged the way a fallback
 * for data the port can't play logs one ("hack data: <line>"), and the file deleted.
 * No file is looked for in a run that did not ask. */
static void gevrMaybeHackDataTest(void) {
    static int frames;
    if (!s_gevrHackDataTest || (++frames % 15) != 0) return;
#ifdef ANDROID
    const char* path = "/sdcard/Android/data/com.gevr.port/files/gevr_hackdata.txt";
#else
    const char* path = "gevr_hackdata.txt";
#endif
    FILE* f = gevrControlOpen(path, "rb");
    if (!f) return;
    char line[200];
    while (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (line[0]) sysLogPrintf(LOG_WARNING, "hack data: %s", line);
    }
    fclose(f);
    remove(path);
}

/* The fallback test (test_hack_reports.py f): with gevr_crashtest.txt saying "v" at the
 * start, the 120th frame loads 200 vertices into the 128-vertex buffer, as a hack's list
 * may (gfx_sp_vertex). GoldenEye and the built-in campaigns stop there with a fatal and
 * its crash report; an imported hack's run drops the rest with a "hack data:" line, which
 * ends it (system.h sysFatalUnlessHack). */
static void gevrMaybeVertexTest(void) {
    static int frames;
    if (s_gevrVertexTest && ++frames == 120) {
        static Vtx verts[200];
        s_gevrVertexTest = 0;
        sysLogPrintf(LOG_NOTE, "crashdl: vertex test: 200 vertices into the %d-vertex buffer", MAX_VERTICES);
        gfx_sp_vertex(200, 0, verts);
    }
}

static void gevrMaybeHangTest(void) {
    static int frames;
    if (s_gevrHangTest && ++frames == 300) {
        s_gevrHangTest = 0;
        gevrCrashTestHang();
    }
}

#ifdef GEVR
/* the watch's capture, encoded for gevr_companion.c (layout in gevr_companion.h,
 * GEVR_COMP_MODEL), and taken from there once */
static std::mutex s_gevrCapOutLock;
static std::vector<uint8_t> s_gevrCapOut;
static int s_gevrCapOutItem = -1;

static void gevr_cap_put(std::vector<uint8_t> &o, const void *p, size_t n) {
    o.insert(o.end(), (const uint8_t *)p, (const uint8_t *)p + n);
}

/*
 * A house breach's hole (VR_HOUSE_PORTAL_MARK / _CLEAR, gevr_house_slice.c): its quad sets
 * the modes it draws with, and the slice's rooms, whose lists set only part of theirs, must
 * not inherit them. The state a quad changes is kept at its tag and put back at the next
 * (TEST after MARK, OFF after CLEAR), so the rooms draw as if it had never been there.
 */
static struct {
    bool kept;
    uint32_t geometry_mode, other_mode_l, other_mode_h;
    uint64_t combine_mode;
    struct RGBA prim_color, fill_color;
    uint8_t prim_lod_fraction, tex_min_lod;
    float modelview[4][4], mp[4][4];
    bool hidden;
} s_gevrPortalKept;

static void gevr_portal_keep(bool keep) {
    if (keep) {
        s_gevrPortalKept.kept = true;
        s_gevrPortalKept.geometry_mode = rsp.geometry_mode;
        s_gevrPortalKept.other_mode_l = rdp.other_mode_l;
        s_gevrPortalKept.other_mode_h = rdp.other_mode_h;
        s_gevrPortalKept.combine_mode = rdp.combine_mode;
        s_gevrPortalKept.prim_color = rdp.prim_color;
        s_gevrPortalKept.fill_color = rdp.fill_color;
        s_gevrPortalKept.prim_lod_fraction = rdp.prim_lod_fraction;
        s_gevrPortalKept.tex_min_lod = rdp.tex_min_lod;
        if (rsp.modelview_matrix_stack_size > 0) {
            memcpy(s_gevrPortalKept.modelview, rsp.modelview_matrix_stack[rsp.modelview_matrix_stack_size - 1], sizeof(s_gevrPortalKept.modelview));
            s_gevrPortalKept.hidden = rsp.modelview_hidden_stack[rsp.modelview_matrix_stack_size - 1];
        }
        memcpy(s_gevrPortalKept.mp, rsp.MP_matrix, sizeof(s_gevrPortalKept.mp));
        return;
    }
    if (!s_gevrPortalKept.kept) return;
    s_gevrPortalKept.kept = false;
    rsp.geometry_mode = s_gevrPortalKept.geometry_mode;
    rdp.other_mode_l = s_gevrPortalKept.other_mode_l;
    rdp.other_mode_h = s_gevrPortalKept.other_mode_h;
    rdp.combine_mode = s_gevrPortalKept.combine_mode;
    rdp.prim_color = s_gevrPortalKept.prim_color;
    rdp.fill_color = s_gevrPortalKept.fill_color;
    rdp.prim_lod_fraction = s_gevrPortalKept.prim_lod_fraction;
    rdp.tex_min_lod = s_gevrPortalKept.tex_min_lod;
    if (rsp.modelview_matrix_stack_size > 0) {
        memcpy(rsp.modelview_matrix_stack[rsp.modelview_matrix_stack_size - 1], s_gevrPortalKept.modelview, sizeof(s_gevrPortalKept.modelview));
        rsp.modelview_hidden_stack[rsp.modelview_matrix_stack_size - 1] = s_gevrPortalKept.hidden;
    }
    memcpy(rsp.MP_matrix, s_gevrPortalKept.mp, sizeof(rsp.MP_matrix));
}

static void gevr_capture_begin(uint32_t tag) {
    const int serial = (int)((tag >> 8) & 0xFF);
    s_gevrCapture = true;
    s_gevrCapRecord = serial != s_gevrCapSerial;
    s_gevrCapSerial = serial;
    // 0x5743 an item, 0x5745 a picture, 0x5746 a font, 0x5747 a portrait (GEVR_COMP_ASK_*): kind << 8 | id
    const uint32_t prefix = tag >> 16;
    s_gevrCapKind = prefix == 0x5743u ? 0 : (int)(prefix - 0x5744u);
    s_gevrCapItem = (s_gevrCapKind << 8) | (int)(tag & 0xFF);
    s_gevrCapIcon = s_gevrCapKind != 0 || ((tag & 0xFF) >= 0x80 && (tag & 0xFF) < 0xFD);   // GEVR_COMP_MODEL_AMMO | item
    s_gevrCapChar = 0;
    s_gevrCapWait = false;
    s_gevrCapRsp = rsp;
    s_gevrCapRdp = rdp;
    extern float gfx_decal_proj_z;
    s_gevrCapDecalZ = gfx_decal_proj_z;
    s_gevrCapTexCur = -2;
    s_gevrCapTex.clear();
    s_gevrCapVerts.clear();
}

/* A font's capture (s_gevrCapKind 2, gevr_companion_game.c companionFontDraw):
 * each glyph's rectangle, cropped to the part its coordinates draw and turned
 * as they run, as coverage (the alpha, or the brightness of an opaque
 * picture), no taller than 64 (boxes averaged). gevr_companion.c makes the
 * TrueType font from them and the game's metrics. The layout:
 *   'F', u8 font, u8 glyphs, u8 0; then each: u8 character, u8 0, u16 w, u16 h, w*h coverage, rows top down */
static void gevr_capture_font(void) {
    std::vector<uint8_t> o = { 'F', (uint8_t)(s_gevrCapItem & 0xFF), 0, 0 };
    int glyphs = 0;
    for (int ch = 0x21; ch <= 0x7E; ch++) {
        const GevrCapVert *first = nullptr;
        float u0 = 1e30f, u1 = -1e30f, v0 = 1e30f, v1 = -1e30f, yTop = -1e30f, vTop = 0, vBot = 0, xLeft = 1e30f, uLeft = 0, uRight = 0;
        float yBot = 1e30f, xRight = -1e30f;
        for (const GevrCapVert &c : s_gevrCapVerts) {
            if (c.ch != ch || c.tex < 0) continue;
            if (first == nullptr) first = &c;
            if (c.tex != first->tex) continue;
            u0 = std::min(u0, c.u); u1 = std::max(u1, c.u); v0 = std::min(v0, c.v); v1 = std::max(v1, c.v);
            if (c.y > yTop) { yTop = c.y; vTop = c.v; }
            if (c.y < yBot) { yBot = c.y; vBot = c.v; }
            if (c.x < xLeft) { xLeft = c.x; uLeft = c.u; }
            if (c.x > xRight) { xRight = c.x; uRight = c.u; }
        }
        if (first == nullptr) continue;
        const GevrCapTex &t = s_gevrCapTex[(size_t)first->tex];
        auto span = [](float a, float b, uint32_t n, uint32_t &lo, uint32_t &hi) {
            lo = (uint32_t)std::clamp(lrintf(std::max(0.0f, a) * (float)n), 0L, (long)n);
            hi = (uint32_t)std::clamp(lrintf(std::min(1.0f, b) * (float)n), (long)lo, (long)n);
        };
        uint32_t x0, x1, y0, y1;
        span(u0, u1, t.w, x0, x1);
        span(v0, v1, t.h, y0, y1);
        if (x1 <= x0 || y1 <= y0) continue;
        const bool flipV = vTop > vBot, flipH = uLeft > uRight;   // y is up here: the top's v below the bottom's is upright
        bool opaque = true;
        for (size_t i = 3; i < t.rgba.size(); i += 4) opaque &= t.rgba[i] == 255;
        const uint32_t cw = x1 - x0, chh = y1 - y0;
        uint32_t step = 1;
        while (chh / step > 64) step++;
        const uint32_t ow = std::max(1u, cw / step), oh = std::max(1u, chh / step);
        const uint8_t head[6] = { (uint8_t)ch, 0, (uint8_t)(ow & 0xFF), (uint8_t)(ow >> 8), (uint8_t)(oh & 0xFF), (uint8_t)(oh >> 8) };
        gevr_cap_put(o, head, 6);
        for (uint32_t y = 0; y < oh; y++)
            for (uint32_t x = 0; x < ow; x++) {
                uint32_t sum = 0, count = 0;
                for (uint32_t by = 0; by < step; by++)
                    for (uint32_t bx = 0; bx < step; bx++) {
                        uint32_t sx = x * step + bx, sy = y * step + by;
                        if (sx >= cw || sy >= chh) continue;
                        if (flipH) sx = cw - 1 - sx;
                        if (flipV) sy = chh - 1 - sy;
                        const uint8_t *p = &t.rgba[((size_t)(y0 + sy) * t.w + x0 + sx) * 4];
                        sum += opaque ? (uint32_t)(p[0] * 30 + p[1] * 59 + p[2] * 11) / 100 : p[3];
                        count++;
                    }
                o.push_back((uint8_t)(count ? sum / count : 0));
            }
        glyphs++;
    }
    o[2] = (uint8_t)glyphs;
    sysLogPrintf(LOG_NOTE, "watch font: font %d, %d glyphs, %zu bytes", s_gevrCapItem & 0xFF, glyphs, o.size());
    std::lock_guard<std::mutex> lock(s_gevrCapOutLock);
    s_gevrCapOut = std::move(o);
    s_gevrCapOutItem = s_gevrCapItem;
}

static void gevr_capture_end(void) {
    if (!s_gevrCapture) return;
    rsp = s_gevrCapRsp;   // as if the model had never been there
    rdp = s_gevrCapRdp;
    extern float gfx_decal_proj_z;
    gfx_decal_proj_z = s_gevrCapDecalZ;   // the decals after it keep the level's bias
    s_gevrCapture = false;
    if (!s_gevrCapRecord) return;
    s_gevrCapRecord = false;
    if (s_gevrCapWait) {   // the native picture would stick on the watch: its ask comes again in 3 s
        sysLogPrintf(LOG_NOTE, "watch model: item %d waits for its texture pack picture", s_gevrCapItem);
        return;
    }
    const size_t n = s_gevrCapVerts.size();
    if (n == 0) {
        sysLogPrintf(LOG_NOTE, "watch model: item %d drew no triangles", s_gevrCapItem);
        return;
    }
    if (s_gevrCapKind == 2) { gevr_capture_font(); return; }   // a font: its glyphs, not a model
    float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f };
    for (const GevrCapVert &c : s_gevrCapVerts) {
        const float p[3] = { c.x, c.y, c.z };
        for (int a = 0; a < 3; a++) { lo[a] = std::min(lo[a], p[a]); hi[a] = std::max(hi[a], p[a]); }
    }
    float centre[3], radius = 0;
    for (int a = 0; a < 3; a++) {
        centre[a] = (lo[a] + hi[a]) * 0.5f;
        radius = std::max(radius, (hi[a] - lo[a]) * 0.5f);
    }
    if (radius <= 0) radius = 1;

    std::vector<uint8_t> o;
    const uint8_t head[4] = { 1, (uint8_t)s_gevrCapItem, (uint8_t)s_gevrCapTex.size(), 0 };
    gevr_cap_put(o, head, 4);   // the group count is filled in below
    gevr_cap_put(o, centre, sizeof(centre));
    gevr_cap_put(o, &radius, sizeof(radius));
    for (const GevrCapTex &t : s_gevrCapTex) {
        bool twoAlphas = true;
        for (size_t i = 3; i < t.rgba.size(); i += 4) twoAlphas &= t.rgba[i] == 0 || t.rgba[i] == 255;
        const uint8_t th[4] = { (uint8_t)t.w, (uint8_t)t.h, (uint8_t)(t.flags | (twoAlphas ? 0 : 0x10)), 0 };
        gevr_cap_put(o, th, 4);
        for (size_t i = 0; i < t.rgba.size(); i += 4) {
            const uint8_t *p = &t.rgba[i];
            const uint16_t px = twoAlphas
                ? (uint16_t)(((p[0] >> 3) << 11) | ((p[1] >> 3) << 6) | ((p[2] >> 3) << 1) | (p[3] >= 128 ? 1 : 0))
                : (uint16_t)(((p[0] >> 4) << 12) | ((p[1] >> 4) << 8) | ((p[2] >> 4) << 4) | (p[3] >> 4));
            gevr_cap_put(o, &px, 2);
        }
    }
    uint8_t groups = 0;
    for (int tex = -1; tex < (int)s_gevrCapTex.size(); tex++) {
        uint16_t count = 0;
        for (size_t i = 0; i < n; i += 3) count += s_gevrCapVerts[i].tex == tex ? 3 : 0;
        if (count == 0) continue;
        const uint8_t gh[2] = { (uint8_t)(tex < 0 ? 0xFF : tex), 0 };
        gevr_cap_put(o, gh, 2);
        gevr_cap_put(o, &count, 2);
        for (size_t i = 0; i < n; i++) {
            const GevrCapVert &c = s_gevrCapVerts[i];
            if (c.tex != tex) continue;
            const float p[3] = { c.x, c.y, c.z };
            int16_t q[5];
            for (int a = 0; a < 3; a++) q[a] = (int16_t)lrintf(std::clamp((p[a] - centre[a]) / radius, -1.0f, 1.0f) * 32767.0f);
            q[3] = (int16_t)lrintf(std::clamp(c.u * 512.0f, -32767.0f, 32767.0f));
            q[4] = (int16_t)lrintf(std::clamp(c.v * 512.0f, -32767.0f, 32767.0f));
            gevr_cap_put(o, q, sizeof(q));
            gevr_cap_put(o, c.c, 4);
        }
        groups++;
    }
    o[3] = groups;
    sysLogPrintf(LOG_NOTE, "watch model: item %d, %zu triangles, %zu textures, %zu bytes",
                 s_gevrCapItem, n / 3, s_gevrCapTex.size(), o.size());
    std::lock_guard<std::mutex> lock(s_gevrCapOutLock);
    s_gevrCapOut = std::move(o);
    s_gevrCapOutItem = s_gevrCapItem;
}

/* gevr_companion.c: the newest capture, once: its bytes (up to cap) and item */
extern "C" int gfx_watch_model_take(int *item, uint8_t *out, int cap) {
    std::lock_guard<std::mutex> lock(s_gevrCapOutLock);
    if (s_gevrCapOutItem < 0 || s_gevrCapOut.empty()) return 0;
    const int size = (int)s_gevrCapOut.size();
    if (size > cap) {
        sysLogPrintf(LOG_WARNING, "watch model: item %d is %d bytes, more than %d", s_gevrCapOutItem, size, cap);
        s_gevrCapOutItem = -1;
        return 0;
    }
    memcpy(out, s_gevrCapOut.data(), (size_t)size);
    *item = s_gevrCapOutItem;
    s_gevrCapOutItem = -1;
    return size;
}
#endif

static void gfx_run_dl(Gfx* cmd) {
    GevrProfileSection profile(GEVR_TIME_DL);
    // puts("dl");
    int dummy = 0;
    char dlName[128];
    const char* fileName;

    Gfx* dListStart = cmd;
    uint64_t ourHash = -1;
    GevrStaticMesh* mesh = nullptr;   // G_GEVR_MESH: the runs this list draws from buffers
    uint32_t meshRun = 0;
    GevrSkinDraw* skin = nullptr;
    GevrDlTrack track(cmd);   // crash context (gevrGfxCrashContext)
    if (track.depth == 0) {   // a frame's list: whose thread, and the crash test's marker
        static thread_local const unsigned long tid = gevrCrashThreadId();
        s_dlThread = tid;
        gevrMaybeCrashTest();
        gevrMaybeHangTest();
        gevrMaybeHackDataTest();
        gevrMaybeVertexTest();
    }

    for (;;) {
        track.at(cmd);
        uint32_t opcode = cmd->words.w0 >> 24;
        // gfx_print_cmd(cmd);
        switch (opcode) {
            // RSP commands:
            case G_NOOP: {
                uint32_t tag_w1 = cmd->words.w1;
                if ((tag_w1 & 0xfffffffeu) == 0x47530000u) {
                    // --blood-probe: count actual renderer submissions between the markers.
                    static uint32_t start, tris;
                    gfx_flush();
                    if (tag_w1 & 1)
                        sysLogPrintf(LOG_NOTE, "blood: draws=%u tris=%u", gevr_perf_draws - start, gevr_perf_tris - tris);
                    start = gevr_perf_draws;
                    tris = gevr_perf_tris;
                    break;
                }
                if ((tag_w1 & 0xFFFFFFF8u) == 0x47540000u) {
                    // test hook "rdppast" (bondview2.c): tile (tag & 7) back to its power-on
                    // descriptor, all zeros (RGBA at 4 bits), as a hack's list draws a tile it
                    // never declared (RickrollEye, test_texture_formats_play.py)
                    memset(&rdp.texture_tile[tag_w1 & 7], 0, sizeof(rdp.texture_tile[0]));
                    rdp.textures_changed[0] = rdp.textures_changed[1] = true;
                    break;
                }
                if ((tag_w1 & 0xffff0000) == 0x47450000) {
                    if (tag_w1 == 0x4745ffff) {
                        if (gevrMenuTrace) {
                            vr_log("menubg-rsp: vertices=%u triangles=%u clipped=%u culled=%u submitted=%u geometry=%08x mode=%08x/%08x combine=%016llx",
                                gevrMenuVertices, gevrMenuTriangles, gevrMenuClipped, gevrMenuCulled,
                                gevrMenuTriangles-gevrMenuClipped-gevrMenuCulled, rsp.geometry_mode,
                                rdp.other_mode_h, rdp.other_mode_l, (unsigned long long)rdp.combine_mode);
                        }
                        gevrMenuTrace = false;
                    } else {
                        unsigned menu = tag_w1 & 31;
                        gevrMenuTrace = !(gevrMenuSeen & (1u << menu));
                        gevrMenuSeen |= 1u << menu;
                        gevrMenuVertices = gevrMenuTriangles = gevrMenuClipped = gevrMenuCulled = 0;
                        if (gevrMenuTrace) vr_log("menubg-rsp: begin menu=%u", menu);
                    }
                    break;
                }
                if ((tag_w1 & 0xFFFF0000u) == 0x56640000u) {
                    // GEVR_VOL_DL_TAG_PREFIX (issue #249): analytical 3D volumetric
                    // smoke/explosion batch drawn in-place in transparency order
                    gfx_flush();
                    if (rdp.viewport_or_scissor_changed) {
                        if (memcmp(&rdp.viewport, &rendering_state.viewport, sizeof(rdp.viewport)) != 0) {
                            gfx_rapi->set_viewport(rdp.viewport.x, rdp.viewport.y, rdp.viewport.width, rdp.viewport.height);
                            rendering_state.viewport = rdp.viewport;
                        }
                        if (memcmp(&rdp.scissor, &rendering_state.scissor, sizeof(rdp.scissor)) != 0) {
                            gfx_rapi->set_scissor(rdp.scissor.x, rdp.scissor.y, rdp.scissor.width, rdp.scissor.height);
                            rendering_state.scissor = rdp.scissor;
                        }
                        rdp.viewport_or_scissor_changed = false;
                    }
                    gfx_opengl_draw_volumetric((int)(tag_w1 & 0xFFFFu));
                    break;
                }
                if ((tag_w1 & 0xFFFF0000u) == 0x57430000u || ((tag_w1 >> 16) >= 0x5745u && (tag_w1 >> 16) <= 0x5747u)) {
                    // the Apple Watch's 3D item, picture, font or portrait (gevr_companion_game.c gevrCompanionModelDraw)
                    gevr_capture_begin(tag_w1);
                    break;
                }
                if ((tag_w1 & 0xFFFF0000u) == 0x57480000u) {
                    s_gevrCapChar = (uint8_t)(tag_w1 & 0xFF);   // a font's next glyph (gevr_companion_game.c companionFontDraw)
                    break;
                }
                if (tag_w1 == 0x57440000u) {
                    gevr_capture_end();
                    break;
                }
                if ((tag_w1 & GEVR_INTERP_TAG_MASK) == GEVR_INTERP_TAG_PREFIX) {
                    // gevr_interp.h: a prop's draws begin or end, or a player's view
                    gevr_interp_tag(tag_w1);
                    break;
                }
                if ((tag_w1 & 0xFFFF0000u) == 0x56650000u) {
                    // GEVR_DL_TAG_MASK_PREFIX (#386, bg.c): the lights of the view's set
                    // that reach the room drawn next (gevr_dlight.h)
                    if (gevrDlMask != (uint8_t)(tag_w1 & 0xFF)) {
                        gfx_flush();
                        gevrDlMask = (uint8_t)(tag_w1 & 0xFF);
                    }
                    break;
                }
                if ((tag_w1 & 0xFFFF0000u) == 0x56660000u) {
                    // GEVR_DL_TAG_SET_PREFIX (#386, lv.c): this view's staged lights
                    gfx_flush();
                    gevrDlSetId = (int)(tag_w1 & 0xFFFF);
                    gevrDlMask = 0;
                    break;
                }
                if ((tag_w1 & 0xFFFF0000u) == 0x566C0000u) {
                    // VR_PAINTER_BEGIN / VR_PAINTER_END (gevr_model.h, written into a
                    // model's list as tex.c expands it): the draws that follow are a
                    // painter's section of this reach in model units (0 ends it)
                    gfx_flush();
                    s_painterReachUnits = (uint16_t)(tag_w1 & 0xFFFF);
                    break;
                }
                if ((tag_w1 & 0xFFFF0000u) == 0x566D0000u) {
                    // VR_PAINTER_ALLOW (model.c subdraw): a first-person model, which
                    // the N64 drew without depth, is drawn (1) or done (0)
                    gfx_flush();
                    s_painterAllowed = (tag_w1 & 1) != 0;
                    s_painterReachUnits = 0;
                    break;
                }
                if ((tag_w1 & 0xFFFF0000u) == 0x56630000u) {
                    // VR_DEPTH_PULL_NEXT (model.c): the render mode set next is a held
                    // model's first list (1) or second (2) (s_depthPull)
                    s_depthPullArmed = (uint8_t)(tag_w1 & 0x0F);
                    break;
                }
                if ((tag_w1 & 0xFFFF0000u) == 0x56620000u) {
                    // VR_FADE_DEPTH (chr.c, propobj.c): the draws that follow are a
                    // prop fading at range, the low byte its fade (255 ends it)
                    gfx_flush();
                    gevrFadeDepthAlpha = (uint8_t)(tag_w1 & 0xFF);
                    break;
                }
                if ((tag_w1 & 0xFFFF0000u) == 0x565F0000u) {
                    // VR_HAND_DRAW (issue #53, gunfire.c gevrHandTag): the draws
                    // that follow controller (low bits - 1), the body (3,
                    // gevr_bodyslots.c), or none (0)
                    gfx_flush();
                    s_gevrPresentationHand = (int)(tag_w1 & 0xFF) - 1;
                    gfx_vr_eye_hand((int)(tag_w1 & 0xFF) - 1);
                    break;
                }
                switch (tag_w1) {
                    case 0x56520001: // Menu is open
                    case 0x56520000: // GoldenEye: menu closed
                        gfx_flush();
                        vr_dl_is_pause_or_menu = (tag_w1 & 0xFFFF) != 0; // VR
                        break;

                    case VR_MENU_HUD_CAPTURE_BEGIN_L:
                        is_weapon_hud = false;
                        gevr_capture_rdp_state(0, true);
                        gfx_vr_hud_capture_begin_L();
                        break;

                    case VR_MENU_HUD_CAPTURE_END_L:
                        is_weapon_hud = false;
                        gfx_vr_hud_capture_end_L();
                        gevr_capture_rdp_state(0, false);
                        break;

                    case VR_WEP_HUD_CAPTURE_BEGIN_R:
                        is_weapon_hud = true;
                        gevr_capture_rdp_state(1, true);
                        gfx_vr_hud_capture_begin_R();
                        break;

                    case VR_WEP_HUD_CAPTURE_END_R:
                        is_weapon_hud = true;
                        gfx_vr_hud_capture_end_R();
                        gevr_capture_rdp_state(1, false);
                        break;

                    case VR_WEP_HUD_CAPTURE_BEGIN_L:
                        is_weapon_hud = true;
                        gevr_capture_rdp_state(0, true);
                        gfx_vr_hud_capture_begin_L();
                        break;

                    case VR_WEP_HUD_CAPTURE_END_L:
                        is_weapon_hud = true;
                        gfx_vr_hud_capture_end_L();
                        gevr_capture_rdp_state(0, false);
                        break;

                    case VR_HUD_CAPTURE_BEGIN_H:
                        gevr_capture_rdp_state(2, true);
                        gfx_vr_hud_capture_begin_H();
                        break;

                    case VR_HUD_CAPTURE_END_H:
                        gfx_vr_hud_capture_end_H();
                        gevr_capture_rdp_state(2, false);
                        break;

                    case VR_WEAPON_PANEL_CAPTURE_BEGIN:
                        gevr_capture_rdp_state(3, true);
                        gfx_vr_hud_capture_begin_P();
                        s_gevrWeaponPanelCapture = true;
                        break;

                    case VR_WEAPON_PANEL_CAPTURE_END:
                        s_gevrWeaponPanelCapture = false;
                        gfx_vr_hud_capture_end_P();
                        gevr_capture_rdp_state(3, false);
                        break;

                    case VR_HUD_FULL_SIZE_BEGIN:   // issue #42: the countdown timer
                    case VR_HUD_FULL_SIZE_END: {
                        extern void gfx_opengl_vr_hud_full_size(bool full);
                        gfx_flush();
                        gfx_opengl_vr_hud_full_size(tag_w1 == VR_HUD_FULL_SIZE_BEGIN);
                        break;
                    }

                    case VR_CULL_MIRROR_BEGIN:
                        gevrCullMirror = true;
                        break;


                    case VR_CULL_MIRROR_END:
                        gevrCullMirror = false;
                        break;

                    case VR_SCREEN_BOX_BEGIN:
                        gfx_screen_box_begin();
                        break;

                    case VR_SCREEN_BOX_END:
                        s_screenBox = false;
                        break;

                    case VR_HOUSE_PORTAL_OFF:   // gevr_house_slice.c: a breach's hole and its slice
                    case VR_HOUSE_PORTAL_MARK:
                    case VR_HOUSE_PORTAL_TEST:
                    case VR_HOUSE_PORTAL_CLEAR:
                        gfx_flush();
                        /* a hole's quad keeps the state it changes; what follows it gets it back */
                        gevr_portal_keep(tag_w1 == VR_HOUSE_PORTAL_MARK || tag_w1 == VR_HOUSE_PORTAL_CLEAR);
                        gfx_opengl_set_portal((int)(tag_w1 - VR_HOUSE_PORTAL_OFF));
                        break;

                    case VR_CULL_OFF_BEGIN:
                    case VR_CULL_OFF_END: {
                        extern bool gevrGunDl;   // gfx_opengl.cpp: its decals' narrow band
                        extern bool gfx_opengl_batch_is_decal(void);
                        if (gfx_opengl_batch_is_decal()) GEVR_FLUSH_BECAUSE(GEVR_FLUSH_ROOM);
                        gevrCullOff = gevrGunDl = tag_w1 == VR_CULL_OFF_BEGIN;
                        break;
                    }

                    case VR_IMPACT_DL_BEGIN:   // explosion.c: the bullet impacts, the band's decals
                    case VR_IMPACT_DL_END: {
                        extern bool gevrImpactDl;   // gfx_opengl.cpp
                        extern bool gfx_opengl_batch_is_decal(void);
                        if (gfx_opengl_batch_is_decal()) GEVR_FLUSH_BECAUSE(GEVR_FLUSH_ROOM);
                        gevrImpactDl = tag_w1 == VR_IMPACT_DL_BEGIN;
                        break;
                    }

                    case VR_SCOPE_REC_BEGIN:   // issue #40, lv.c lvlRender
                        gfx_flush();
                        gfx_vr_scope_record(true, gfx_rapi->get_clip_parameters().invert_y);
                        break;

                    case VR_SCOPE_REC_END:
                        gfx_flush();
                        gfx_vr_scope_record(false, false);
                        break;

                    case 0x56670000: /* VR_MR_ROOM_PASS_BEGIN (not 0x5665: the dynamic lights' masks, test_dl_tags.py) */
                    case 0x56670001: /* VR_MR_ROOM_PASS_END */ {
                        /* declared at file scope */
                        gfx_flush();
                        gfx_opengl_set_mr_room_pass(tag_w1 == 0x56670000 ? 1 : 0);
                        break;
                    }

                    case VR_SCOPE_ONLY_BEGIN:   // gunfire.c gunDrawSight: the scope's sight
                    case VR_SCOPE_ONLY_BEGIN_L:
                    case VR_SCOPE_ONLY_END:
                        gfx_flush();
                        gfx_vr_scope_only(tag_w1 == VR_SCOPE_ONLY_BEGIN ? 0 : tag_w1 == VR_SCOPE_ONLY_BEGIN_L ? 1 : -1);
                        break;

                    case VR_SCOPE_SKIP_BEGIN:   // gevr_house_setup.c: a house round's see-through walls
                    case VR_SCOPE_SKIP_END:
                        gfx_flush();
                        gfx_vr_scope_skip(tag_w1 == VR_SCOPE_SKIP_BEGIN);
                        break;

                    case VR_ROOM_DL_BEGIN:   // bg.c: a room's own display list (issue #72)
                    case VR_ROOM_DL_END: {
                        extern bool gevrRoomDl;   // gfx_opengl.cpp
                        extern bool gfx_opengl_batch_is_decal(void);
                        extern bool gfx_opengl_rooms_apart(void);
                        /* Rooms are 8% of draw calls; only a decal batch draws
                         * differently inside a room's display list, and in a Diorama
                         * all of a room's: its roofs are cut. */
                        if (gfx_opengl_batch_is_decal() || gfx_opengl_rooms_apart()) GEVR_FLUSH_BECAUSE(GEVR_FLUSH_ROOM);
                        gevrRoomDl = tag_w1 == VR_ROOM_DL_BEGIN;
                        s_beanRoomFogLinear = false;
                        break;
                    }
                    default:
                        break;
                }
                break;
            }
            case G_MTX: {
                gfx_sp_matrix(C0(16, 8), (const int32_t*)seg_addr(cmd->words.w1));
                break;
            }
            case (uint8_t)G_POPMTX:
                gfx_sp_pop_matrix(1);
                break;
            case G_MOVEMEM:
                gfx_sp_movemem(C0(16, 8), 0, seg_addr(cmd->words.w1));
                break;
            case (uint8_t)G_MOVEWORD:
                gfx_sp_moveword(C0(0, 8), C0(8, 16), cmd->words.w1);
                break;
            case (uint8_t)G_TEXTURE:
                gfx_sp_texture(C1(16, 16), C1(0, 16), C0(11, 3), C0(8, 3), C0(0, 8));
                break;
            case G_GEVR_SKY_VTX:
                memset(s_gevrPresentedFresh, 0, sizeof(s_gevrPresentedFresh));   // pre-projected: none presented
                gfx_sp_sky_vertex(C0(0, 8), (const GevrSkyVertex*)seg_addr(cmd->words.w1));
                break;
            case G_GEVR_ROOM_STATE: {
                uint8_t rgb[3];
                const bool model = (cmd->words.w0 & 1) != 0;
                s_beanBackPush = false;
                if (model && s_beanModelCull) rsp.geometry_mode = (rsp.geometry_mode & ~G_CULL_BOTH) | G_CULL_BACK;
                if (model && s_beanNodeSaved) break;   // the node's fog and mode stand (G_GEVR_NODE_STATE)
                s_beanRoomFogLinear = !(cmd->words.w0 & (2 | GEVR_ROOM_NOFOG)) && (model ? !vr_dl_is_pause_or_menu : gevrRoomDl && (rsp.geometry_mode & G_FOG))
                    && beanViewRoomFog(s_beanRoomFogLine, rgb);
                s_beanRoomFogRadial = s_beanRoomFogLinear && !model && (cmd->words.w0 & GEVR_ROOM_RADIAL);
                if (model) {
                    if (s_beanRoomFogLinear) rsp.geometry_mode |= G_FOG;
                    else rsp.geometry_mode &= ~G_FOG;
                }
                if (s_beanRoomFogLinear) { rdp.fog_color.r = rgb[0]; rdp.fog_color.g = rgb[1]; rdp.fog_color.b = rgb[2]; }
                uint32_t mode = (uint32_t)cmd->words.w1;
                if ((cmd->words.w0 & 3) == 0) {
                    /* an HD room seen from outside the level (gevrBeanWorldCullsBackFaces):
                     * solid surfaces cull their backs; cut-outs and glass stay two-sided */
                    rsp.geometry_mode &= ~G_CULL_BOTH;
                    if (beanViewCullsBackFaces() && !(mode & (CVG_X_ALPHA | FORCE_BL))) rsp.geometry_mode |= G_CULL_BACK;
                }
                /* DAB writeLeaf(): a two-faced sheet's face or one back to back with
                 * another over part of it culls its back (FACES); the second draw of
                 * the latter is its back alone, pushed away (BACKS), and none for a
                 * camera outside the level, which culls every back */
                if (!model && (cmd->words.w0 & (GEVR_ROOM_FACES | GEVR_ROOM_BACKS))) {
                    const bool backs = (cmd->words.w0 & GEVR_ROOM_BACKS) != 0;
                    rsp.geometry_mode &= ~G_CULL_BOTH;
                    rsp.geometry_mode |= !backs ? G_CULL_BACK : beanViewCullsBackFaces() ? G_CULL_BOTH : G_CULL_FRONT;
                    s_beanBackPush = backs;
                }
                if (model && s_beanFadeAlpha < 255) {
                    // as the game's own fading lists (model.c): solid pixels write depth
                    mode = G_RM_PASS | ((mode & Z_CMP) ? G_RM_CUSTOM_AA_ZB_XLU_SURF2 : G_RM_XLU_SURF2);
                }
                gfx_sp_set_other_mode(3, 29, gevrBeanRoomMode(mode, !(cmd->words.w0 & GEVR_ROOM_NOFOG) &&
                                                                 (rsp.geometry_mode & G_FOG)));
                break;
            }
            case G_GEVR_NODE_STATE:
                gfx_bean_node_state(cmd->words.w0, (uint32_t)cmd->words.w1);
                break;
            case G_GEVR_BEAN_VIEW:
                s_beanView = (const struct gevrBeanViewState *)cmd->words.w1;
                if (s_beanViewCount < 4)
                    s_beanViewEnds[s_beanViewCount] = s_beanView->fog && s_beanView->line[0] > 0.0f
                        ? (255.0f - s_beanView->line[1]) / s_beanView->line[0] : -1.0f;
                s_beanViewCount++;
                break;
            case G_GEVR_BEAN_FADE:
                gfx_flush();
                s_beanFadeAlpha = (uint8_t)(cmd->words.w1 & 0xff);
                break;
            case G_GEVR_NORMAL_TEX1:
                gfx_flush();
                s_beanNormalTex1=cmd->words.w1!=0;
                s_beanReflectDiffuse=s_beanNormalTex1 && (cmd->words.w0&1);
                break;
            case G_GEVR_VERTEX_TINT:
                s_beanVertexTint = (const uint8_t *)cmd->words.w1;
                s_beanVertexTintStride = (cmd->words.w0 >> 8) & 0xffff;
                break;
            case G_GEVR_SKIN:
                skin = (GevrSkinDraw*)cmd->words.w1;
                mesh = skin->mesh;
                meshRun = 0;
                break;
            case G_GEVR_MESH:
                skin = nullptr;
                mesh = (GevrStaticMesh*)cmd->words.w1;
                meshRun = 0;
                break;
            case G_GEVR_WORLD_VTX:
            case G_VTX: {
                if (s_beanPassSkip) {   // a batch the other pass draws (GEVR_NODE_PASS)
                    if (mesh != nullptr && meshRun < mesh->numRuns && mesh->runs[meshRun].start == (const void*)cmd)
                        cmd = (Gfx*)mesh->runs[meshRun++].end - 1;
                    break;
                }
                const GevrStaticMeshRun* fallbackRun = nullptr;
                if (mesh != nullptr && meshRun < mesh->numRuns && mesh->runs[meshRun].start == (const void*)cmd) {
                    const GevrStaticMeshRun* run = &mesh->runs[meshRun++];
                    fallbackRun = run;
                    if (!s_gevrCapture && gevr_mesh_draw_run(mesh, run, skin)) {   // a capture takes the triangles
                        cmd = (Gfx*)run->end - 1;   // past the run (++cmd below)
                        break;
                    }
                }
                uintptr_t vtxp = (uintptr_t)seg_addr(cmd->words.w1);
                if (skin) {
                    const uintptr_t offset = vtxp - (uintptr_t)skin->bindVertices;
                    if (!skin->posedVertices) s_gevrSkinPoses++;
                    const void* posed = skin->pose(skin);
                    if (!posed || offset >= (uintptr_t)mesh->numVertices * sizeof(Vtx)) {
                        // Do not leave TRI1 reading slots from the previous draw
                        // when the fallback arena is full.
                        if (fallbackRun) cmd = (Gfx*)fallbackRun->end - 1;
                        break;
                    }
                    vtxp = (uintptr_t)posed + offset;
                }
                if (vtxp < 0x10000) {
                    /* PORT probe: a vertex load through an unresolved address; log the list and skip it */
                    static int sBadVtxLogged = 0;
                    if (sBadVtxLogged < 6) {
                        sBadVtxLogged++;
                        const Gfx* d = dListStart;
                        vr_log("badvtx: w0=%08x w1=%016llx dl=%p idx=%d seg1=%p seg5=%p seg6=%p", (unsigned)cmd->words.w0,
                               (unsigned long long)cmd->words.w1, (const void*)dListStart, (int)(cmd - dListStart),
                               (void*)segmentPointers[1], (void*)segmentPointers[5], (void*)segmentPointers[6]);
                        for (int k = 0; k < 6; k++) {
                            vr_log("badvtx:   dl[%d] = %016llx %016llx", k, (unsigned long long)d[k].words.w0, (unsigned long long)d[k].words.w1);
                        }
                    }
                    break;
                }
                if (s_gevrCrashTest && track.depth == 0) {   // gevrMaybeCrashTest
                    s_gevrCrashTest = 0;
                    if (void* page = gevrCrashNoAccessPage()) vtxp = (uintptr_t)page + 0x78c;
                }
                s_dlVtx = (const void*)vtxp;
                if ((cmd->words.w0 >> 24) == G_GEVR_WORLD_VTX)
                    gfx_sp_vertex(C0(0,16)/sizeof(GevrWorldVertex),C0(16,4),nullptr,(const GevrWorldVertex*)vtxp);
                else gfx_sp_vertex(C0(0, 16) / sizeof(Vtx), C0(16, 4), (const Vtx*)vtxp);
                break;
            }
            case G_DL:
                if (C0(16, 1) == 0) {
                    // Push return address
                    Gfx* subGFX = (Gfx*)seg_addr(cmd->words.w1);

                    if (subGFX != nullptr) {
                        gfx_run_dl(subGFX);
                    }
                } else {
                    cmd = (Gfx*)seg_addr(cmd->words.w1);
                    track.branch(cmd);
                    --cmd; // increase after break
                }
                break;
            case (uint8_t)G_ENDDL:
                if (mesh != nullptr) {
                    gfx_opengl_mesh_settle();   // its runs left their GL state bound
                }
                return;
            case (uint8_t)G_SETGEOMETRYMODE:
                gfx_sp_geometry_mode(0, cmd->words.w1);
                break;
            case (uint8_t)G_CLEARGEOMETRYMODE:
                gfx_sp_geometry_mode(cmd->words.w1, 0);
                break;
            case G_EXTRAGEOMETRYMODE_EXT:
                gfx_sp_extra_geometry_mode(~C0(0, 24), cmd->words.w1);
                break;
            case G_PAGE_BOX_EXT:
                gfx_sp_page_box(C0(12, 12), C0(0, 12), C1(16, 16), C1(0, 16));
                break;
            case (uint8_t)G_TRI1:
                if (s_beanPassSkip) break;
                gfx_sp_tri1(C1(16, 8) / 10, C1(8, 8) / 10, C1(0, 8) / 10, false);
                break;
            case (uint8_t)G_TRI4:
                gfx_sp_tri4(cmd);
                break;
            case (uint8_t)G_SETOTHERMODE_L:
                gfx_sp_set_other_mode(C0(8, 8), C0(0, 8), cmd->words.w1);
                break;
            case (uint8_t)G_SETOTHERMODE_H:
                gfx_sp_set_other_mode(C0(8, 8) + 32, C0(0, 8), (uint64_t)cmd->words.w1 << 32);
                break;
            case G_COL:
                gfx_sp_set_vertex_colors(C0(0, 16) / 4, (NormalColor *)seg_addr(cmd->words.w1));
                break;

                // RDP Commands:
            case G_SETTIMG: {
                gfx_dp_set_texture_image(C0(21, 3), C0(19, 2), C0(0, 10), 0, seg_addr(cmd->words.w1));
                break;
            }
            case G_SETTEXINFO_EXT: {
                gfx_dp_set_texture_info(C0(0, 8), C0(8, 8), C1(20, 12), C1(0, 20));
                break;
            }
            case G_SETTIMG_FB_EXT: {
				gfx_flush();
				gfx_rapi->select_texture_fb(cmd->words.w1);
				rdp.textures_changed[0] = false;
				rdp.textures_changed[1] = false;

				// clear the external tex key
				const uint32_t tile = gfx_lod_tile_offset(0);
				LoadedTexture &tex = rdp.loaded_texture[rdp.texture_tile[tile].tmem];
				tex.ext_key = 0;
				break;
			}
            case G_SETGRAYSCALE_EXT:
                rdp.grayscale = cmd->words.w1;
                break;
            case G_LOADBLOCK:
                gfx_dp_load_block(C1(24, 3), C0(12, 12), C0(0, 12), C1(12, 12), C1(0, 12));
                break;
            case G_LOADTILE:
                gfx_dp_load_tile(C1(24, 3), C0(12, 12), C0(0, 12), C1(12, 12), C1(0, 12));
                break;
            case G_SETTILE:
                gfx_dp_set_tile(C0(21, 3), C0(19, 2), C0(9, 9), C0(0, 9), C1(24, 3), C1(20, 4), C1(18, 2), C1(14, 4),
                                C1(10, 4), C1(8, 2), C1(4, 4), C1(0, 4));
                break;
            case G_SETTILESIZE:
                gfx_dp_set_tile_size(C1(24, 3), C0(12, 12), C0(0, 12), C1(12, 12), C1(0, 12));
                break;
            case G_LOADTLUT:
				gfx_dp_load_tlut(C1(24, 3), C0(14, 10), C0(2, 10), C1(14, 10), C1(2, 10));
                break;
            case G_LOADTLUT2:
				gfx_dp_load_tlut2(C1(16, 16), C1(0, 16));
                break;
            case G_SETENVCOLOR:
                gfx_dp_set_env_color(C1(24, 8), C1(16, 8), C1(8, 8), C1(0, 8));
                break;
            case G_SETPRIMCOLOR:
                gfx_dp_set_prim_color(C0(8, 8), C0(0, 8), C1(24, 8), C1(16, 8), C1(8, 8), C1(0, 8));
                break;
            case G_SETFOGCOLOR:
                gfx_dp_set_fog_color(C1(24, 8), C1(16, 8), C1(8, 8), C1(0, 8));
                break;
            case G_SETFILLCOLOR:
                gfx_dp_set_fill_color(cmd->words.w1);
                break;
            case G_SETINTENSITY_EXT:
                gfx_dp_set_grayscale_color(C1(24, 8), C1(16, 8), C1(8, 8), C1(0, 8));
                break;
            case G_SETCOMBINE:
                gfx_dp_set_combine_mode(color_comb(C0(20, 4), C1(28, 4), C0(15, 5), C1(15, 3)),
                                        alpha_comb(C0(12, 3), C1(12, 3), C0(9, 3), C1(9, 3)),
                                        color_comb(C0(5, 4), C1(24, 4), C0(0, 5), C1(6, 3)),
                                        alpha_comb(C1(21, 3), C1(3, 3), C1(18, 3), C1(0, 3)));
                break;
                // G_SETPRIMCOLOR, G_CCMUX_PRIMITIVE, G_ACMUX_PRIMITIVE, is used by Goddard
                // G_CCMUX_TEXEL1, LOD_FRACTION is used in Bowser room 1
            case G_SETSUBPIXELOFFSET_EXT: {
                gfx_dp_set_subpixel_offset(C0(0, 16), C1(0, 16));
                break;
            }
            case G_TEXRECT:
            case G_TEXRECTFLIP: {
                int32_t lrx, lry, tile, ulx, uly;
                uint32_t uls, ult, dsdx, dtdy;
                lrx = C0(12, 12);
                lry = C0(0, 12);
                tile = C1(24, 3);
                ulx = C1(12, 12);
                uly = C1(0, 12);
                ++cmd;
                uls = C1(16, 16);
                ult = C1(0, 16);
                ++cmd;
                dsdx = C1(16, 16);
                dtdy = C1(0, 16);
                gfx_dp_texture_rectangle(ulx, uly, lrx, lry, tile, uls, ult, dsdx, dtdy, opcode == G_TEXRECTFLIP);
                break;
            }
            case G_FILLRECT:
                gfx_dp_fill_rectangle(C1(12, 12), C1(0, 12), C0(12, 12), C0(0, 12));
                break;
            case G_FILLRECT_WIDE_EXT: {
                int32_t lrx, lry, ulx, uly;
                lrx = (int32_t)(C0(0, 24) << 8) >> 8;
                lry = (int32_t)(C1(0, 24) << 8) >> 8;
                ++cmd;
                ulx = (int32_t)(C0(0, 24) << 8) >> 8;
                uly = (int32_t)(C1(0, 24) << 8) >> 8;
                gfx_dp_fill_rectangle(ulx, uly, lrx, lry);
                break;
            }
            case G_TEXRECT_WIDE_EXT: {
                int32_t lrx, lry, tile, ulx, uly;
                uint32_t uls, ult, dsdx, dtdy;
                bool flip;
                lrx = (int32_t)((C0(0, 24) << 8)) >> 8;
                lry = (int32_t)((C1(0, 24) << 8)) >> 8;
                tile = C1(24, 3);
                flip = C1(27, 1);
                ++cmd;
                ulx = (int32_t)((C0(0, 24) << 8)) >> 8;
                uly = (int32_t)((C1(0, 24) << 8)) >> 8;
                ++cmd;
                uls = C0(16, 16);
                ult = C0(0, 16);
                dsdx = C1(16, 16);
                dtdy = C1(0, 16);
                gfx_dp_texture_rectangle(ulx, uly, lrx, lry, tile, uls, ult, dsdx, dtdy, flip);
                break;
            }
            case G_IMAGERECT_EXT: {
                int16_t tile, iw, ih;
                int16_t x0, y0, s0, t0;
                int16_t x1, y1, s1, t1;
                tile = C0(0, 3);
                iw = C1(16, 16);
                ih = C1(0, 16);
                ++cmd;
                x0 = C0(16, 16);
                y0 = C0(0, 16);
                s0 = C1(16, 16);
                t0 = C1(0, 16);
                ++cmd;
                x1 = C0(16, 16);
                y1 = C0(0, 16);
                s1 = C1(16, 16);
                t1 = C1(0, 16);
                gfx_dp_image_rectangle(tile, iw, ih, x0, y0, s0, t0, x1, y1, s1, t1);
                break;
            }
            case G_SETSCISSOR:
                gfx_dp_set_scissor(C1(24, 2), C0(12, 12), C0(0, 12), C1(12, 12), C1(0, 12));
                break;
            case G_SETZIMG:
                gfx_dp_set_z_image(seg_addr(cmd->words.w1));
                break;
            case G_SETCIMG:
                gfx_dp_set_color_image(C0(21, 3), C0(19, 2), C0(0, 11), seg_addr(cmd->words.w1));
                break;
            case G_SETFB_EXT:
                gfx_flush();
                if (cmd->words.w1) {
                    // don't care about noise here
                    gfx_set_framebuffer(cmd->words.w1, 1.f);
                    fbActive = true;
                } else {
                    gfx_reset_framebuffer();
                    fbActive = false;
                }
                break;
            case G_COPYFB_EXT:
                gfx_copy_framebuffer(C0(11, 11), C0(0, 11), (int16_t)C1(16, 16), (int16_t)C1(0, 16), C0(22, 1));
                break;
            case G_RDPSETOTHERMODE:
                gfx_dp_set_other_mode(C0(0, 24), cmd->words.w1);
                break;
            case G_INVALTEXCACHE_EXT:
                if (cmd->words.w1) {
                    gfx_texture_cache_delete((const uint8_t *)seg_addr(cmd->words.w1));
                } else {
                    gfx_texture_cache_clear();
                }
                break;
            case (uint8_t)G_RDPHALF_1:
            case (uint8_t)G_RDPHALF_2:
            case (uint8_t)G_RDPHALF_CONT:
                // on N64 skyRender uses these to render some types of skies and skybox water
                // by issuing low-level ucode commands G_TRI_FILL and G_TRI_SHADE_TXTR
                // the port renders the sky in a different manner
                break;
            case G_RDPFLUSH_EXT:
                gfx_flush();
                break;
            case G_CLEAR_DEPTH_EXT:
                gfx_flush();
                gfx_rapi->clear_framebuffer(false, true);
                break;
            case G_SETBLENDCOLOR:
            case G_SETPRIMDEPTH:
                /* RDP blend colour / primitive depth are not modelled; the only
                   emitter is the N64 coverage (Line mode) pass, now drawn in GL. */
                break;
            case G_RDPPIPESYNC:
            case G_RDPFULLSYNC:
            case G_RDPLOADSYNC:
            case G_RDPTILESYNC:
                break;
            default: {
                /* DAB e4a2de95 (gfx_pc.cpp gfx_unknown_opcode): a list that runs into
                 * something that is not GBI is ended there instead of the game stopped
                 * (a ROM hack's or a pack's bad list); the rest of the frame draws. The
                 * first few of a session are logged: after that it is the same list. */
                static int s_unknownOpcodes;
                if (++s_unknownOpcodes <= 4)
                    sysLogPrintf(LOG_ERROR, "Unknown GBI opcode 0x%02x at %p (w0 %08x w1 %08x): the list was ended there",
                                 opcode, (void*)cmd, cmd->words.w0, cmd->words.w1);
                return;
            }
        }
        ++cmd;
    }
}

static void gfx_sp_reset() {
    s_beanFadeAlpha = 255;
    s_painterAllowed = false;
    s_painterReachUnits = 0;
    gevrFadeDepthAlpha = 255;
    gevrDlSetId = -1;   // #386: no lights until a view stages its set
    gevrDlMask = 0;
    s_beanNodeOn = s_beanNodeSaved = s_beanNodePrimTouched = s_beanModelCull = false;
    s_beanPass = 0;
    s_beanBatchXlu = s_beanPassSkip = false;
    rsp.modelview_matrix_stack_size = 1;
    rsp.modelview_hidden_stack[0] = false; //VR
    s_interpSlot = 0;
    memset(s_interpSlotStack, 0, sizeof(s_interpSlotStack));
    rsp.current_num_lights = 2;
    rsp.lights_changed = true;
}

extern "C" void gfx_get_dimensions(uint32_t* width, uint32_t* height, int32_t* posX, int32_t* posY) {
    gfx_wapi->get_dimensions(width, height, posX, posY);
}



extern "C" void gfx_init(const GfxInitSettings *settings) {
    gfx_wapi = settings->wapi;
    gfx_rapi = settings->rapi;
    gfx_wapi->init(&settings->window_settings);
    gfx_rapi->init();
    gfx_rapi->update_framebuffer_parameters(0, settings->window_settings.width, settings->window_settings.height, 1, false, true, true, true);
    gfx_current_dimensions.internal_mul = 1;
    gfx_current_game_window_viewport.width = gfx_current_dimensions.width = settings->window_settings.width;
    gfx_current_game_window_viewport.height = gfx_current_dimensions.height = settings->window_settings.height;
    game_framebuffer = gfx_rapi->create_framebuffer();
    game_framebuffer_msaa_resolved = gfx_rapi->create_framebuffer();

    if (gfx_msaa_level > 1 && !gfx_framebuffers_enabled) {
        sysLogPrintf(LOG_WARNING, "F3D: MSAA set to %d, but framebuffers are not available; disabling", gfx_msaa_level);
        gfx_msaa_level = 1;
    }

    for (int i = 0; i < 16; i++) {
        segmentPointers[i] = 0;
    }

    if (tex_upload_buffer == nullptr) {
        // We cap texture max to 8k, because why would you need more?
        int max_tex_size = std::min(8192, gfx_rapi->get_max_texture_size());
        tex_upload_buffer = (uint8_t*)malloc(max_tex_size * max_tex_size * 4);
    }

    s_beanNormalTex1=s_beanReflectDiffuse=false;
    rsp.lookat[0].dir[0] = rsp.lookat[1].dir[1] = 0x7F;
    rsp.current_lookat_coeffs[0][0] = rsp.current_lookat_coeffs[1][1] = 1.f;
    rsp.lookat_enabled = true;

}

extern "C" void gfx_destroy(void) {
    // TODO: should also destroy rapi and wapi, and any other resources acquired in fast3d
    extTexAsyncShutdown();
    // Texture cache and loaded textures store references to Resources which need to be unreferenced.
    gfx_texture_cache_clear();
}

extern "C" struct GfxRenderingAPI* gfx_get_current_rendering_api(void) {
    return gfx_rapi;
}

extern "C" void gfx_start_frame(void) {

    gfx_wapi->handle_events();
    gfx_wapi->get_dimensions(&gfx_current_window_dimensions.width, &gfx_current_window_dimensions.height,
                             &gfx_current_window_position_x, &gfx_current_window_position_y);

    if (gfx_current_window_dimensions.height == 0) {
        // Avoid division by zero
        gfx_current_window_dimensions.height = 1;
    }

    gfx_current_window_dimensions.aspect_ratio = (float)gfx_current_window_dimensions.width / gfx_current_window_dimensions.height;

    gfx_current_dimensions = gfx_current_window_dimensions;

    gfx_current_game_window_viewport.width = gfx_current_dimensions.width;
    gfx_current_game_window_viewport.height = gfx_current_dimensions.height;


    if (gfx_current_dimensions.height != gfx_prev_dimensions.height) {
        for (auto& fb : framebuffers) {
            uint32_t width, height, msaa;
            if (fb.second.autoresize) {
                if (fb.second.upscale) {
                    width = fb.second.orig_width;
                    height = fb.second.orig_height;

                    gfx_adjust_width_height_for_scale(width, height);
                } else {
                    // assume this is a fullscreen fb
                    width = gfx_current_dimensions.width;
                    height = gfx_current_dimensions.height;
                }
                if (width != fb.second.applied_width || height != fb.second.applied_height) {
                    gfx_rapi->update_framebuffer_parameters(fb.first, width, height, 1, true, true, true, true);
                    fb.second.applied_width = width;
                    fb.second.applied_height = height;
                }
            }
        }
    }
    gfx_prev_dimensions = gfx_current_dimensions;

    bool different_size = gfx_current_dimensions.width != gfx_current_game_window_viewport.width ||
                          gfx_current_dimensions.height != gfx_current_game_window_viewport.height;
    if (gfx_framebuffers_enabled && (different_size || gfx_msaa_level > 1)) {
        game_renders_to_framebuffer = true;
        if (different_size) {
            gfx_rapi->update_framebuffer_parameters(game_framebuffer, gfx_current_dimensions.width,
                                                    gfx_current_dimensions.height, gfx_msaa_level, true, true, true,
                                                    true);
        } else {
            // MSAA framebuffer needs to be resolved to an equally sized target when complete, which must therefore
            // match the window size
            gfx_rapi->update_framebuffer_parameters(game_framebuffer, gfx_current_window_dimensions.width,
                                                    gfx_current_window_dimensions.height, gfx_msaa_level, false, true,
                                                    true, true);
        }
        if (gfx_msaa_level > 1 && different_size) {
            gfx_rapi->update_framebuffer_parameters(game_framebuffer_msaa_resolved, gfx_current_dimensions.width,
                                                    gfx_current_dimensions.height, 1, false, false, false, false);
        }
    } else {
        game_renders_to_framebuffer = false;
    }

    fbActive = 0;

}

uint32_t num_dls = 0;


extern "C" void gfx_sdl_get_mirror_dimensions(int* w, int* h);
#ifdef GEVR_PCVR
extern "C" void gfx_sdl_mirror_present(void);   // gfx_sdl2.cpp: the mirror window's events, toolbar and swap

// The in-VR launcher's frames (vr_menus.cpp): the mirror window, as the game's frames update it
extern "C" void gfx_pc_mirror_frame(void)
{
    int mw = 0, mh = 0;
    gfx_sdl_get_mirror_dimensions(&mw, &mh);
    if (gfx_rapi && mw > 0 && mh > 0) {
        gfx_rapi->mirror_to_desktop((uint32_t)vr_get_internal_render_width(), (uint32_t)vr_get_internal_render_height(),
                                    (uint32_t)mw, (uint32_t)mh);
    }
    gfx_sdl_mirror_present();
}
#endif


/* PORT probe: dump the frame's display list to logcat once, when the marker file exists */
#ifdef ANDROID
#include <android/log.h>
#include <unistd.h>
static void gevrDumpDl(const Gfx* cmd, int depth, int* budget) {
    while (*budget > 0 && cmd != nullptr) {
        const uint8_t op = (uint8_t)(cmd->words.w0 >> 24);
        __android_log_print(ANDROID_LOG_INFO, "GoldenEye", "dl%d %p %02x %08x %016llx", depth, (const void*)cmd, op,
                            (unsigned)cmd->words.w0, (unsigned long long)cmd->words.w1);
        (*budget)--;
        if (op == (uint8_t)G_ENDDL) return;
        if (op == (uint8_t)G_DL) {
            const Gfx* sub = (const Gfx*)seg_addr(cmd->words.w1);
            if (C0(16, 1) == 0) {
                if (depth < 3) gevrDumpDl(sub, depth + 1, budget);
            } else {
                cmd = sub;
                continue;
            }
        }
        cmd++;
    }
}
static void gevrMaybeDumpDl(const Gfx* commands) {
    static uint32_t sTick;
    if ((++sTick % 30) != 0) return;
    const char* marker = "/sdcard/Android/data/com.gevr.port/files/gevr_dumpdl.txt";
    if (!gevrControlThere(marker)) return;
    if (unlink(marker) != 0) return;   /* gone since: this dump was made */
    int budget = 900;
    __android_log_print(ANDROID_LOG_INFO, "GoldenEye", "dl-dump: begin, native %ux%u dims %ux%u", (unsigned)gfx_current_native_viewport.width,
                        (unsigned)gfx_current_native_viewport.height, (unsigned)gfx_current_dimensions.width, (unsigned)gfx_current_dimensions.height);
    gevrDumpDl(commands, 0, &budget);
    __android_log_print(ANDROID_LOG_INFO, "GoldenEye", "dl-dump: end (%d lines left)", budget);
}
#else
static void gevrMaybeDumpDl(const Gfx*) {}
#endif

#ifdef GEVR
/*
 * Issue #95: warm the pack images of a model the stage can put in Bond's
 * hand (bondview_r.c gevrPreloadStageGuns), so a weapon switch finds them
 * decoded instead of showing the N64 textures while the worker catches up.
 * The model's display lists go through the same texture state handlers and
 * checksum (gevr_texpack_lookup) a real draw uses, at each triangle whose
 * textures changed, and nothing is drawn or uploaded. Runs on the game
 * thread during a stage load, which is also the render thread, so the RDP
 * state it borrows is saved and put back around it.
 */
static int gevr_warm_dl(const Gfx* cmd, std::unordered_set<int>& ids, int depth) {
    int found = 0;
    for (int n = 0; n < 4096 && depth < 8; ++n, ++cmd) {
        switch (cmd->words.w0 >> 24) {
            case G_DL: {
                const Gfx* sub = (const Gfx*)seg_addr(cmd->words.w1);
                if (sub == nullptr) break;
                if (C0(16, 1) == 0) {
                    found += gevr_warm_dl(sub, ids, depth + 1);
                } else {
                    cmd = sub - 1;
                }
                break;
            }
            case (uint8_t)G_ENDDL:
                return found;
            case (uint8_t)G_TEXTURE:
                if (rdp.first_tile_index != C0(8, 3)) {
                    rdp.textures_changed[0] = rdp.textures_changed[1] = true;
                    rdp.first_tile_index = C0(8, 3);
                }
                break;
            case (uint8_t)G_SETOTHERMODE_L:
                gfx_sp_set_other_mode(C0(8, 8), C0(0, 8), cmd->words.w1);
                break;
            case (uint8_t)G_SETOTHERMODE_H:
                gfx_sp_set_other_mode(C0(8, 8) + 32, C0(0, 8), (uint64_t)cmd->words.w1 << 32);
                break;
            case G_SETTIMG:
                gfx_dp_set_texture_image(C0(21, 3), C0(19, 2), C0(0, 10), 0, seg_addr(cmd->words.w1));
                break;
            case G_SETTILE:
                gfx_dp_set_tile(C0(21, 3), C0(19, 2), C0(9, 9), C0(0, 9), C1(24, 3), C1(20, 4), C1(18, 2), C1(14, 4),
                                C1(10, 4), C1(8, 2), C1(4, 4), C1(0, 4));
                break;
            case G_SETTILESIZE:
                gfx_dp_set_tile_size(C1(24, 3), C0(12, 12), C0(0, 12), C1(12, 12), C1(0, 12));
                break;
            case G_LOADBLOCK:
                gfx_dp_load_block(C1(24, 3), C0(12, 12), C0(0, 12), C1(12, 12), C1(0, 12));
                break;
            case G_LOADTILE:
                gfx_dp_load_tile(C1(24, 3), C0(12, 12), C0(0, 12), C1(12, 12), C1(0, 12));
                break;
            case G_LOADTLUT:
                gfx_dp_load_tlut(C1(24, 3), C0(14, 10), C0(2, 10), C1(14, 10), C1(2, 10));
                break;
            case (uint8_t)G_TRI1:
            case (uint8_t)G_TRI4:
                for (int i = 0; i < 2; ++i) {
                    if (!rdp.textures_changed[i]) continue;
                    rdp.textures_changed[i] = false;
                    const int tile = rdp.first_tile_index + gfx_lod_tile_offset(i);
                    const LoadedTexture& lt = rdp.loaded_texture[rdp.texture_tile[tile].tmem];
                    uint32_t hw, hh;
                    const int id = gevr_texpack_lookup(tile, lt, &hw, &hh);
                    if (id >= 0 && ids.insert(id).second) {
                        gevrtp::preloadStage(id);
                        ++found;
                    }
                }
                break;
            default:
                break;
        }
    }
    return found;
}

/*
 * seg5: the model file the lists' segment-5 references are offsets into.
 * buf, len: the buffer the gun was loaded into, its model and its texture
 * pool (bondview_r.c gevrPreloadStageGuns, gevr_heldgun.c): every texture
 * the gun's lists load is in it, so the checksum reads nothing outside it.
 *
 * Reports #52 (PC 0.5.33, Bean: Dam, the title, then Facility's gun preload)
 * was an access violation in tp_rice here. A real draw reads only the tiles
 * its combiner uses, sized by what its load filled; this walk reads both
 * tiles at every triangle, and it borrows the last frames' RDP state, whose
 * loads point into the stage before's memory. So the borrowed loads are
 * dropped (only what the list loads is looked up), and each read is held to
 * the gun's buffer (a tile load sized past its image, masks past the pool).
 */
extern "C" int gevrTexpackWarmDl(const void* dl, const void* seg5, const void* buf, int len) {
    static std::unordered_set<int> s_ids;
    if (dl == nullptr) {   /* a new stage */
        s_ids.clear();
        s_tpWarmOutside = 0;
        gevrtp::stageBegin();
        return 0;
    }
    if (!s_tpActive || buf == nullptr || len <= 0) return 0;
    static RDP saved;
    saved = rdp;
    for (LoadedTexture& lt : rdp.loaded_texture) {
        lt.load_type = 0;
        lt.img_addr = nullptr;
    }
    s_tpReadLo = (const uint8_t*)buf;
    s_tpReadHi = (const uint8_t*)buf + len;
    uint8_t palette[sizeof(s_filterPalette)];
    memcpy(palette, s_filterPalette, sizeof(palette));
    const uint32_t tlutEnd = s_gevrTlutEnd;
    const uintptr_t seg = segmentPointers[5];
    const bool dump = s_tdOn;
    s_tdOn = false;   /* the lookup notes dump names for the next upload, which is not this */
    segmentPointers[5] = (uintptr_t)seg5;
    rdp.textures_changed[0] = rdp.textures_changed[1] = true;
    const int found = gevr_warm_dl((const Gfx*)dl, s_ids, 0);
    s_tpReadLo = s_tpReadHi = nullptr;
    segmentPointers[5] = seg;
    s_tdOn = dump;
    s_gevrTlutEnd = tlutEnd;
    memcpy(s_filterPalette, palette, sizeof(palette));
    rdp = saved;
    return found;
}

/* the stage's warm-ups so far: textures left unread for reaching outside their gun's buffer (the gunpreload log) */
extern "C" int gevrTexpackWarmOutside(void) {
    return s_tpWarmOutside;
}
#endif

/* The flat game's mesh counters each second or so, as the headset's
 * run_display_list logs them (Show stats, or a benchmark run with --perf-log;
 * Apple TV, 2026-11-20): how much of Bean the GPU draws and what the CPU still
 * transforms. The headset path resets them itself. */
static void gevr_flat_mesh_report(void) {
    static uint32_t frames;
    static const bool perfArg = sysArgCheck("--perf-log") != 0;
    if (++frames < 60) return;
    if (VrShowStats || perfArg) {
        sysLogPrintf(LOG_NOTE, "mesh: %u frames: %u draws, %u tris, %u runs on the CPU, %u meshes in buffers; "
                     "skin %u draws, %u tris, %u CPU poses; culled %u chunks, %u tris", frames, s_gevrMeshDraws,
                     s_gevrMeshTris, s_gevrMeshFallbacks, (unsigned)s_gevrMeshLive.size(), s_gevrSkinDraws,
                     s_gevrSkinTris, s_gevrSkinPoses, s_gevrMeshCulled, s_gevrMeshCulledTris);
    }
    frames = 0;
    s_gevrSkinDraws = s_gevrSkinTris = s_gevrSkinPoses = 0;
    s_gevrMeshCulled = s_gevrMeshCulledTris = 0;
    s_gevrMeshDraws = s_gevrMeshTris = s_gevrMeshFallbacks = 0;
}

extern "C" void gfx_run(Gfx* commands) {
    ++num_dls;
    s_beanView = nullptr;   // G_GEVR_BEAN_VIEW: each frame's views mark their own
    if (s_beanViewCount >= 2) {
        const uint64_t now = sysGetMicroseconds();
        if (now - s_beanViewLogUs >= 2000000) {
            s_beanViewLogUs = now;
            sysLogPrintf(LOG_NOTE, "bean views: %d this frame, fog ends %.0f %.0f %.0f %.0f", s_beanViewCount,
                         s_beanViewEnds[0], s_beanViewEnds[1], s_beanViewCount > 2 ? s_beanViewEnds[2] : -1.0f,
                         s_beanViewCount > 3 ? s_beanViewEnds[3] : -1.0f);
        }
    }
    s_beanViewCount = 0;
    s_gevrCapture = s_gevrCapRecord = false;   // a watch capture never runs past its frame
    s_surfaceSampleFrame = false;
    if (gevrSurfaceProbeEnabled()) {
        static uint64_t nextLog;
        uint64_t now = sysGetMicroseconds();
        if (now >= nextLog) {
            nextLog = now + 200000;
            s_surfaceSampleFrame = true;
            s_surfaceSampleUs = now;
            s_surfaceVertexBatches = s_surfaceDraws = 0;
            sysLogPrintf(LOG_NOTE, "surface30: frame us=%llu dl=%u screen=%d pack=%d",
                (unsigned long long)now, num_dls, gevrVrScreenMode, s_tpActive);
        }
    }
    gfx_sp_reset();
    s_screenBox = false;   // #399: a box never outlives the frame that opened it
    s_pageBox.w = 0.0f;

#ifdef GEVR
    gevr_texpack_frame();
    gevr_mesh_frame();
#endif
    {
        u8 rType[8]; u16 rId[8]; s32 rTexnum[8];
        s32 n = extTexPollReady(rType, rId, rTexnum, 8);
        for (s32 i = 0; i < n; ++i)
            gfx_texture_cache_invalidate_ext(rType[i], rId[i], rTexnum[i]);
    }

    if (!gfx_wapi->start_frame()) {
        dropped_frame = true;
        return;
    }
    dropped_frame = false;

    // Dimensionner FBO 0:
    if (vr_is_initialized() && gfx_rapi->is_multiview() && !gevr_pc_flat()) {
        gfx_rapi->update_framebuffer_parameters(
                0,
                (uint32_t)vr_get_internal_render_width(),
                (uint32_t)vr_get_internal_render_height(),
                1,
                false, true, true, true);
    } else {
        gfx_rapi->update_framebuffer_parameters(
                0,
                gfx_current_window_dimensions.width,
                gfx_current_window_dimensions.height,
                1,
                false, true, true, !game_renders_to_framebuffer);

    }

    gfx_rapi->start_frame();
    rdp.viewport_or_scissor_changed = true;
    rendering_state.viewport = {};
    rendering_state.scissor = {};
#ifdef GEVR_FLAT
    // a GL without a mapped ring (the web, iPhone, Apple TV) keeps the staged one only
    // while a flat frame wants frames between ticks; a stereo frame never takes it
    gfx_opengl_staged_ring_want(!(vr_is_initialized() && gfx_rapi->is_multiview() && !gevr_pc_flat())
                                && flatHighRefreshWanted() != 0);
#endif
    {
        // frames between ticks: the most slots a game frame kept, and props refused for
        // want of them (GEVR_INTERP_PROP_RESERVE), each time either grows past a mark
        static unsigned s_peakLogged, s_overflowLogged;
        const unsigned peak = gevrInterpPeakSlots(), overflows = gevrInterpOverflows();
        if (peak >= s_peakLogged + 512) {
            s_peakLogged = peak / 512 * 512;
            sysLogPrintf(LOG_NOTE, "interp: up to %u slots a frame (of %u)", peak, (unsigned)GEVR_INTERP_SLOTS);
        }
        if (overflows > s_overflowLogged && !(overflows & (overflows - 1))) {
            sysLogPrintf(LOG_WARNING, "interp: %u props past the %u slots drawn as the game placed them",
                         overflows, (unsigned)GEVR_INTERP_SLOTS);
        }
        s_overflowLogged = overflows;
    }

    if (vr_is_initialized() && gfx_rapi->is_multiview() && !gevr_pc_flat()) {
        // --- PATH VR + MULTIVIEW ---

        const uint32_t eyeW = (uint32_t)vr_get_internal_render_width();
        const uint32_t eyeH = (uint32_t)vr_get_internal_render_height();
        const bool screenMode = gevrVrScreenMode != 0;
        // Stereo gameplay frames go to the eye buffers; the screen quad must not cover them.
#if (defined(ANDROID) && !defined(GEVR_MOBILE)) || defined(GEVR_PCVR)   /* the headset build: the Quest, PC VR */
        const bool pauseOverlay=gevrNativePauseOpen()!=0;
        vr_screen_set_overlay(pauseOverlay);
        vr_screen_set_visible(screenMode || pauseOverlay);
#else
        vr_screen_set_visible(screenMode ? 1 : 0);
#endif
        gfx_vr_hud_H_new_frame();

        // The screen target keeps the game's own aspect so its 2D and 3D agree,
        // at about the eye buffer's height so text stays sharp on the quad.
        uint32_t targetW = eyeW, targetH = eyeH;
        if (screenMode) {
            targetH = std::min<uint32_t>(eyeH, 1440u);
            targetW = gevr_screen_shape_width(targetH);
        }

        auto set_target = [&](uint32_t w, uint32_t h) {
            gevr_target_w = w;
            gevr_target_h = h;
            gfx_current_dimensions.width  = w;
            gfx_current_dimensions.height = h;
            gfx_current_dimensions.aspect_ratio = (float)w / (float)h;
            gfx_current_game_window_viewport = { 0, 0, w, h };
        };
        set_target(targetW, targetH);

        // VR Aspect
        gfx_update_aspect_mode();

        // offsets + matrix
        float tx0, ty0, tz0, tx_HUD0, tx1, ty1, tz1, tx_HUD1;
        vr_get_eye_view_offset(0, &tx0, &ty0, &tz0, &tx_HUD0);
        vr_get_eye_view_offset(1, &tx1, &ty1, &tz1, &tx_HUD1);

        memcpy(s_vr_proj_col_major,
               vr_get_eye_proj_mtx(0),
               16 * sizeof(float));


        float offsets[8] = {
                tx0 * vr_get_eye_proj_mtx(0)[0], vr_get_eye_proj_mtx(0)[8],
                tx_HUD0 * vr_get_eye_proj_mtx(0)[0], vr_get_eye_proj_mtx(0)[9],
                tx1 * vr_get_eye_proj_mtx(1)[0], vr_get_eye_proj_mtx(1)[8],
                tx_HUD1 * vr_get_eye_proj_mtx(1)[0], vr_get_eye_proj_mtx(1)[9]
        };
        static const float noOffsets[8] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };

        auto apply_offsets = [&](const float* o) {
            gfx_rapi->set_eye_offsets(o[0], o[1], o[2], o[3], o[4], o[5], o[6], o[7]);
            // Feed the same numbers to the CPU-side clip and backface tests, so they
            // cull against the frusta the shader actually renders rather than the
            // centred average frustum the game's projection matrix describes.
            vr_set_cull_offsets(o);
        };
        // The screen pass is a flat image: no per-eye shear, exact clipping.
        apply_offsets(screenMode ? noOffsets : offsets);

        auto run_display_list = [&]() {
            ++s_beanTransformPass;   // gevr_bean_transform: a new tick's motion
            gfx_sp_reset();
            buf_vbo_len = buf_vbo_num_tris = 0;
            fbActive = 0;
            rdp.textures_changed[0] = rdp.textures_changed[1] = true;
            rdp.viewport_or_scissor_changed = true;

            gevrMaybeDumpDl(commands);
            g_gevrTrisThisFrame = 0; g_gevrFlushesThisFrame = 0;
            gfx_run_dl(commands);
            {
                static uint32_t sFrames; static uint32_t sTris; static uint32_t sFlushes;
                sFrames++; sTris += g_gevrTrisThisFrame; sFlushes += g_gevrFlushesThisFrame;
                if (sFrames >= 72) {
                    /* Diagnostics only (Show stats, a profile trace, or a benchmark run
                     * with --perf-log): five lines a second and a log-file write on
                     * the render thread otherwise. */
                    static const bool perfArg = sysArgCheck("--perf-log") != 0;
                    const bool report = VrShowStats || gevrFrameTimingTracing() || perfArg;
                    if (report) {
                    vr_log("gfx: %u frames, %u tris, %u flushes, cimg %p", sFrames, sTris, sFlushes, rdp.color_image_address);
                    vr_log("mesh: %u draws, %u tris, %u runs on the CPU, %u meshes in buffers%s", s_gevrMeshDraws,
                           s_gevrMeshTris, s_gevrMeshFallbacks, (unsigned)s_gevrMeshLive.size(), s_gevrMeshOn ? "" : " (off)");
                    unsigned repaint[3]; gevrBeanRepaintStats(repaint);
                    vr_log("bean-paint: folder %u font %u images %u bound, %u renderer hits %u uploads", repaint[0], repaint[1], repaint[2], s_beanPaintHits, s_beanPaintUploads);
                    vr_log("skin: %u draws, %u tris on GPU, %u CPU poses%s", s_gevrSkinDraws,
                           s_gevrSkinTris, s_gevrSkinPoses, s_gevrSkinOn ? "" : " (gevr_noskin.txt)");
                    vr_log("mesh-cull: %u chunks, %u tris rejected", s_gevrMeshCulled, s_gevrMeshCulledTris);
                    }
                    s_beanPaintHits = s_beanPaintUploads = 0;
                    s_gevrSkinDraws = s_gevrSkinTris = s_gevrSkinPoses = 0;
                    s_gevrMeshCulled = s_gevrMeshCulledTris = 0;
                    s_gevrMeshDraws = s_gevrMeshTris = s_gevrMeshFallbacks = 0;
                    if (gevrFrameTimingTracing()) {
                        static const char *names[GEVR_FLUSH_CAUSES] = {"other", "texture", "texture_new", "combiner",
                            "depth", "viewport", "scissor", "sampler", "shader", "alpha", "full", "room"};
                        char text[512];
                        int used = 0;
                        for (int c = 0; c < GEVR_FLUSH_CAUSES && used < (int)sizeof(text); c++)
                            used += snprintf(text + used, sizeof(text) - used, " %s=%u/%u", names[c],
                                             s_gevrFlushDraws[c], s_gevrFlushTris[c]);
                        vr_log("flush-causes: frames=%u draws/tris%s", sFrames, text);
                        memset(s_gevrFlushDraws, 0, sizeof(s_gevrFlushDraws));
                        memset(s_gevrFlushTris, 0, sizeof(s_gevrFlushTris));
                    }
                    sFrames = sTris = sFlushes = 0;
                }
            }
        };

        // Screen pass: the game's frame into the off-screen target.
        bool screenRendered = false;
        if (screenMode) {
            if (vr_screen_target_begin((int)targetW, (int)targetH)) {
                gevr_screen_pass = true;
                gVrFlatPass = true;
                gfx_rapi->start_draw_to_framebuffer(0, 1.0f);
                // a flat image, never redrawn between ticks: the interpolator off, so
                // nothing left on by the last stereo frame keeps or moves its matrices
                gevrInterpFrameBegin(0, 0, 0);
                run_display_list();
                gfx_flush();
                vr_screen_target_end();
                gVrFlatPass = false;
                gevr_screen_pass = false;
                screenRendered = true;
            }
            // Whatever goes into the eye buffers from here uses the real per-eye numbers.
            set_target(eyeW, eyeH);
            apply_offsets(offsets);
        }

        // The early tick (gevr_engine_shim.c): the game ticked before its XR
        // frame's wait. Its eye pass is kept, not drawn, while the frame has not
        // begun; inside the frame the redraw replay draws it, as it draws every
        // frame between game frames - the same draws, with the head, hands and
        // body corrected to the frame's own poses. The XR frame then holds only
        // the replay (about a redraw's 3 ms) instead of the whole display list.
        //
        // A multisampled eye image takes this way too when its frame was not
        // deferred. Drawn straight in (the display list switching targets for
        // its HUD captures meanwhile), the multisampled-render-to-texture image
        // reached the compositor holding only its first fill, the fog colour:
        // Facility's green frames (2026-10-17, Quest 3: every directly drawn
        // frame at gevr_pipeline.txt 1; the intro's stereo part and frames that
        // missed the early tick at the default). Single-sampled, or replayed
        // in one pass as here, every frame was whole.
        //
        // The native pause menu is on the virtual screen's quad, not in the eye
        // image, so a multisampled eye image behind it is replayed too: drawn
        // straight in, the dimmed world behind the menu flickered and flashed
        // (user, Horde, 2026-10-18).
        const float* eyeProj = &g_viProjectionMatrixF[0][0];
        const bool eyeInvertY = gfx_rapi->get_clip_parameters().invert_y;
        const bool eyeDeferred = gevrVrFrameDeferred() != 0;
        const bool eyeMultisampled = vr_eye_multisampled() != 0;
        // Emulated multiview (Vision Pro): kept and replayed one eye at a time
        // (gevr_vr_replay_frame), not drawn straight in with each draw going
        // to both eyes in turn (a Metal render pass per draw and eye).
        const bool eyeEmulated = gevrMvEmuActive != 0;
        if (!screenRendered && (eyeDeferred || eyeMultisampled || eyeEmulated) && !(VrPauseHub && VrIsPaused) &&
#if (defined(ANDROID) && !defined(GEVR_MOBILE)) || defined(GEVR_PCVR)   /* the headset build: the Quest, PC VR */
            (!gevrNativePauseOpen() || eyeMultisampled || eyeEmulated) &&
#endif
            gfx_vr_eye_record_possible(eyeProj, eyeInvertY)) {
            gfx_vr_eye_record_only(true);
            gfx_rapi->start_draw_to_framebuffer(0, 1.0f);
            s_gevrPresentationHand = -1;
            s_gevrPresentationOn = gevrVrPresentationDelta(s_gevrPresentationDelta) != 0;
            gevr_presentation_prepare(s_gevrPresentationOn);
            ++gevr_perf_passes;
            gevr_perf_present_passes += s_gevrPresentationOn ? 1 : 0;
            gevr_vr_interp_begin();
            gfx_vr_eye_record(true, eyeProj, eyeInvertY, s_gevrPresentationOn ? s_gevrPresentationDelta : nullptr);
            run_display_list();
            gfx_flush();
            gfx_vr_eye_record(false, nullptr, false, nullptr);
            gfx_vr_eye_record_only(false);
            s_gevrPresentationOn = false;
            gevr_presentation_prepare(false);
            gevrVrMarkEyesRendered(1);
            s_gevrLastVignette = gevrStereoVignette();

            if (eyeDeferred) vr_relocate_on_begin();   // a frame already begun keeps its poses
            const int began = gevrVrBeginDeferredFrame();
            const uint64_t freshSpan = began ? gevrFrameTimingEnter(GEVR_TIME_FRESH) : 0;
            if (!gevr_vr_replay_frame(true) && vr_begin_eye_render()) {
                // Nothing kept: the eye image is cleared rather than left with
                // whatever the runtime handed back.
                gfx_vr_gpu_begin(0);
                gfx_vr_gpu_end();
                vr_end_eye_render();
            }
            // The scopes' images (their own targets, submitted with this frame):
            // here rather than in the early tick, which must end before this
            // frame's slot begins while the frame itself has time to spare.
            gfx_vr_scope_render();
            gevrFrameTimingLeave(freshSpan);
            gfx_rapi->end_frame();
            gfx_wapi->swap_buffers_begin();
            return;
        }
        // An early tick that cannot defer its eye pass begins its frame now.
        const uint64_t lateFreshSpan = gevrVrBeginDeferredFrame() ? gevrFrameTimingEnter(GEVR_TIME_FRESH) : 0;

        // 1) Acquire + attach swapchain to g_multiviewFBO
        // Bails out when the runtime has no swapchain to give us (a dead or restarting
        // session): rendering the display list anyway would just dump a full scene into
        // whatever framebuffer happened to be bound.
        if (vr_begin_eye_render()) {         // bind g_multiviewFBO, attache color+depth, clear
            gfx_vr_gpu_begin(0);

            // 2) Tell the backend that "current FBO = index 0"
            gfx_rapi->start_draw_to_framebuffer(0, 1.0f);

            if (screenRendered) {
                gevrVrMarkEyesRendered(0);
                vr_pointer_draw();
                // The eye buffers stay black behind the screen (cleared by
                // vr_begin_eye_render). A surround, if one is ever wanted, is
                // drawn here; the pause-hub grid was tried and rejected.
            } else {
                // 3) Render the game directly into the headset texture
                // (its draws kept for the XR frames before the next game frame: issue #53)
                s_gevrPresentationHand = -1;
                s_gevrPresentationOn = gevrVrPresentationDelta(s_gevrPresentationDelta) != 0;
                gevr_presentation_prepare(s_gevrPresentationOn);
                ++gevr_perf_passes;
                gevr_perf_present_passes += s_gevrPresentationOn ? 1 : 0;
                gevr_vr_interp_begin();
                gfx_vr_eye_record(true, &g_viProjectionMatrixF[0][0], gfx_rapi->get_clip_parameters().invert_y,
                                  s_gevrPresentationOn ? s_gevrPresentationDelta : nullptr);
                run_display_list();
                gfx_flush();
                gfx_vr_eye_record(false, nullptr, false, nullptr);
                s_gevrPresentationOn = false;
                gevr_presentation_prepare(false);
                gevrVrMarkEyesRendered(1);
                gfx_vr_scope_render();   // issue #40: the world again, through the sniper scope
                s_gevrLastVignette = gevrStereoVignette();
                gfx_opengl_draw_vignette(s_gevrLastVignette, gevrTeleportBlink());

                if (VrPauseHub && VrIsPaused) {
                    float vp[2][16];
                    vr_get_eye_view_proj_gl(0, vp[0]);
                    vr_get_eye_view_proj_gl(1, vp[1]);

                    GLint fboBeforeHub = 0;
                    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &fboBeforeHub);

                    vr_hub_render(vp);
                }

                gfx_flush();
            }


            // ─────────────────────────────────────────────────────
            // 4) MIRROR: Blit the left eye to the desktop back buffer
            //
            // Must happen BEFORE vr_end_eye_render(). That call releases the image back to
            // the runtime, which then owns it -- under a streaming runtime it is being
            // copied and fed to the video encoder at that moment, from another process.
            // Sampling it from our mirror context after the release is a read-write hazard.
            // ─────────────────────────────────────────────────────
#ifndef ANDROID // if PC
            int mw = 0, mh = 0;
            gfx_sdl_get_mirror_dimensions(&mw, &mh);

            if (mw > 0 && mh > 0) {
                gfx_rapi->mirror_to_desktop(
                        (uint32_t)vr_get_internal_render_width(),   // src_w : résolution VR fixe
                        (uint32_t)vr_get_internal_render_height(),  // src_h : résolution VR fixe
                        (uint32_t)mw,                               // dst_w : taille miroir dynamique
                        (uint32_t)mh                                // dst_h : taille miroir dynamique
                );
            }
#endif

            // 5) Release + submit
            gfx_vr_gpu_end();
            vr_end_eye_render();

            // 6) The finished game frame goes to the compositor as a quad layer.
            if (screenRendered
#if (defined(ANDROID) && !defined(GEVR_MOBILE)) || defined(GEVR_PCVR)   /* the headset build: the Quest, PC VR */
                && !gevrNativePauseOpen()
#endif
            ) {
                vr_screen_present(vr_screen_target_tex(), (int)targetW, (int)targetH);
            }
        }

        gevrFrameTimingLeave(lateFreshSpan);
        gfx_rapi->end_frame();
        gfx_wapi->swap_buffers_begin();
        return;
    }

#ifdef GEVR_FLAT
    // The flat PC game (docs/pc-platforms.md): no eyes. The frame goes through
    // the screen pass above, into the Quest's virtual-screen target at the
    // game's own aspect, and PC's vr_screen_present (port/pc/pc_vr_render.cpp)
    // puts layer 0 in the window. Without GL_OVR_multiview it is drawn into
    // the window directly (fast3d's old desktop path, not yet working).
    {
        // the screen target, two-view or (no GL_OVR_multiview) its layer 0 alone
        const bool viaScreen = true;
        // The window's height, 240 to 1440 lines (the headset's screen target's
        // cap; a phone held upright is 2400 tall, which made a 3200-wide
        // target), at the Screen shape (vr_screen_present fits it to the window).
        const uint32_t h = viaScreen ? std::min<uint32_t>(std::max<uint32_t>(gfx_current_window_dimensions.height, 240u), 1440u)
                                     : gfx_current_window_dimensions.height;
        const uint32_t w = viaScreen ? gevr_screen_shape_width(h)
                                     : gfx_current_window_dimensions.width;
        const bool screenTarget = viaScreen && vr_screen_target_begin((int)w, (int)h);
        gevr_target_w = w;
        gevr_target_h = h;
        gfx_current_dimensions.width = w;
        gfx_current_dimensions.height = h;
        gfx_current_dimensions.aspect_ratio = (float)w / (float)h;
        gfx_current_game_window_viewport = { 0, 0, w, h };
        gfx_update_aspect_mode();

        static const float noOffsets[8] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
        gfx_rapi->set_eye_offsets(0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
        vr_set_cull_offsets(noOffsets);
        // kept for a faster screen's refreshes before the next game frame (#274, gfx_flat_redraw_frame)
        const bool keep = screenTarget && flatHighRefreshWanted() != 0;
        if (keep) {
            // those frames turn the camera by up to 7 degrees (flat_headset.c), so they show
            // triangles that lie wholly past this frame's edges: not rejected here, as the
            // game does not cull them (bg.c). 0.3 of the half view: 7 degrees of a 60 degree
            // view is 0.21 of it, and a turn while looking up or down slants the edge.
            vr_clip_margin_x_w = vr_clip_margin_y_w = 0.3f;
        }

        gevr_screen_pass = true;
        gVrFlatPass = true;
        gfx_rapi->start_draw_to_framebuffer(0, 1.0f);
        if (!screenTarget) gfx_rapi->clear_framebuffer(true, true);   // the target clears itself

        ++s_beanTransformPass;   // gevr_bean_transform: a new tick's motion
        gfx_sp_reset();
        buf_vbo_len = buf_vbo_num_tris = 0;
        fbActive = 0;
        rdp.textures_changed[0] = rdp.textures_changed[1] = true;
        rdp.viewport_or_scissor_changed = true;
        float flatPresent[16];
        const bool havePresent = keep && flatPresentationDelta(flatPresent) != 0;
        flatInterpFrameBegin(keep ? 1 : 0);   // what moves on its own, on the delayed timeline (gevr_interp.h)
        {
            // no one mouse-turned view (split screen, a spectator, third person, a cutscene):
            // each view's camera as the delayed timeline has it (flat_headset.c)
            static float viewMoves[8 * 16];
            const int viewMask = keep && !havePresent ? flatInterpViewMoves(0, viewMoves) : -1;
            gfx_flat_view_moves(viewMask >= 0 ? viewMoves : nullptr, viewMask >= 0 ? (unsigned)viewMask : 0u);
        }
        gfx_flat_record(true, keep ? &g_viProjectionMatrixF[0][0] : nullptr, gfx_rapi->get_clip_parameters().invert_y, havePresent ? flatPresent : nullptr);
        gfx_run_dl(commands);
        gfx_flush();
        gfx_flat_record(false, nullptr, false, nullptr);
        s_flatRedrawW = keep ? w : 0;
        s_flatRedrawH = h;
        gevr_flat_mesh_report();
        static const char* const fake = getenv("GEVR_FLAT_REDRAW_FAKE");   // a test: "yaw pitch", every frame shown redrawn
        float fakeDelta[16];
        float fakeYaw = 0.0f, fakePitch = 0.0f;
        const bool faked = keep && fake && sscanf(fake, "%f %f", &fakeYaw, &fakePitch) >= 1 && gfx_vr_eye_replay_ready();
        if (screenTarget) {
            vr_screen_target_end();
            if (faked) {
                flatLookDelta(fakeYaw, fakePitch, fakeDelta);
                gVrFlatPass = false;
                gevr_screen_pass = false;
                gfx_flat_redraw_draw(fakeDelta);
                gevr_screen_pass = true;
                gVrFlatPass = true;
            } else
            vr_screen_present(vr_screen_target_tex(), (int)w, (int)h);
        }

        gVrFlatPass = false;
        gevr_screen_pass = false;
        gfx_rapi->end_frame();
        gfx_wapi->swap_buffers_begin();
    }
#endif
}



/*
 * Issue #53: an XR frame the game doesn't draw (the pump, gevr_engine_shim.c:
 * a 72/90 Hz display over a 60 Hz game) gets the last stereo game frame drawn
 * again from its own head pose, instead of the old image for the compositor
 * to turn. Nothing when that frame wasn't stereo gameplay (the virtual screen
 * is world-locked already, and its eye buffers hold only the pointer).
 */
extern "C" int gfx_vr_redraw_frame(void) {
#ifdef GEVR_FLAT
    return flatRedrawFrame();   // flat_headset.c: the camera's turn since, then gfx_flat_redraw_frame
#else
    return gevr_vr_replay_frame(false);
#endif
}

#ifdef GEVR_FLAT
/* The last flat game frame's draws again, into the screen target and the window, the
 * world moved by delta (the camera's turn since the frame, flat_headset.c flatLookDelta);
 * the gun and what is drawn on the screen stay as they were (gfx_opengl.cpp). */
static bool gfx_flat_redraw_draw(const float* delta) {
    if (!s_flatRedrawW || !gfx_vr_eye_replay_ready()) return false;
    if (!vr_screen_target_begin((int)s_flatRedrawW, (int)s_flatRedrawH)) return false;
    gevr_screen_pass = true;
    gVrFlatPass = true;
    gfx_rapi->start_draw_to_framebuffer(0, 1.0f);
    gfx_vr_eye_replay(delta, nullptr, nullptr, nullptr);
    vr_screen_target_end();
    g_gevrFlatPresentRedraw = 1;   // a test's burst (flat_render.cpp) tells the frames apart
    vr_screen_present(vr_screen_target_tex(), (int)s_flatRedrawW, (int)s_flatRedrawH);
    g_gevrFlatPresentRedraw = 0;
    gVrFlatPass = false;
    gevr_screen_pass = false;
    return true;
}

/* flat_headset.c: a views frame's refresh, each view's camera moved (gfx_flat_view_moves) */
extern "C" int gfx_flat_redraw_views(const float* moves, unsigned mask) {
    static const float kId[16] = { 1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1 };
    if (!gfx_flat_view_mode()) return 0;
    gfx_flat_view_moves(moves, mask);
    if (!gfx_flat_redraw_draw(kId)) return 0;
    gfx_rapi->end_frame();
    gfx_wapi->swap_buffers_begin();
    return 1;
}

extern "C" int gfx_flat_views_kept(void) {
    return gfx_flat_view_mode() && gfx_vr_eye_replay_ready() ? 1 : 0;
}

extern "C" int gfx_flat_redraw_frame(const float* delta) {
    static const char* const fake = getenv("GEVR_FLAT_REDRAW_FAKE");   // the test's turn in place of the look's
    float fakeDelta[16], fakeYaw = 0.0f, fakePitch = 0.0f;
    if (fake && sscanf(fake, "%f %f", &fakeYaw, &fakePitch) >= 1) {
        flatLookDelta(fakeYaw, fakePitch, fakeDelta);
        delta = fakeDelta;
    }
    if (!gfx_flat_redraw_draw(delta)) return 0;
    gfx_rapi->end_frame();
    gfx_wapi->swap_buffers_begin();
    return 1;
}
#endif

/* fresh: the early tick's own game frame (gfx_run), drawn in its XR frame from
 * the draws its eye pass kept. Without recorded views (no stereo camera this
 * frame) its draws go in as kept, which is how the eye pass would have drawn
 * them: presentation needs those views too. */
static int gevr_vr_replay_frame(bool fresh) {
    float delta[16];

    if (!vr_is_initialized() || !gfx_rapi->is_multiview() || gevrVrScreenMode || !gfx_vr_eye_replay_ready()) {
        return 0;
    }
    const bool recorded = gevrVrRedrawDelta(delta) != 0;
    if (!fresh) {
        // what moves on its own, where the delayed timeline has it at this XR frame
        int64_t now = 0, period = 0, pose = 0;
        if (gevrVrInterpClock(&now, &period, &pose)) gevrInterpRedrawPrepare(now);
    }
    if (!recorded) {
        if (!fresh) return 0;
        static const float identity[16] = { 1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1 };
        memcpy(delta, identity, sizeof(delta));
    }
    if (!vr_begin_eye_render()) {
        return 0;
    }
    gfx_vr_gpu_begin(fresh ? 0 : 1);
    gfx_rapi->start_draw_to_framebuffer(0, 1.0f);
    float hand[2][16], body[16];
    const bool have0 = recorded && gevrVrRedrawHandDelta(0, hand[0]) != 0;
    const bool have1 = recorded && gevrVrRedrawHandDelta(1, hand[1]) != 0;
    const bool haveBody = recorded && gevrVrRedrawBodyDelta(body) != 0;
    // Emulated multiview: each eye whole, left then right, in one render pass
    // each (see gevr_mv_emu_view_pass); otherwise both views at once.
    const int views = gevrMvEmuActive && gevr_mv_emu_view_pass(0) ? 2 : 1;
    for (int view = 0; view < views; view++) {
        if (view == 1) gevr_mv_emu_view_pass(1);
        gfx_vr_eye_replay(delta, have0 ? hand[0] : nullptr, have1 ? hand[1] : nullptr, haveBody ? body : nullptr);
        gfx_opengl_draw_vignette(s_gevrLastVignette, gevrTeleportBlink());
    }
    if (views == 2) gevr_mv_emu_view_pass(-1);
    gfx_vr_gpu_end();
    vr_end_eye_render();
    // SpaceWarp: this game frame's motion vectors and depth, from the same moves
    // and the previous frame's (the body's taken as still: it goes with the head).
    bool motion = false;
    if (fresh && recorded && vr_spacewarp_begin()) {
        float prevWorld[16], prevHand[2][16];
        const bool pw = gevrVrMotionPrevDelta(prevWorld) != 0;
        const bool ph0 = have0 && gevrVrMotionPrevHandDelta(0, prevHand[0]) != 0;
        const bool ph1 = have1 && gevrVrMotionPrevHandDelta(1, prevHand[1]) != 0;
        const float* const cur[4] = { delta, have0 ? hand[0] : delta, have1 ? hand[1] : delta, haveBody ? body : delta };
        const float* const prev[4] = { pw ? prevWorld : delta, ph0 ? prevHand[0] : cur[1], ph1 ? prevHand[1] : cur[2], cur[3] };
        gfx_vr_motion_pass(cur, prev, pw, vr_world_scale);
        vr_spacewarp_end();
        motion = true;
    }
    if (!motion) gfx_vr_motion_forget();
    if (recorded) gevrVrMarkRedrawn();
    gevrVrMotionRemember();
    return 1;
}

extern "C" void gfx_end_frame(void) {
    if (!dropped_frame) {
        gfx_rapi->finish_render();
        gfx_wapi->swap_buffers_end();
    }
}

extern "C" void gfx_set_target_fps(int fps) {
    gfx_wapi->set_target_fps(fps);
}

extern "C" void gfx_set_texture_filter(enum FilteringMode mode) {
    gfx_texture_cache_clear();
    if (rendering_state.shader_program) {
        gfx_rapi->unload_shader(rendering_state.shader_program);
        rendering_state.shader_program = nullptr;
    }
    gfx_rapi->clear_shaders();
    color_combiner_pool.clear();
    prev_combiner = color_combiner_pool.end();
    gfx_rapi->set_texture_filter(mode);
}

extern "C" int gfx_create_framebuffer(uint32_t width, uint32_t height, int upscale, int autoresize) {
    int fb = gfx_rapi->create_framebuffer();
    gfx_resize_framebuffer(fb, width, height, upscale, autoresize);
    return fb;
}

extern "C" void gfx_resize_framebuffer(int fb, uint32_t width, uint32_t height, int upscale, int autoresize) {
    uint32_t orig_width, orig_height;

    if (width && height) {
        // user-specified size
        orig_width = width;
        orig_height = height;
        if (upscale) {
            gfx_adjust_width_height_for_scale(width, height);
        }
        gfx_rapi->update_framebuffer_parameters(fb, width, height, 1, true, true, true, true);
    } else {
        // same size as main fb
        orig_width = width = gfx_current_dimensions.width;
        orig_height = height = gfx_current_dimensions.height;
        upscale = false;
        autoresize = true;
        gfx_rapi->update_framebuffer_parameters(fb, width, height, 1, true, true, true, true);
    }

    framebuffers[fb] = { orig_width, orig_height, width, height, (bool)upscale, (bool)autoresize };
}

extern "C" void gfx_set_framebuffer(int fb, float noise_scale) {
    gfx_rapi->start_draw_to_framebuffer(fb, noise_scale);
    gfx_rapi->clear_framebuffer(true, true);
    active_fb = framebuffers.find(fb);
}

extern "C" void gfx_copy_framebuffer(int fb_dst, int fb_src, int left, int top, int use_back) {
    const bool is_main_fb = (fb_src == 0);

    if (is_main_fb) {
        if (left > 0 && top > 0) {
            // upscale the position
            left = left * gfx_current_dimensions.width / gfx_current_native_viewport.width;
            top = top * gfx_current_dimensions.height / gfx_current_native_viewport.height;
            // flip Y
            top = gfx_current_dimensions.height - top - 1;
        }
        if (use_back && gfx_msaa_level > 1) {
            // read from the framebuffer we've been rendering to
            fb_src = game_framebuffer;
        }
    }

    gfx_rapi->copy_framebuffer(fb_dst, fb_src, left, top, is_main_fb, (bool)use_back);
}

extern "C" void gfx_reset_framebuffer(void) {
    gfx_rapi->start_draw_to_framebuffer(0, (float)gfx_current_dimensions.height / SCREEN_HEIGHT);
    active_fb = framebuffers.end();
}
