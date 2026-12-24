#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

#include <algorithm>
#include <map>
#include <unordered_map>
#include <vector>
#include <string>

#include <SDL.h>

#ifndef _LANGUAGE_C
#define _LANGUAGE_C
#endif
#include <PR/gbi.h>
#include "glad/glad.h"
#include "gevr_mv_emu.h"
#include "gfx_cc.h"
#include "gfx_rendering_api.h"
#include "gfx_pc.h"
#include "../vr/vr_log.h"
#include "../src/net/net_game.h"
#include "gevr_line_geometry.h"
#include "gevr_mesh_visibility.h"
#include "gevr_frame_timing.h"
#include "gevr_hud_bounds.h"
#include "gevr_vertex_ownership.h"
#include "gevr_volumetric.h"
#include "gevr_dlight.h"
#include "gevr_interp.h"
#include "gevr_envdepth.h"   // the house: the room's depth hiding the game (gevr_env_apply)
#define GEVR_ENV_TEX_UNIT 7     // ... its texture's unit, one no game draw uses
struct ShaderProgram;
static void gevr_env_apply(struct ShaderProgram* prg, int env, float margin = GEVR_ENVDEPTH_MARGIN);   // below: the room depth's uniforms
/* Inclusive CPU timings, only with Show stats. RAII balances early returns;
 * draw_issue is nested in draw_batch, shader_bind may nest in shader_compile. */
class GevrCpuSection {
    GevrProfileSection span;
public:
    explicit GevrCpuSection(GevrFrameTimingSection value) : span(value) {}
};
/* Line mode, online (host fun flag) or offline (cheat/debug toggle): the
   N64 coverage visualization has no GL equivalent, so world edges are drawn here. */
extern "C" int get_debug_VisCVG_flag(void);
#ifdef ANDROID
#include <android/log.h>
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO,  "GoldenEye-VR", __VA_ARGS__)
#else
#define LOGI(...) vr_log(__VA_ARGS__)
#endif



// ============================================================================
// GLOBAL STATE - OVR_multiview / Render Targets / others
// ============================================================================
bool use_multiview = false;
// Per eye: IPD translation, horizontal frustum centre, HUD
// vertical frustum centre.
float s_eye_offsets[8] = { 0.0f, 0.0f, 0.0f, 0.0f,
                           0.0f, 0.0f, 0.0f, 0.0f };
extern float g_eyeTanHalfFov[2];
extern "C" bool vr_dl_is_pause_or_menu;
extern float vr_world_scale;
extern bool is_meta_runtime;
bool copy_fbo_menu = false;
bool VrIsTitleLegal = true;
static bool hud_L_was_drawn = false;
static bool hud_R_was_drawn = false;
static bool hud_H_was_drawn = false;
static bool hud_P_was_drawn = false;   /* the weapon panel (issue #10) */
// ============================================================================
// GLOBAL STATE - MSAA
// ============================================================================
typedef void (*PFNGLFRAMEBUFFERTEXTUREMULTIVIEWOVRPROC)(
        GLenum, GLenum, GLuint, GLint, GLint, GLsizei);
PFNGLFRAMEBUFFERTEXTUREMULTIVIEWOVRPROC
        glFramebufferTextureMultiviewOVR = nullptr;

typedef void (APIENTRY* PFNGLFRAMEBUFFERTEXTUREMULTISAMPLEMULTIVIEWOVRPROC)(GLenum target, GLenum attachment, GLuint texture, GLint level, GLsizei samples, GLint baseViewIndex, GLsizei numViews);
PFNGLFRAMEBUFFERTEXTUREMULTISAMPLEMULTIVIEWOVRPROC pfnFramebufferTextureMultisampleMultiviewOVR = nullptr;

// ============================================================================
// GLOBAL STATE - GLuint
// ============================================================================
extern GLuint g_currentMultiviewSwapchainTex;
extern "C" GLuint vr_get_current_multiview_swapchain_tex();

static GLuint s_mirror_prog  = 0;
static GLuint s_mirror_vao   = 0;
static GLint  s_mirror_uloc_tex   = -1;
static GLint  s_mirror_uloc_layer = -1;
static GLint  s_mirror_uloc_rect  = -1;

static GLuint mv_blit_prog = 0;
static GLint mv_blit_uTexLoc = -1;
static GLint mv_blit_uFlipYLoc = -1;
static GLint mv_blit_uRectLoc = -1;

// ============================================================================
// GLOBAL STATE - gVrMenuH Head XR layer
// ============================================================================
static bool gVrMenuLWasClearedThisFrame = false;
static int gVrMenuLCaptureDepth = 0;

static bool gVrMenuHWasClearedThisFrame = false;
static int gVrMenuHCaptureDepth = 0;

static bool gVrMenuPWasClearedThisFrame = false;
static int gVrMenuPCaptureDepth = 0;

static GLint gCurEyeOffsetLeftLoc  = -1;
static GLint gCurEyeOffsetRightLoc = -1;

static int gMenuCaptureRefCount = 0;
bool gForceFlatShaderForMenu = false;

// Set while the display list renders the virtual screen: the vertex shader
// passes clip positions through untouched, so the frame is the game's own
// flat image (see port/vr/vr_screen.h).
bool gVrFlatPass = false;
static GLint gCurVrFlatLoc = -1;
static GLint gCurIsMenuLoc = -1;
static GLint gCurDecalBiasLoc = -1;
// The projection's depth term (rsp.P_matrix[3][2]), set by gfx_pc.cpp for the
// decal band: a point moved D view units along its ray changes clip z by
// P32 * D / w, so a band of constant real thickness is uDecalBias = P32 * D.
float gfx_decal_proj_z = 0.0f;
/*
 * The shader divides the band's offset by clip w. A large ground decal can
 * have a corner behind the camera (w < 0): clamped at 0.0001 that corner got
 * a pull of ~1e5 and dragged the whole triangle toward the eye - Runway's
 * scorch marks drew over the tank from inside it. Clamp at the near plane
 * instead (B ~ -2 * near), which no visible point is closer than.
 */
static void gevr_set_decal_bias(float bias)
{
    if (gCurDecalBiasLoc >= 0) {
        float nearW = -gfx_decal_proj_z * 0.5f;
        if (nearW < 0.01f) nearW = 0.01f;
        glUniform2f(gCurDecalBiasLoc, bias, nearW);
    }
}

static inline void gfx_opengl_menu_capture_push(void) {
    gMenuCaptureRefCount++;
    gForceFlatShaderForMenu = true;
}

static inline void gfx_opengl_menu_capture_pop(void) {
    if (gMenuCaptureRefCount > 0) gMenuCaptureRefCount--;
    gForceFlatShaderForMenu = (gMenuCaptureRefCount > 0);
}
// ============================================================================
// GLOBAL STATE - Mirror Layers
// ============================================================================
enum VrMirrorMenuSource {
    VR_MIRROR_MENU_L = 0,
    VR_MIRROR_MENU_R = 1,
    VR_MIRROR_MENU_H = 2,
};

struct VrMirrorMenuEntry {
    VrMirrorMenuSource source;
    float mvp[16];
};

extern "C" int vrGetMenuMirrorMVPList(int eyeIndex, VrMirrorMenuEntry* outEntries);
extern GLuint gfx_opengl_get_vr_menu_texture(void);
extern GLuint gfx_opengl_get_vr_menu_texture_R(void);
extern GLuint gfx_opengl_get_vr_menu_texture_H(void);
//---

// Fullscreen tri, VS without attributes (uses gl_VertexID)
//#version 300 es if gles, otherwise 330 core
static const char* mv_blit_vs_src =
        "#version 300 es\n"
        "precision highp float;\n"
        "out vec2 vUV;\n"
        "const vec2 pos[3] = vec2[3](\n"
        "    vec2(-1.0,-1.0),\n"
        "    vec2( 3.0,-1.0),\n"
        "    vec2(-1.0, 3.0)\n"
        ");\n"
        "void main() {\n"
        "    vec2 p = pos[gl_VertexID];\n"
        "    gl_Position = vec4(p, 0.0, 1.0);\n"
        "    vUV = p * 0.5 + 0.5;\n"
        "}\n";


#ifdef ANDROID
static const char* mv_blit_fs_src =
        "#version 300 es\n"
        "precision highp float;\n"
        "in vec2 vUV;\n"
        "out vec4 outColor;\n"
        "uniform sampler2DArray uTex;\n"
        "uniform int uLayer;\n"
        "uniform int uFlipY;\n"
        "uniform vec4 uRect; // u0, v0, u1, v1\n"
        "void main() {\n"
        "    vec2 uv = vUV;\n"
        "    if (uFlipY != 0) uv.y = 1.0 - uv.y;\n"
        "    // Remap 0..1 to the source sub-rectangle\n"
        "    vec2 srcUV;\n"
        "    srcUV.x = mix(uRect.x, uRect.z, uv.x);\n"
        "    srcUV.y = mix(uRect.y, uRect.w, uv.y);\n"
        "    vec4 col = texture(uTex, vec3(srcUV, float(uLayer)));\n"
        "    // Force l'Alpha à 1.0 pour corriger les layers OpenXR !\n"
        "    outColor = vec4(col.rgb, 1.0);\n"
        "}\n";

#else
extern "C" int gfx_sdl_get_mirror_eye();
extern "C" bool gfx_sdl_is_mirror_enabled();
#ifdef GEVR_PCVR
extern "C" GLuint vr_mirror_screen_tex(int *w, int *h);   // vr_openxr.cpp: the screen's picture while it is up
#endif
static GLint s_mirror_uloc_sbs = -1;
extern "C" bool gfx_sdl_is_mirror_sbs();

static GLuint s_logo_tex = 0;
int    logo_w   = 0;
int    logo_h   = 0;

extern "C" GLuint gfx_opengl_get_logo_tex()  { return s_logo_tex; }
extern "C" bool mirror_enabled;
extern "C" void mirror_apply_size(bool enabled);

static GLuint load_bmp_texture(const char* path) {
    FILE* f = fopen(path, "rb");
    if (!f) {
//        vr_log("load_bmp_texture: cannot open %s", path);
        return 0;
    }

    uint8_t header[54];
    if (fread(header, 1, 54, f) != 54 || header[0] != 'B' || header[1] != 'M') {
//        vr_log("load_bmp_texture: not a valid BMP file");
        fclose(f);
        return 0;
    }

    int w      = *(int*)&header[18];
    int h      = *(int*)&header[22];
    int offset = *(int*)&header[10];
    int bpp    = *(uint16_t*)&header[28]; // bits per pixel

    fseek(f, offset, SEEK_SET);

    int bytes_per_pixel = bpp / 8; // 3 or 4
    int row_size = (w * bytes_per_pixel + 3) & ~3;

    std::vector<uint8_t> raw(row_size * abs(h));
    fread(raw.data(), 1, raw.size(), f);
    fclose(f);

    // Convert BGR(A) to RGB and flip vertically
    std::vector<uint8_t> pixels(w * abs(h) * 3);
    for (int y = 0; y < abs(h); y++) {
        int src_y = (h > 0) ? (abs(h) - 1 - y) : y;
        for (int x = 0; x < w; x++) {
            uint8_t* src = &raw[src_y * row_size + x * bytes_per_pixel];
            uint8_t* dst = &pixels[(y * w + x) * 3];
            dst[0] = src[2]; // R ← B
            dst[1] = src[1]; // G
            dst[2] = src[0]; // B ← R
        }
    }

    GLuint tex;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, w, abs(h), 0,
                 GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glBindTexture(GL_TEXTURE_2D, 0);

//    vr_log("load_bmp_texture: loaded %s (%dx%d, %dbpp)", path, w, abs(h), bpp);
    return tex;
}

static void gevr_mesh_settle(void);

extern "C" void gfx_opengl_load_mirror_logo(const char* path) {
    gevr_mesh_settle();
    // Re-open to read dimensions from the BMP header
    FILE* f = fopen(path, "rb");
    if (!f) return;
    uint8_t header[54];
    if (fread(header, 1, 54, f) == 54 && header[0] == 'B' && header[1] == 'M') {
        logo_w = *(int*)&header[18];
        logo_h = abs(*(int*)&header[22]);
    }
    fclose(f);
    s_logo_tex = load_bmp_texture(path);
}


static const char* mv_blit_fs_src =
        "#version 300 es\n"
        "precision highp float;\n"
        "in vec2 vUV;\n"
        "out vec4 outColor;\n"
        "uniform sampler2DArray uTex;\n"
        "uniform int uLayer;\n"
        "uniform int uFlipY;\n"
        "uniform vec4 uRect;\n"
        "uniform int uSbs;\n"
        // sRGB encoding function
        "vec3 linear_to_srgb(vec3 c) {\n"
        "    return mix(c * 12.92,\n"
        "               1.055 * pow(clamp(c, 0.0, 1.0), vec3(1.0/2.2)) - 0.055,\n"
        "               step(0.0031308, c));\n"
        "}\n"
        "void main() {\n"
        "    vec2 uv = vUV;\n"
        "    if (uFlipY != 0) uv.y = 1.0 - uv.y;\n"
        "    vec4 col;\n"
        "    if (uSbs != 0) {\n"
        //      Left side (uv.x < 0.5) = eye 0, right side = eye 1
        "        int eye = (uv.x < 0.5) ? 0 : 1;\n"
        "        vec2 half_uv = vec2(\n"
        "            (eye == 0) ? uv.x * 2.0 : (uv.x - 0.5) * 2.0,\n"
        "            uv.y\n"
        "        );\n"
        //      Apply uRect in each half
        "        vec2 srcUV;\n"
        "        srcUV.x = mix(uRect.x, uRect.z, half_uv.x);\n"
        "        srcUV.y = mix(uRect.y, uRect.w, half_uv.y);\n"
        "        col = texture(uTex, vec3(srcUV, float(eye)));\n"
        "    } else {\n"
        //      Normal mode — single eye
        "        vec2 srcUV;\n"
        "        srcUV.x = mix(uRect.x, uRect.z, uv.x);\n"
        "        srcUV.y = mix(uRect.y, uRect.w, uv.y);\n"
        "        col = texture(uTex, vec3(srcUV, float(uLayer)));\n"
        "    }\n"
        "    outColor = vec4(linear_to_srgb(col.rgb), 1.0);\n"
        "}\n";

#endif

//---------------------------------------------------------

using namespace std;

struct ShaderProgram {
    GLuint opengl_program_id;
    uint8_t num_inputs;
    bool used_textures[SHADER_MAX_TEXTURES];
    uint8_t num_floats;
    GLint attrib_locations[16];
    uint8_t attrib_sizes[16];
    uint8_t num_attribs;
    GLint frame_count_location;
    GLint noise_scale_location;
    GLint three_point_filter_locations[2];
    GLint opaque_depth_pass_location;
    // a cutout's MSAA coverage (texture edge, gevr_edge_coverage): the bound target's
    // samples when the program was loaded, and uEdgeA2C's location and value last set
    GLint edge_samples, edge_a2c_location, edge_a2c_set;


    GLint eyeOffsetLeftLocation;
    GLint eyeOffsetRightLocation;

    GLint isMenuLocation;
    GLint worldScaleLocation;

    GLint IsTitleLegal;
    GLint vrFlatLocation;
    GLint decalBiasLocation;   // GoldenEye: view-space depth nudge for the decal band

    GLint TanHalfFovLeft;
    GLint TanHalfFovRight;

    GLint scopeLocation;       // GoldenEye (issue #40): the sniper scope's pass
    GLint scopeVPLocation;
    GLint scopeHeadPLocation;
    GLint reprojLocation;      // GoldenEye (issue #53): the in-between frame's redraw
    GLint reprojVPLocation;
    GLint zTintLocation;       // GoldenEye (issue #72): gevr_zdebug.txt's depth-state tint
    // Dynamic lights (#386, gevr_dlight.h): the room's mask, the view's lights, the
    // projection that makes camera space of aVtxPos; what was last set on this program
    GLint dlMaskLocation, dlPosLocation, dlColLocation, dlHeadPLocation;
    uint32_t dlGen;
    int dlMaskSet;
    // The house's room depth (gevr_envdepth.h, gevr_env_apply): its uniforms, the frame
    // last given to this program and whether the test is on for it
    GLint envOnLocation, envRotLocation, envTransLocation, envUvLocation, envZLocation, envEyeLocation, envVpLocation;
    uint32_t envGen;
    int envOnSet;
    float envMargin;   // the margin last given (a slice's hole takes a wider one: gevrEnvDepthPortalRule)
    GLint mrClipOnLocation;    // Mixed Reality Diorama cutaway box enable
    GLint mrClipMatLocation;   // Mixed Reality Diorama view-space -> cutaway [-1,1]^3 matrix
    GLint mrOccCamLocation;    // Mixed Reality Diorama sightline cutaway camera + Y ratio
    GLint mrOccBondLocation;   // Mixed Reality Diorama sightline cutaway Bond chest + cone radius
    GLint mrRoofHeightLocation;// Mixed Reality Diorama dollhouse ceiling cut height in game metres
    unsigned dioramaGen;       // the clip box it last had (s_dioramaGen)
    int dioramaClipNow;        // the uDioramaClip this program last had (gfx_opengl_diorama_room)
    GLint dioramaClipLocation; // Diorama clip-box + Dollhouse ceiling cutoff (flat/WebGL2 spectator)
    GLint dioramaMatLocation;
    GLint dioramaBoundsLocation;

    // GoldenEye: static meshes (gevr_static_mesh.h). A program's mesh variant
    // (gevr_mesh_program) is the same program with a vertex shader that reads a
    // mesh's own Vtx and takes the batch's floats as uniforms.
    uint64_t shader_id0;
    uint32_t shader_id1;
    bool opt_fog, opt_grayscale, is_mesh;
    float motion_cut;   // SpaceWarp: the alpha a cutout discards below, 0 for none (gfx_vr_motion_pass)
    GLint meshTintLocation, meshLitLocation, meshAmbientLocation, meshLightDirLocation, meshLightColorLocation,
        meshNumLightsLocation, meshFogLocation, meshFogParamsLocation, meshFogEyeLocation, meshValidLocation;
    // each array element on its own: the compiler keeps only those the shader uses
    GLint meshWoundCountLocation, meshWoundLocation;
    GLint meshNormalTexLocation, meshNormalAxisLocation, meshMPLocation, meshTexLocation[2], meshTexRotationLocation[2], meshInSelLocation[GFX_MESH_MAX_INPUTS],
        meshInConstLocation[GFX_MESH_MAX_INPUTS];

};



struct Framebuffer {
    uint32_t width, height;
    bool has_depth_buffer;
    uint32_t msaa_level;
    bool invert_y;

    bool is_multiview; // VR

    GLuint fbo, clrbuf, clrbuf_msaa, rbo;
};

static std::map<pair<uint64_t, uint32_t>, struct ShaderProgram> shader_program_pool;
// GoldenEye: the static-mesh variants, by the same key; one that failed is kept with program 0
static std::map<pair<uint64_t, uint32_t>, struct ShaderProgram> mesh_program_pool;
// ... and the static variants a mesh without bones draws with (gevr_mesh_program)
static std::map<pair<uint64_t, uint32_t>, struct ShaderProgram> static_program_pool;
static bool s_buildMesh;          // gfx_opengl_create_and_load_new_shader makes a mesh variant
static bool s_buildStatic;        // ... without the skin, light, tint and wound code
static bool s_meshClipDistance;   // GL_EXT_clip_cull_distance: the CPU's far reject under depth clamp
static bool s_meshBroken;         // a mesh variant failed: the CPU draws the meshes
static GLuint s_skinPaletteBuffer; // one transient UBO; redraw uploads its saved palette
static uint32_t s_glGeneration;   // gfx_opengl_init: buffers made in an older context are gone
static bool s_drawElements;       // gevr_issue_draw: the bound static mesh's indices, not the vertex ring
/* gfx_opengl_draw_mesh leaves its mesh program, vertex array, clip distance
 * and culling bound for the next run of the same list, as the redraw replay
 * keeps a program across its draws; switching to fast3d's program and back
 * for each of a wide view's hundreds of runs made the driver validate every
 * draw anew. gevr_mesh_settle() puts back what fast3d left bound, before any
 * other drawing, program, framebuffer or vertex-array work. */
static struct ShaderProgram* s_meshLazyBase;   // fast3d's program while a mesh one is bound
static GLuint s_meshLazyVao;
static int s_meshLazyCull;
static unsigned s_meshGpuMade;                // gevr_mesh_gpu binds the ring's array when it makes one
static void gevr_mesh_settle(void);
// What gfx_opengl_set_uniforms last wrote to each mesh variant: a mesh draw binds
// its variant and the frontend's program again each time, and these rarely change
struct GevrMeshUniforms {
    int frame, filter[2], menu, title, flat;
    float noise, eye[8], scale, tan[2];
};
static std::map<const struct ShaderProgram*, GevrMeshUniforms> s_meshUniforms;
struct GevrMeshDrawUniforms { bool valid = false; GfxMeshDrawParams params = {}; };
static std::map<const struct ShaderProgram*, GevrMeshDrawUniforms> s_meshDrawUniforms;
static float s_skinPaletteRows[GEVR_SKIN_BONES][12];
static bool s_skinPaletteUploaded;
static GLuint opengl_vbo;
static GLuint opengl_vao;
static bool current_depth_mask;
// GoldenEye: the current draws use the RDP's decal Z mode (see gfx_opengl_draw_triangles).
static bool s_decalZ;
/*
 * PORT test switch (decal cropping): files/gevr_decal.txt "mode a b", re-read
 * every ~2 s, picks how ZMODE_DEC draws are depth-tested so candidates can be
 * compared live in the headset:
 *   0  polygon offset -2,-2 (the default, as gepc-ref)
 *   1  polygon offset a,b
 *   2  offset -2,-2 plus a fixed pull of a view units toward the eye
 *   3  the two-pass stencil band (HANDOFF 57/60), half-width a view units
 *   4  room decals reach a view units (at scale 1) behind the surface in front
 */
static bool s_isDecal;
static int s_decalMode = 0;
static float s_decalA = 0.0f, s_decalB = 0.0f;
static void gevr_decal_switch_poll(void)
{
    static unsigned n;
    if ((n++ % 240) != 0) return;
#ifdef GEVR_PC
    FILE *f = fopen("gevr_decal.txt", "r");   /* the data folder (Apple's, the PC's) */
#else
    FILE *f = fopen("/sdcard/Android/data/com.gevr.port/files/gevr_decal.txt", "r");
#endif
    int mode = 0;
    float a = 0.0f, b = 0.0f;
    if (f) {
        if (fscanf(f, "%d %f %f", &mode, &a, &b) < 1) mode = 0;
        fclose(f);
    }
    if (mode != s_decalMode || a != s_decalA || b != s_decalB) {
        s_decalMode = mode;
        s_decalA = a;
        s_decalB = b;
        sysLogPrintf(LOG_NOTE, "decalswitch: mode %d a %.2f b %.2f", mode, a, b);
    }
}

/*
 * PORT test switch (issue #72, geometry showing through walls):
 * files/gevr_zdebug.txt, one int, re-read every ~2 s, so the cause can be
 * seen in the headset without a rebuild:
 *   0  off
 *   1  tint every world draw by its depth state: red = no depth test,
 *      magenta = depth test without Z_CMP (drawn whatever is in front),
 *      green = decal (ZMODE_DEC), cyan = blended (ZMODE_XLU), yellow = Z_CMP
 *      without Z_UPD; untinted = ordinary opaque
 *   2  every draw without Z_CMP is depth-tested (GL_LESS) anyway
 *   3  stereo keeps the per-room portal scissor (bg.c bgScissorCurrentPlayerView)
 * While on, a count of draws per class is logged every 600 frames.
 */
extern "C" { int gevrZDebugMode = 0; }
static unsigned s_zDebugCount[6];
static void gevr_zdebug_poll(void)
{
    static unsigned n;
    unsigned frame = n++;
    if ((frame % 120) != 0) return;
#ifdef GEVR_PC
    FILE *f = fopen("gevr_zdebug.txt", "r");   /* the data folder (Apple's, the PC's) */
#else
    FILE *f = fopen("/sdcard/Android/data/com.gevr.port/files/gevr_zdebug.txt", "r");
#endif
    int mode = 0;
    if (f) {
        if (fscanf(f, "%d", &mode) < 1) mode = 0;
        fclose(f);
    }
    if (mode != gevrZDebugMode) {
        gevrZDebugMode = mode;
        sysLogPrintf(LOG_NOTE, "zdebug: mode %d", mode);
    }
    if (gevrZDebugMode != 0 && (frame % 600) == 0) {
        sysLogPrintf(LOG_NOTE, "zdebug: draws since last: notest %u nocmp %u decal %u xlu %u noupd %u opaque %u",
                     s_zDebugCount[0], s_zDebugCount[1], s_zDebugCount[2], s_zDebugCount[3], s_zDebugCount[4], s_zDebugCount[5]);
        memset(s_zDebugCount, 0, sizeof(s_zDebugCount));
    }
}

/* the class of the next draw under the depth state just set (gfx_opengl_set_depth_mode) */
static int s_zDebugClass = 5;
static const float s_zDebugTints[6][4] = {
    { 1.0f, 0.0f, 0.0f, 0.5f },   // no depth test
    { 1.0f, 0.0f, 1.0f, 0.5f },   // no Z_CMP
    { 0.0f, 1.0f, 0.0f, 0.5f },   // decal
    { 0.0f, 1.0f, 1.0f, 0.5f },   // blended
    { 1.0f, 1.0f, 0.0f, 0.5f },   // no Z_UPD
    { 0.0f, 0.0f, 0.0f, 0.0f },   // ordinary opaque
};
/* the replays (eye redraw, scope) write the tint per draw: the uniform is per program and the
 * game frame's last draw of that program would otherwise colour everything (it flickered) */
static void gevr_zdebug_apply(struct ShaderProgram* prg, bool world)
{
    if (prg == NULL || prg->zTintLocation < 0) return;
    glUniform4fv(prg->zTintLocation, 1, s_zDebugTints[(gevrZDebugMode == 1 && world) ? s_zDebugClass : 5]);
}

/*
 * Issue #72: a room's own display list is being drawn (bg.c VR_ROOM_DL_*).
 * Its decals (the striped walls, trims) take plain polygon offset, not the
 * stencil band: the band draws a decal only within 3 view units of what is
 * already in the depth buffer, and on a decal wall over a doorway of the
 * room behind that left a door-shaped hole with the far room showing
 * (user, Silo, 2026-10-02; Depot #72). The band stays for the game's own
 * decals (texSelect: bullet holes, which must not hang over an edge).
 */
bool gevrRoomDl;
/* The stereo hand-held models (VR_CULL_OFF, gfx_pc.cpp): a gun is a few
 * centimetres thick, so its decals take a band of GEVR_GUN_DECAL_CM, not the
 * world's 3 view units (15 cm on the Dam), which let decals behind another
 * part of GE-X's rocket launcher show through it (user, 2026-10-16). */
bool gevrGunDl;
#define GEVR_GUN_DECAL_CM 1.0f
/*
 * The game's bullet impacts (gfx_pc.cpp VR_IMPACT_DL_*, explosion.c). Only
 * their decals and a hand-held gun's take the band; any other decal (a
 * model's labels and stencils, Bean's or GoldenEye's) lies on its own
 * surface and takes the plain offset, as room decals do and as Dab's Mod
 * draws Bean's. The band's GL_GEQUAL and GL_ALWAYS passes turn the Adreno's
 * low-resolution depth (LRZ) off for the rest of the eye pass, so one band
 * decal made every later draw shade its hidden pixels: Frigate's Bean props
 * put 1-8 in every view, and the eye pass took ~3.5 ms instead of ~2.6
 * (105-115 fps at the dock and pad 60 at 120 Hz; 119 without them).
 */
bool gevrImpactDl;
static bool s_issueGunDecal;   /* the draw being issued is one of them */
/* Read when drawing: fast3d sets the depth mode (s_decalZ) only when it
 * changes, and the tags flush a decal batch, as for gevrRoomDl. */
static inline bool gevr_band_decal(void)
{
    return s_decalZ && (gevrImpactDl || gevrGunDl);
}

static bool s_alphaArgs[2];
/*
 * Frigate's walls: an opaque room decal writes depth. The RDP's decal modes
 * don't, and where the wall's base mesh has an opening under the decal the
 * depth there stays far, so props and rooms drawn after it (behind the wall)
 * painted over the decal - a hole that came and went as the room order
 * changed. Not for blended decals or cutouts, whose clear pixels would hide
 * what is behind.
 */
static bool gevr_decal_writes_depth(void)
{
    return s_isDecal && gevrRoomDl && !s_alphaArgs[0];
}
/* gevrRoomDl only changes how decal batches draw (every use above and in the
 * draw path is under s_isDecal, which only changes after a flush), so a room
 * boundary needs to end the batch only when it is a decal batch. */
bool gfx_opengl_batch_is_decal(void)
{
    return s_isDecal;
}

/* Room decals sit a little off their walls: -2,-2 alone cut Frigate's
 * recessed fixtures. They draw pulled toward the eye by a reach
 * (gevr_room_decal_reach), in the draw itself so the eye pass and the 90 Hz
 * redraw match (a pull set only in draw_triangles, mode 2, made every
 * surface fight on the redraw).
 */
static float s_drawDecalPull;
static unsigned s_rdDraws, s_rdPulled, s_rdLarge, s_rdLogN;
static float s_rdMaxSpan;

static float gevr_vbo_span(const float* vbo, size_t ntris, size_t nfloats)
{
    if (vbo == NULL || ntris == 0 || nfloats < 3) return 0.0f;
    const size_t n = ntris * 3;
    float mn[3] = { vbo[0], vbo[1], vbo[2] };
    float mx[3] = { mn[0], mn[1], mn[2] };
    for (size_t i = 1; i < n; i++) {
        const float* p = vbo + i * nfloats;
        for (int k = 0; k < 3; k++) {
            if (p[k] < mn[k]) mn[k] = p[k];
            if (p[k] > mx[k]) mx[k] = p[k];
        }
    }
    const float dx = mx[0] - mn[0], dy = mx[1] - mn[1], dz = mx[2] - mn[2];
    return sqrtf(dx * dx + dy * dy + dz * dz);
}

/*
 * How far behind the surface in front a room decal still draws, in view
 * units at scale 1. A view unit is 1 / D_800364CC cm (5 cm on the Dam and
 * Surface), so the reach is held at one real size on every stage. Frigate's
 * decals sit a little off their walls: with none, the hull "06" flickered
 * and the port windows were cut. Too much draws a decal through whatever
 * lies just in front of it: at v0.4.5's 80 the Dam's start bridge showed the
 * shadows under it through its beams, and at 10 the ground's edge strip
 * still came through the end ramp. 3 held both (headset, 2026-10-04,
 * gevr_decal.txt mode 4, which sets it).
 */
extern "C" float D_800364CC;
static float gevr_room_decal_reach(void)
{
    const float reach = (s_decalMode == 4) ? s_decalA : 3.0f;
    return reach * D_800364CC;
}

static void gevr_room_decal_log(float span, float pull)
{
    if (s_decalMode == 0 && gevrZDebugMode == 0) return;
    s_rdDraws++;
    if (pull > 0.0f) s_rdPulled++;
    else if (span > 64.0f) s_rdLarge++;
    if (span > s_rdMaxSpan) s_rdMaxSpan = span;
    if ((++s_rdLogN % 240) != 0) return;
    sysLogPrintf(LOG_NOTE, "roomdecal: draws %u band %u large %u maxspan %.1f reach %.1f",
                 s_rdDraws, s_rdPulled, s_rdLarge, s_rdMaxSpan, pull);
    s_rdDraws = s_rdPulled = s_rdLarge = 0;
    s_rdMaxSpan = 0.0f;
}

static uint32_t frame_count;
/* performance pass: the per-draw uniform cache (draw_triangles) */
/*
 * Performance pass: a persistently mapped vertex buffer (GL_EXT_buffer_storage).
 * glBufferData per draw cost ~5 us on the Quest's driver - 2.6 ms a frame at
 * Frigate's hull (505 draws) - and appending with glBufferSubData stalled on
 * buffers the GPU was still reading (tried: 12 -> 35 ms). Mapped once, the
 * buffer takes each batch as a plain memcpy. It is split in three per-frame
 * segments; a fence closes each segment and is waited on only before that
 * segment is written again, two frames later.
 *
 * The eyes are redrawn from a game frame's kept draws until the next one is
 * ready, so a frame must fit its segment: one that spilled into the next
 * left the frame after it to wrap onto vertices still being redrawn. At 4 MB
 * Jungle's start with Bean (some 50,000 vertices of foliage a frame) did, and
 * the stereo view showed a band of wild triangles over the canopy, never the
 * 2D one (2026-10-19). 16 MB holds it several times over.
 */
#define GEVR_PM_SEGMENTS 3
static uint8_t *s_pmPtr;
static GLsizeiptr s_pmSegSize, s_pmOff;
static int s_pmSeg = -1;
static uint32_t s_pmFrame = 0xffffffffu;
static GLsync s_pmFence[GEVR_PM_SEGMENTS];
static unsigned s_pmFallbacks;
/*
 * Every GL without a mapped ring (since 0.5.35; first written for the Vision
 * Pro). Vision Pro: ANGLE on Metal has no GL_EXT_buffer_storage, and with
 * glBufferData per draw nothing kept a draw's vertices, so the eye pass could
 * not be kept: no redraw between game frames (issue #53), no early tick's
 * deferred eye pass, no SpaceWarp motion pass. The frame stood still for a
 * panel slot in three at 90 Hz, or every other at 45, and stick walking or
 * turning showed every edge twice (tester, 2026-11-19). The staged ring is
 * the same three segments in plain memory: a draw made at once still uploads
 * its own vertices, and a replay first uploads its segment whole, once, into
 * that segment's own buffer (gevr_ring_replay_vbo). Its firsts count from the
 * segment's start. No fences: the GPU never reads this memory.
 */
static bool s_stageRing;
static GLsizeiptr s_stageUsed[GEVR_PM_SEGMENTS], s_stageUploaded[GEVR_PM_SEGMENTS];
static unsigned gevr_pm_poll(void *context, uint64_t timeout) {
    return glClientWaitSync(*(GLsync *)context, GL_SYNC_FLUSH_COMMANDS_BIT, timeout);
}
static void gevr_pm_finish(void *) { glFinish(); }
/* Fallbacks drain the GPU; log the 1st, 2nd, 4th, 8th... so a broken driver
 * cannot turn the warning itself into a per-frame cost. */
static void gevr_pm_fallback(const char *what, unsigned result) {
    s_pmFallbacks++;
    if (!(s_pmFallbacks & (s_pmFallbacks - 1)))
        sysLogPrintf(LOG_WARNING, "vertex-ring: %s (0x%x); completed outstanding GPU work (%u so far)",
                     what, result, s_pmFallbacks);
}
static void gevr_pm_next_segment(void)
{
    if (s_stageRing) {
        s_pmSeg = (s_pmSeg + 1) % GEVR_PM_SEGMENTS;
        s_pmOff = (GLsizeiptr)s_pmSeg * s_pmSegSize;
        s_stageUsed[s_pmSeg] = s_stageUploaded[s_pmSeg] = 0;
        return;
    }
    if (s_pmSeg >= 0) {
        if (s_pmFence[s_pmSeg]) glDeleteSync(s_pmFence[s_pmSeg]);
        s_pmFence[s_pmSeg] = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
        if (!s_pmFence[s_pmSeg]) {
            glFinish();   /* nothing to wait on later: the segment must be free now */
            gevr_pm_fallback("fence creation failed", 0);
        }
    }
    s_pmSeg = (s_pmSeg + 1) % GEVR_PM_SEGMENTS;
    if (s_pmFence[s_pmSeg]) {
        const uint64_t timingStart = gevrFrameTimingNow();
        const unsigned result = gevrVertexAwaitOwnership(&s_pmFence[s_pmSeg], gevr_pm_poll, gevr_pm_finish);
        gevrFrameTimingAdd(GEVR_TIME_VERTEX_WAIT, timingStart);
        if (result != GEVR_FENCE_ALREADY && result != GEVR_FENCE_SATISFIED)
            gevr_pm_fallback("fence wait did not signal", result);
        glDeleteSync(s_pmFence[s_pmSeg]);
        s_pmFence[s_pmSeg] = 0;
    }
    s_pmOff = (GLsizeiptr)s_pmSeg * s_pmSegSize;
}
#include <time.h>
static bool s_uniCacheValid;

// Captures own drawing state, including nested captures on another quad.
struct HudCaptureState {
    GLint viewport[4], scissor[4];
    GLboolean scissorEnabled;
    bool hudSize, menu, forceFlat, flat;
};
static HudCaptureState s_captureStates[4];
static void gevr_capture_state_save(unsigned target) {
    HudCaptureState &state = s_captureStates[target];
    glGetIntegerv(GL_VIEWPORT, state.viewport);
    glGetIntegerv(GL_SCISSOR_BOX, state.scissor);
    state.scissorEnabled = glIsEnabled(GL_SCISSOR_TEST);
    state.hudSize = VrIsTitleLegal;
    state.menu = vr_dl_is_pause_or_menu;
    state.forceFlat = gForceFlatShaderForMenu;
    state.flat = gVrFlatPass;
    s_uniCacheValid = false;
}
static void gevr_capture_state_restore(unsigned target) {
    const HudCaptureState &state = s_captureStates[target];
    glViewport(state.viewport[0],state.viewport[1],state.viewport[2],state.viewport[3]);
    glScissor(state.scissor[0],state.scissor[1],state.scissor[2],state.scissor[3]);
    if (state.scissorEnabled) glEnable(GL_SCISSOR_TEST); else glDisable(GL_SCISSOR_TEST);
    VrIsTitleLegal = state.hudSize;
    vr_dl_is_pause_or_menu = state.menu;
    gForceFlatShaderForMenu = state.forceFlat;
    gVrFlatPass = state.flat;
    s_uniCacheValid = false;
}

static float s_uniEye[8], s_uniBias;
static int s_uniFlat, s_uniMenu, s_uniHudSize;

/*
 * Issue #40: the state the fast3d frontend last set, so the sniper scope's pass
 * (gfx_vr_scope_render) can put it back after drawing with its own.
 */
static struct ShaderProgram* s_curPrg;

/* The staged ring's buffers (see s_stageRing), and where the kept passes'
 * ring draws are: the segment, and how much of it they use. */
static GLuint s_stageVbo[GEVR_PM_SEGMENTS];
/* Vision Pro: the staged ring always (its VR needs it). Every other GL without a
 * mapped ring keeps glBufferData per draw, as before 0.5.35, and has the staged
 * ring (s_stageSegment a segment) only while a flat frame wants frames between
 * ticks (gfx_opengl_staged_ring_want). */
static bool s_stageAlways;
static GLsizeiptr s_stageSegment;
static GLsizeiptr s_stageCap[GEVR_PM_SEGMENTS];   // each segment's GL buffer's size
static int s_eyeSeg = -1, s_scopeSeg = -1, s_replaySeg = -1;
static GLsizeiptr s_eyeNeed, s_scopeNeed;
static inline GLsizeiptr gevr_pm_base(void) { return s_stageRing ? (GLsizeiptr)s_pmSeg * s_pmSegSize : 0; }
/* The buffer a replay's ring draws come from: the mapped ring itself, or a
 * staged segment's own buffer. A segment goes up once a game frame, then only
 * what each refresh appends (gevr_interp_rewrite): nothing below an offset
 * already sent changes before the segment's next turn. The buffer grows by half
 * again when a frame outgrows it, which sends the segment whole once. */
static GLuint gevr_ring_replay_vbo(int seg, GLsizeiptr need)
{
    s_replaySeg = seg;
    if (!s_stageRing || seg < 0 || seg >= GEVR_PM_SEGMENTS) return opengl_vbo;
    if (!s_stageVbo[seg]) glGenBuffers(1, &s_stageVbo[seg]);
    glBindBuffer(GL_ARRAY_BUFFER, s_stageVbo[seg]);
    need = std::min(need, s_pmSegSize);
    const uint8_t* const data = s_pmPtr + (size_t)seg * (size_t)s_pmSegSize;
    if (need > s_stageCap[seg]) {
        const GLsizeiptr cap = std::min(s_pmSegSize, std::max(need + need / 2, (GLsizeiptr)1 << 20));
        glBufferData(GL_ARRAY_BUFFER, cap, NULL, GL_STREAM_DRAW);
        s_stageCap[seg] = cap;
        s_stageUploaded[seg] = 0;
    }
    if (s_stageUploaded[seg] < need) {
        glBufferSubData(GL_ARRAY_BUFFER, s_stageUploaded[seg], need - s_stageUploaded[seg], data + s_stageUploaded[seg]);
        s_stageUploaded[seg] = need;
    }
    return s_stageVbo[seg];
}
/* After a replay: fence the mapped ring segment just read so a later frame
 * cannot overwrite it while the GPU is still drawing, and for a staged segment
 * put the ring's attributes back on fast3d's own buffer. */
static void gfx_opengl_vertex_array_set_attribs(struct ShaderProgram* prg);
static void gevr_ring_replay_done(void)
{
    if (!s_stageRing && s_pmPtr != NULL && s_replaySeg >= 0 && s_replaySeg < GEVR_PM_SEGMENTS) {
        if (s_pmFence[s_replaySeg]) glDeleteSync(s_pmFence[s_replaySeg]);
        s_pmFence[s_replaySeg] = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    }
    s_replaySeg = -1;
    if (!s_stageRing) return;
    glBindVertexArray(opengl_vao);
    glBindBuffer(GL_ARRAY_BUFFER, opengl_vbo);
    if (s_curPrg) gfx_opengl_vertex_array_set_attribs(s_curPrg);
}
static bool s_depthArgs[4];
static uint16_t s_depthZmode;
static bool s_opaqueDepthWrite;
/* GEVR_ZMODE_PAINTER (gfx_rendering_api.h): the draw is a painter's section's; its depth
 * goes in after its colour, pushed back by s_painterReach view units (gevr_model.h) */
static bool s_painter;
static float s_painterReach;
extern "C" void gfx_opengl_set_painter_reach(float reach) { s_painterReach = reach; }
/* a replay sets each kept draw's reach; the live one (gfx_pc.cpp sets it only when it changes) comes back after */
struct GevrPainterReachKeep {
    float live = s_painterReach;
    ~GevrPainterReachKeep() { s_painterReach = live; }
};
/*
 * VR_FADE_DEPTH (gfx_pc.cpp; chr.c, propobj.c): the fade of the prop being
 * drawn, 255 none. A guard or prop past the fog's start fades (chrobjFogVisRangeRelated)
 * and draws blended; written no depth, a body lying behind a guard painted over
 * his legs and a CCTV's parts over each other, by their order (Bunker II,
 * user 2026-10-30). Its depth-only draw keeps the pixels as solid as the fade.
 */
uint8_t gevrFadeDepthAlpha = 255;
/* A Your House round (vr_openxr.cpp, each frame): the eye buffer is laid over the real room, so
 * a draw fading out (a body going, VR_FADE_DEPTH) writes no depth. Its silhouette's depth hid
 * every later draw behind it while its colour was all but gone: the room showed through where a
 * guard, a pickup or another body stood (owner 2026-12-07: a headless body "stood invisible
 * hiding other things"). On a level the same pixel shows the level, and the fade keeps its depth. */
extern "C" { int gevrHouseFadeNoDepth = 0; }
/*
 * Dynamic lights (#386, gfx_pc.cpp GEVR_DL_TAG_*): the view's staged light set
 * (gevrDlightGetSet, -1 none) and the mask of its lights the room being drawn
 * lets in. A draw keeps both (GevrEyeDraw, GevrScopeDraw) for its redraws.
 */
int gevrDlSetId = -1;
uint8_t gevrDlMask;

/* the set a draw was made with: none when its ring slot has been reused since */
static const GevrDlightSet* gevr_dl_set(int id, uint32_t gen)
{
    const GevrDlightSet* set = gevrDlightGetSet(id);
    return (set && set->gen == gen && set->count) ? set : NULL;
}

/* the bound program's lights for a draw: its set, and the mask of the set's lights it takes */
static void gevr_dl_apply(struct ShaderProgram* prg, const GevrDlightSet* set, uint8_t mask)
{
    if (prg == NULL || prg->dlMaskLocation < 0) return;
    if (set) mask &= (uint8_t)((1u << set->count) - 1u);
    else mask = 0;
    if (mask && prg->dlGen != set->gen) {
        glUniform4fv(prg->dlPosLocation, (GLsizei)set->count, &set->posInvR[0][0]);
        glUniform4fv(prg->dlColLocation, (GLsizei)set->count, &set->color[0][0]);
        glUniform2f(prg->dlHeadPLocation, set->headP[0], set->headP[1]);
        prg->dlGen = set->gen;
    }
    if (prg->dlMaskSet != (int)mask) {
        glUniform1i(prg->dlMaskLocation, (GLint)mask);
        prg->dlMaskSet = mask;
    }
}

/* the draw being made now (gfx_pc.cpp's current tags) */
static inline void gevr_dl_apply_live(struct ShaderProgram* prg)
{
    const GevrDlightSet* set = gevrDlMask ? gevrDlightGetSet(gevrDlSetId) : NULL;
    gevr_dl_apply(prg, set && set->count ? set : NULL, gevrDlMask);
}
static inline uint32_t gevr_dl_live_gen(void)
{
    const GevrDlightSet* set = gevrDlMask ? gevrDlightGetSet(gevrDlSetId) : NULL;
    return set ? set->gen : 0;
}
/* Mixed Reality state pushed by vr_mr.cpp / bondview2.c (self-contained so
 * standalone shader/replay tests never need extra link stubs). */
static bool  s_mrClipOn = false;
static float s_mrClipMat[16] = {
    1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1
};
static int   s_mrOccOn = 0; /* 0 = off, 1 = view-facing cutaway, 2 = dollhouse ceiling slice + cutaway */
static float s_mrOccCam[4]  = { 0.0f, 0.0f, 0.0f, 0.0f };
static float s_mrOccBond[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
static float s_mrRoofHeight = 2.5f;
extern "C" void gfx_opengl_set_mr_roof_height(float metres) {
    if (metres < 0.35f) metres = 0.35f;
    if (metres > 12.0f) metres = 12.0f;
    if (metres != s_mrRoofHeight) {
        s_mrRoofHeight = metres;
        s_meshUniforms.clear();
        s_uniCacheValid = false;
    }
}
extern "C" void gfx_opengl_set_mr_clip(int active, const float mat[16]) {
    const bool want = (active != 0 && mat != NULL);
    if (want || s_mrClipOn) {
        s_meshUniforms.clear();
        s_uniCacheValid = false;
    }
    s_mrClipOn = want;
    if (s_mrClipOn) memcpy(s_mrClipMat, mat, sizeof(s_mrClipMat));
}
static bool  s_mrRoomPass = false;
static size_t current_framebuffer;
extern "C" void gfx_opengl_set_mr_occlusion(int active, const float cam[4], const float bond[4]) {
    const int want = (active != 0 && cam != NULL && bond != NULL) ? active : 0;
    if (want || s_mrOccOn) {
        s_meshUniforms.clear();
        s_uniCacheValid = false;
    }
    s_mrOccOn = want;
    if (s_mrOccOn) {
        memcpy(s_mrOccCam, cam, sizeof(s_mrOccCam));
        /* Encode dollhouse roof-cut mode in the sign of uMrOccCam.w (negative = dollhouse) */
        if (s_mrOccOn == 2 && s_mrOccCam[3] > 0.0f) {
            s_mrOccCam[3] = -s_mrOccCam[3];
        }
        memcpy(s_mrOccBond, bond, sizeof(s_mrOccBond));
    } else {
        s_mrOccCam[3] = 0.0f;
    }
}
extern "C" void gfx_opengl_set_mr_room_pass(int active) {
    gevr_mesh_settle();
    const bool want = (active != 0);
    if (want == s_mrRoomPass) return;
    s_mrRoomPass = want;
    s_uniCacheValid = false;
    s_meshUniforms.clear();
}
// ... and for the in-between frame's redraw (issue #53, gfx_vr_eye_replay)
static GLint s_curViewport[4], s_curScissor[4];
static bool s_eyeRec, s_eyeReady, s_eyeSpilled, s_eyeClearDepth;   // recording the eye pass / a frame to redraw / spilled / pending depth clear
// frames between game ticks: see s_eyeDraws (gevr_interp_rewrite)
static const uint16_t* s_interpBatch;   // gfx_pc.cpp gfx_flush: this batch's vertices' slots, or NULL
static uint16_t s_interpMeshSlot;       // gfx_pc.cpp: the static mesh drawn next's slot
static std::vector<float> s_interpFloats;
static std::vector<uint16_t> s_interpSlots;
static uint32_t s_keepInterp, s_keepInterpFloat;   // gevr_eye_keep: the draw's, 0 none
static uint32_t s_eyeRecGen;            // each recording of the eye or flat pass (gevr_interp_rewrite)
extern "C" void gfx_opengl_interp_batch(const uint16_t* slots) { s_interpBatch = slots; }
static int s_interpMeshSkin;             // ... and its skin's bones (gevrInterpSkin), 0 none
extern "C" void gfx_opengl_interp_mesh_slot(uint16_t slot, int skin) { s_interpMeshSlot = slot; s_interpMeshSkin = skin; }

/* The early tick's eye pass (gfx_pc.cpp): kept for the replay that draws it once its
 * XR frame has begun, not drawn (nothing may touch the eye image before then). */
static bool s_eyeRecordOnly;
static inline bool gevr_eye_draw_deferred(void)
{
    return s_eyeRecordOnly && !gForceFlatShaderForMenu && !gVrFlatPass;
}
static float s_eyeProj[16], s_eyeHeadP[2], s_eyePresentationVP[16];
static int s_eyeHand = -1;
/*
 * Views (docs/high-refresh.md): split screen, a spectator, third person, a cutscene.
 * When no one mouse-turned view is moved by the look (flat_headset.c), the frames
 * between ticks move each view's camera as the interpolator has it (gevr_interp.h
 * gevrInterpViewDelta), with that view's own projection. [8]: draws of no view.
 */
#define GEVR_VIEW_NONE 8
static bool s_viewMode, s_viewModeWanted;
static float s_viewProj[GEVR_VIEW_NONE + 1][16];   // as s_eyeProj: GL columns, y as the target holds it
static float s_viewMove[GEVR_VIEW_NONE + 1][16];   // the camera's move (column-major), identity without one
static float s_viewVP[GEVR_VIEW_NONE + 1][16];     // projection x move
static void gevr_proj_times(const float* P, const float* delta, float M[16]);
static inline int gevr_cur_view(void)
{
    const int v = gevrInterpView();
    return s_viewMode && v >= 0 && v < GEVR_VIEW_NONE ? v : GEVR_VIEW_NONE;
}
static bool s_eyePresent;
static std::vector<struct ShaderProgram*> s_eyePresentationPrograms;
static void gevr_eye_keep(GLint first, GLsizei count, bool lineMode);
static bool s_flatRec;   // a flat game's frame is being kept (gfx_flat_record)
static void gevr_issue_draw(GLint first, GLsizei count, bool decalZ, bool decalDepth, float decalPull, bool lineMode);
static void gevr_opaque_depth_after_blend(GLint first, GLsizei count);
/*
 * A house round's breach slices (src/game/gevr_house_slice.c): the level's rooms set outside
 * the real house past a hole blown in its wall, to be seen only through that hole. Nothing
 * outside the scanned walls has depth, and their see-through surfaces are cut open at every
 * window, door and gap, so the depth test alone showed a slice through all of them. The hole's
 * own quad marks the stencil's portal bit (MARK: depth-tested against the see-through surfaces
 * and furniture, no colour, no depth), the slice's rooms draw only where it is set (TEST), and
 * the quad unmarks it again (CLEAR: untested). Right in each eye by itself: every view
 * rasterises the quad into its own stencil. Set by the VR_HOUSE_PORTAL_* tags (gfx_pc.cpp) and
 * kept with each draw, so the in-between frames' redraws and the scope do the same.
 */
enum { GEVR_PORTAL_OFF = 0, GEVR_PORTAL_MARK = 1, GEVR_PORTAL_TEST = 2, GEVR_PORTAL_CLEAR = 3 };
static_assert(GEVR_PORTAL_MARK == 1 && GEVR_PORTAL_TEST == 2 && GEVR_PORTAL_CLEAR == 3,
              "gevr_envdepth.h gevrEnvDepthPortalRule reads these numbers");
#define GEVR_PORTAL_BIT 0x02u   // vr_mr.h GEVR_STENCIL_PORTAL_BIT (0x01 is the decal band's)
static uint8_t s_portalMode;
extern "C" void gfx_opengl_set_portal(int mode)
{
    s_portalMode = (mode >= GEVR_PORTAL_OFF && mode <= GEVR_PORTAL_CLEAR) ? (uint8_t)mode : (uint8_t)GEVR_PORTAL_OFF;
}

static std::vector<Framebuffer> framebuffers;
static float current_noise_scale;
static FilteringMode current_filter_mode = FILTER_LINEAR;
static bool current_textures_linear_filter[2] = { false, false };

#if defined(ANDROID) || defined(GEVR_GLES) // VR, and iOS's GLES
static int gl_glsl_version = 130;
static char gl_glsl_version_str[16] = "130";
#else
static int gl_glsl_version = 330;
static char gl_glsl_version_str[16] = "330";
#endif

static GLenum gl_mirror_clamp = GL_MIRROR_CLAMP_TO_EDGE;
static bool gl_es = false;
static bool gl_core_profile = false;




//----------------------------------------------VR

static bool gfx_opengl_is_multiview(void) {
    return use_multiview;
}


static void gfx_opengl_set_eye_offsets(float left_ipd, float left_asym_x, float left_hud, float left_asym_y,
                                       float right_ipd, float right_asym_x, float right_hud, float right_asym_y) {
    gevr_mesh_settle();
    // Left eye (gl_ViewID_OVR == 0)
    s_eye_offsets[0] = left_ipd;     // vec4.x: 3D IPD
    s_eye_offsets[1] = left_asym_x;  // vec4.y: horizontal lens asymmetry
    s_eye_offsets[2] = left_hud;     // vec4.z: 2D offset (HUD)
    s_eye_offsets[3] = left_asym_y;  // vec4.w: vertical lens asymmetry

    // Right eye (gl_ViewID_OVR == 1)
    s_eye_offsets[4] = right_ipd;
    s_eye_offsets[5] = right_asym_x;
    s_eye_offsets[6] = right_hud;
    s_eye_offsets[7] = right_asym_y;

}


extern "C" void gfx_opengl_connect_multiview_fbo(GLuint fbo_id, uint32_t width, uint32_t height) {
    gevr_mesh_settle();
    if (framebuffers.empty()) framebuffers.resize(1);
    Framebuffer& fb = framebuffers[0];
    fb.fbo = fbo_id;   // points to gmultiviewFBO
    fb.width = width;
    fb.height = height;
    fb.has_depth_buffer = true;
    fb.is_multiview = true;
    fb.invert_y = false;
    fb.msaa_level = 1;
    fb.clrbuf = fb.clrbuf_msaa = fb.rbo = 0;
    use_multiview = true;
}

/* vr_screen.cpp without GL_OVR_multiview: framebuffer 0 is the screen target's
 * layer 0 (or the window), drawn with single-view shaders */
extern "C" void gfx_opengl_connect_single_view_fbo(GLuint fbo_id, uint32_t width, uint32_t height) {
    gevr_mesh_settle();
    if (framebuffers.empty()) framebuffers.resize(1);
    Framebuffer& fb = framebuffers[0];
    fb.fbo = fbo_id;
    fb.width = width;
    fb.height = height;
    fb.has_depth_buffer = true;
    fb.is_multiview = false;
    fb.invert_y = false;
    fb.msaa_level = 1;
    fb.clrbuf = fb.clrbuf_msaa = fb.rbo = 0;
}

#if defined(GEVR_PCVR) || defined(GEVR_PC)
/* a debugger's breakpoint for a GL error (the debug output is synchronous) */
extern "C" __attribute__((noinline)) void gevr_gl_error_trap(void) { __asm__ volatile(""); }
#endif

void gfx_opengl_init_multiview() { // VR
    gevr_mesh_settle();
#ifdef GEVR_FLAT
    // A flat game (PC, Android phone/tablet) has one view: the screen target's
    // layer 0 alone and single-view shaders (vr_screen.cpp), on any GPU. Two
    // views there only added a dependence on GL_OVR_multiview, which ANGLE on
    // Metal lacks and the Android emulator's attaches incomplete (2026-11-09).
    sysLogPrintf(LOG_NOTE, "GL: flat game: single view");
    return;
#endif
    // Every two-view shader asks for GL_OVR_multiview2 ("#extension ... : require"),
    // so only that name counts. A GL that lists GL_OVR_multiview alone failed them
    // all: a PC GPU in reports #58-#61, "'GL_OVR_multiview2' is not supported" at
    // the first shader, and before that, desktop GL's strstr took the shorter name
    // as support. Such a GL gets the emulation below, like one without either.
    bool found = false;
    GLint numExts = 0;
    glGetIntegerv(GL_NUM_EXTENSIONS, &numExts);
    for (GLint i = 0; i < numExts; i++) {
        const char* e = (const char*)glGetStringi(GL_EXTENSIONS, i);
        if (e && strcmp(e, "GL_OVR_multiview2") == 0) {
            found = true;
            break;
        }
    }

    if (!found && glad_glTexStorage3D && glad_glFramebufferTextureLayer) {
        // No GL_OVR_multiview (ANGLE on Metal: Vision Pro through Klepton): the
        // same two-view renderer, each eye drawn in its own pass (gevr_mv_emu.h).
        sysLogPrintf(LOG_NOTE, "GL: no GL_OVR_multiview: emulated, one pass per eye");
        gevr_mv_emu_enable();
        glFramebufferTextureMultiviewOVR = gevr_mv_FramebufferTextureMultiviewOVR;
        pfnFramebufferTextureMultisampleMultiviewOVR = nullptr;   // eye MSAA off
        use_multiview = true;
        return;
    }
    if (!found || !glad_glTexStorage3D) {   // the screen target needs both (vr_screen.cpp)
        return;
    }

    glFramebufferTextureMultiviewOVR =
            (PFNGLFRAMEBUFFERTEXTUREMULTIVIEWOVRPROC)
                    SDL_GL_GetProcAddress("glFramebufferTextureMultiviewOVR");
    if (!glFramebufferTextureMultiviewOVR)
        sysFatalError("Could not resolve glFramebufferTextureMultiviewOVR");

    // MSAA multiview
    pfnFramebufferTextureMultisampleMultiviewOVR =
            (PFNGLFRAMEBUFFERTEXTUREMULTISAMPLEMULTIVIEWOVRPROC)SDL_GL_GetProcAddress("glFramebufferTextureMultisampleMultiviewOVR");

    if (!gl_es) {
        // Desktop GL (PC VR): a driver can hand out the entry point without the
        // extension (OVR_multiview_multisampled_render_to_texture is a mobile
        // one); use it only when it is listed.
        const char* e = (const char*)glGetString(GL_EXTENSIONS);
        const bool listed = e && strstr(e, "GL_OVR_multiview_multisampled_render_to_texture");
        sysLogPrintf(LOG_NOTE, "GL: multisampled multiview %s, entry point %s", listed ? "listed" : "not listed",
                     pfnFramebufferTextureMultisampleMultiviewOVR ? "found" : "missing");
        if (!listed) {
            pfnFramebufferTextureMultisampleMultiviewOVR = nullptr;
        }
    }
    if (!pfnFramebufferTextureMultisampleMultiviewOVR) {
        sysLogPrintf(LOG_WARNING, "GL: glFramebufferTextureMultisampleMultiviewOVR not available, multiview MSAA disabled");
    }

    use_multiview = true;
}

static void mv_blit_init() {
    if (mv_blit_prog != 0) return;

    GLuint vs = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(vs, 1, &mv_blit_vs_src, NULL);
    glCompileShader(vs);

    GLuint fs = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(fs, 1, &mv_blit_fs_src, NULL);
    glCompileShader(fs);

    mv_blit_prog = glCreateProgram();
    glAttachShader(mv_blit_prog, vs);
    glAttachShader(mv_blit_prog, fs);
    glLinkProgram(mv_blit_prog);
    glDeleteShader(vs);
    glDeleteShader(fs);

    mv_blit_uTexLoc = glGetUniformLocation(mv_blit_prog, "uTex");
    mv_blit_uFlipYLoc = glGetUniformLocation(mv_blit_prog, "uFlipY");
    mv_blit_uRectLoc = glGetUniformLocation(mv_blit_prog, "uRect");

}


// VR layers mirror
#ifndef ANDROID // if PC

static GLuint menuOverlayProg = 0;
static GLint  menuOverlayMvpLoc = -1;
static GLint  menuOverlayTexLoc = -1;
static GLuint menuOverlayVao = 0, menuOverlayVbo = 0;

static const char* menuOverlayVsSrc =
        "#version 330 core\n"
        "layout(location=0) in vec3 aPos;\n"
        "layout(location=1) in vec2 aUV;\n"
        "uniform mat4 uMVP;\n"
        "out vec2 vUV;\n"
        "void main() {\n"
        "    gl_Position = uMVP * vec4(aPos, 1.0);\n"
        "    vUV = aUV;\n"
        "}\n";

static const char* menuOverlayFsSrc =
        "#version 330 core\n"
        "in vec2 vUV;\n"
        "out vec4 outColor;\n"
        "uniform sampler2D uTex;\n"
        "void main() {\n"
        "    outColor = texture(uTex, vUV);\n"
        "}\n";

static void menuOverlayInit() {
    if (menuOverlayProg != 0) return;

    GLuint vs = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(vs, 1, &menuOverlayVsSrc, NULL);
    glCompileShader(vs);

    GLuint fs = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(fs, 1, &menuOverlayFsSrc, NULL);
    glCompileShader(fs);

    menuOverlayProg = glCreateProgram();
    glAttachShader(menuOverlayProg, vs);
    glAttachShader(menuOverlayProg, fs);
    glLinkProgram(menuOverlayProg);
    glDeleteShader(vs);
    glDeleteShader(fs);

    menuOverlayMvpLoc = glGetUniformLocation(menuOverlayProg, "uMVP");
    menuOverlayTexLoc = glGetUniformLocation(menuOverlayProg, "uTex");

    float verts[] = {
            // pos              // uv
            -0.5f, -0.5f, 0.0f,  0.0f, 0.0f,
            0.5f, -0.5f, 0.0f,  1.0f, 0.0f,
            0.5f,  0.5f, 0.0f,  1.0f, 1.0f,
            -0.5f, -0.5f, 0.0f,  0.0f, 0.0f,
            0.5f,  0.5f, 0.0f,  1.0f, 1.0f,
            -0.5f,  0.5f, 0.0f,  0.0f, 1.0f,
    };

    glGenVertexArrays(1, &menuOverlayVao);
    glGenBuffers(1, &menuOverlayVbo);
    glBindVertexArray(menuOverlayVao);
    glBindBuffer(GL_ARRAY_BUFFER, menuOverlayVbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(verts), verts, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)(3 * sizeof(float)));
    glBindVertexArray(0);
}

extern "C" void gfx_opengl_draw_mirror_menu_overlay(GLuint menuTex, const float* mvp,
                                                    int vpX, int vpY, int vpW, int vpH) {
    gevr_mesh_settle();
    if (menuTex == 0 || mvp == NULL) return;
    menuOverlayInit();

    GLboolean depthWasEnabled = glIsEnabled(GL_DEPTH_TEST);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_SCISSOR_TEST);
    glViewport(vpX, vpY, vpW, vpH);
    glScissor(vpX, vpY, vpW, vpH);

    glUseProgram(menuOverlayProg);
    glUniformMatrix4fv(menuOverlayMvpLoc, 1, GL_FALSE, mvp);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, menuTex);
    glUniform1i(menuOverlayTexLoc, 0);

    glBindVertexArray(menuOverlayVao);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glBindVertexArray(0);

    glDisable(GL_SCISSOR_TEST);
    if (depthWasEnabled) glEnable(GL_DEPTH_TEST);
    glUseProgram(0);
}
#endif
//---------------------------------------------------------------


static int gfx_opengl_get_max_texture_size() {
    GLint max_texture_size;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &max_texture_size);
    return max_texture_size;
}

static const char* gfx_opengl_get_name() {
    return "OpenGL";
}

static struct GfxClipParameters gfx_opengl_get_clip_parameters(void) {
    return { false, framebuffers[current_framebuffer].invert_y };
}

static void gfx_opengl_vertex_array_set_attribs(struct ShaderProgram* prg) {
    size_t num_floats = prg->num_floats;
    size_t pos = 0;

    for (int i = 0; i < prg->num_attribs; i++) {
        if (prg->attrib_locations[i] >= 0) {
            glEnableVertexAttribArray(prg->attrib_locations[i]);
            glVertexAttribPointer(prg->attrib_locations[i], prg->attrib_sizes[i], GL_FLOAT, GL_FALSE,
                                  num_floats * sizeof(float), (void*)(pos * sizeof(float)));
        }
        pos += prg->attrib_sizes[i];
    }
}

static void gfx_opengl_set_uniforms(struct ShaderProgram* prg) {
    if (prg->frame_count_location >= 0) {
        glUniform1i(prg->frame_count_location, frame_count);
    }
    if (prg->noise_scale_location >= 0) {
        glUniform1f(prg->noise_scale_location, current_noise_scale);
    }
    if (prg->three_point_filter_locations[0] >= 0) {
        glUniform1i(prg->three_point_filter_locations[0], current_textures_linear_filter[0]);
    }
    if (prg->three_point_filter_locations[1] >= 0) {
        glUniform1i(prg->three_point_filter_locations[1], current_textures_linear_filter[1]);
    }


    if (use_multiview) { // VR

        if (prg->eyeOffsetLeftLocation >= 0)
            glUniform4f(prg->eyeOffsetLeftLocation,
                        s_eye_offsets[0], s_eye_offsets[1], s_eye_offsets[2], s_eye_offsets[3]);

        if (prg->eyeOffsetRightLocation >= 0)
            glUniform4f(prg->eyeOffsetRightLocation,
                        s_eye_offsets[4], s_eye_offsets[5], s_eye_offsets[6], s_eye_offsets[7]);

        if (prg->isMenuLocation >= 0)
            glUniform1i(prg->isMenuLocation, vr_dl_is_pause_or_menu ? 1 : 0);

        if (prg->worldScaleLocation >= 0)
            glUniform1f(prg->worldScaleLocation, vr_world_scale);

        if (prg->IsTitleLegal >= 0)
            glUniform1i(prg->IsTitleLegal, VrIsTitleLegal ? 1 : 0);

        if (prg->vrFlatLocation >= 0)
            glUniform1i(prg->vrFlatLocation, gVrFlatPass ? 1 : 0);

        if (prg->TanHalfFovLeft >= 0)
            glUniform1f(prg->TanHalfFovLeft, g_eyeTanHalfFov[0]);

        if (prg->TanHalfFovRight >= 0)
            glUniform1f(prg->TanHalfFovRight, g_eyeTanHalfFov[1]);

        const int mrClipActive = (s_mrClipOn && !s_mrRoomPass && !gVrFlatPass && !vr_dl_is_pause_or_menu && current_framebuffer == 0) ? 1 : 0;
        const int mrOccActive = (mrClipActive && s_mrOccOn && gevrRoomDl) ? 1 : 0;
        if (prg->mrClipOnLocation >= 0)
            glUniform1i(prg->mrClipOnLocation, mrClipActive);
        if (mrClipActive) {
            if (prg->mrClipMatLocation >= 0)
                glUniformMatrix4fv(prg->mrClipMatLocation, 1, GL_FALSE, s_mrClipMat);
            if (prg->scopeHeadPLocation >= 0 && (s_eyeHeadP[0] != 0.0f || s_eyeHeadP[1] != 0.0f))
                glUniform2f(prg->scopeHeadPLocation, s_eyeHeadP[0], s_eyeHeadP[1]);
        }
        if (prg->mrOccCamLocation >= 0) {
            if (mrOccActive) glUniform4fv(prg->mrOccCamLocation, 1, s_mrOccCam);
            else glUniform4f(prg->mrOccCamLocation, 0.0f, 0.0f, 0.0f, 0.0f);
        }
        if (mrOccActive && prg->mrOccBondLocation >= 0)
            glUniform4fv(prg->mrOccBondLocation, 1, s_mrOccBond);
        if (mrOccActive && prg->mrRoofHeightLocation >= 0)
            glUniform1f(prg->mrRoofHeightLocation, s_mrRoofHeight);
    }

}

static void gfx_opengl_unload_shader(struct ShaderProgram* old_prg) {
    gevr_mesh_settle();
    if (old_prg != NULL) {
        for (int i = 0; i < old_prg->num_attribs; i++) {
            if (old_prg->attrib_locations[i] >= 0) {
                glDisableVertexAttribArray(old_prg->attrib_locations[i]);
            }
        }
    }
}

/* VR_HUD_FULL_SIZE_BEGIN/END (issue #42): the shrink is a uniform, written when
 * a program is loaded, so the current program's copy is written here too. */
void gfx_opengl_vr_hud_full_size(bool full)
{
    gevr_mesh_settle();
    // Nested size scopes restore their caller's choice rather than forcing
    // the ordinary HUD size when an inner timer ends.
    static bool previous[16];
    static unsigned depth;
    if (full) {
        if (depth < 16) previous[depth++] = VrIsTitleLegal;
        VrIsTitleLegal = false;
    } else {
        VrIsTitleLegal = depth ? previous[--depth] : true;
    }
    s_uniCacheValid = false;
    if (s_curPrg != NULL && s_curPrg->IsTitleLegal >= 0) {
        glUniform1i(s_curPrg->IsTitleLegal, VrIsTitleLegal ? 1 : 0);
    }
}

/* The Diorama's cutaway box on a single-view game: a flat screen's spectator
 * (docs/spectator.md, bondview2.c). The vertex shader rebuilds each vertex's view
 * position from its clip position with the projection's x and y scales (uHeadP). */
static int s_dioramaClipEnabled = 0;
static float s_dioramaMat[16] = { 1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1 };
static float s_dioramaBounds[4] = { 1e6f, 1e6f, 1e6f, -1e6f };
static float s_dioramaHeadP[2] = { 1.0f, 1.0f };

static unsigned s_dioramaGen = 1;   /* counts the boxes set: a mesh's program is not bound by gfx_opengl_load_shader */
static void gfx_opengl_apply_diorama_uniforms(struct ShaderProgram *prg)
{
    if (!prg || prg->dioramaClipLocation < 0) return;
    prg->dioramaGen = s_dioramaGen;
    prg->dioramaClipNow = s_dioramaClipEnabled ? 1 : 0;
    glUniform1i(prg->dioramaClipLocation, prg->dioramaClipNow);
    if (s_dioramaClipEnabled) {
        if (prg->dioramaMatLocation >= 0) glUniformMatrix4fv(prg->dioramaMatLocation, 1, GL_FALSE, s_dioramaMat);
        if (prg->dioramaBoundsLocation >= 0) glUniform4fv(prg->dioramaBoundsLocation, 1, s_dioramaBounds);
        if (!use_multiview && prg->scopeHeadPLocation >= 0) glUniform2f(prg->scopeHeadPLocation, s_dioramaHeadP[0], s_dioramaHeadP[1]);
    }
}

/* The ceilings' cut (bounds.w) is the level's own geometry's alone, as a headset's Dollhouse
 * (mrRoofH, below): before each draw, whether it is a room's. */
static bool gfx_opengl_diorama_roof(void) { return s_dioramaClipEnabled && s_dioramaBounds[3] > -1e5f; }
/* the roofs cut in a Diorama now, a headset's or a flat screen's: a room's draws and the rest are
 * then drawn apart (gfx_pc.cpp VR_ROOM_DL_*) */
bool gfx_opengl_rooms_apart(void) { return s_mrOccOn != 0 || gfx_opengl_diorama_roof(); }
static void gfx_opengl_diorama_room(struct ShaderProgram *prg, bool room)
{
    if (!prg || prg->dioramaClipLocation < 0 || !gfx_opengl_diorama_roof()) return;
    const int want = room ? 2 : 1;
    if (prg->dioramaClipNow == want) return;
    prg->dioramaClipNow = want;
    glUniform1i(prg->dioramaClipLocation, want);
}

extern "C" void gfx_opengl_set_diorama_clip(int enabled, const float clipMat16[16], float halfX, float halfY, float halfZ, float roofHeight,
                                            float p00, float p11)
{
    s_dioramaClipEnabled = enabled ? 1 : 0;
    if (p00 > 1e-6f && p11 > 1e-6f) {
        s_dioramaHeadP[0] = p00;
        s_dioramaHeadP[1] = p11;
    }
    if (clipMat16) memcpy(s_dioramaMat, clipMat16, sizeof(s_dioramaMat));
    s_dioramaBounds[0] = halfX;
    s_dioramaBounds[1] = halfY;
    s_dioramaBounds[2] = halfZ;
    s_dioramaBounds[3] = roofHeight;
    s_dioramaGen++;
    if (s_curPrg) gfx_opengl_apply_diorama_uniforms(s_curPrg);
}

static void gfx_opengl_load_shader(struct ShaderProgram* new_prg) {
    gevr_mesh_settle();
    GevrCpuSection timing(GEVR_TIME_SHADER_BIND);
    // if (!new_prg) return;
    s_curPrg = new_prg;
    glUseProgram(new_prg->opengl_program_id);
    gfx_opengl_vertex_array_set_attribs(new_prg);
    gfx_opengl_set_uniforms(new_prg);
    gfx_opengl_apply_diorama_uniforms(new_prg);
    if (new_prg->edge_a2c_location >= 0) {
        // the bound target's samples: the eye images under Anti-aliasing, 1 for the
        // HUD captures and other single-sample targets
        GLint samples = 1;
        glGetIntegerv(GL_SAMPLES, &samples);
        new_prg->edge_samples = samples > 1 ? samples : 1;
        static bool logged;
        if (new_prg->edge_samples > 1 && !logged) {
            logged = true;
            vr_log("gfx: cutout edges take %d-sample alpha-to-coverage", (int)new_prg->edge_samples);
        }
    }
    if (new_prg->is_mesh) {
        s_meshUniforms.erase(new_prg);   // gevr_mesh_bind writes them again
    }

    gCurEyeOffsetLeftLoc  = new_prg->eyeOffsetLeftLocation;
    gCurEyeOffsetRightLoc = new_prg->eyeOffsetRightLocation;
    gCurVrFlatLoc = new_prg->vrFlatLocation;
    gCurIsMenuLoc = new_prg->isMenuLocation;
    gCurDecalBiasLoc = new_prg->decalBiasLocation;
    s_uniCacheValid = false;   /* gfx_opengl_set_uniforms just wrote them */
}

static void append_str(char* buf, size_t* len, const char* str) {
    while (*str != '\0') {
        buf[(*len)++] = *str++;
    }
}

static void append_line(char* buf, size_t* len, const char* str) {
    while (*str != '\0') {
        buf[(*len)++] = *str++;
    }
    buf[(*len)++] = '\n';
}

#define RAND_NOISE "((random(vec3(floor(gl_FragCoord.xy * noise_scale), float(frame_count))) + 1.0) / 2.0)"

static const char* shader_item_to_str(uint32_t item, bool with_alpha, bool only_alpha, bool inputs_have_alpha,
                                      bool hint_single_element) {
    if (!only_alpha) {
        switch (item) {
            case SHADER_0:
                return with_alpha ? "vec4(0.0, 0.0, 0.0, 0.0)" : "vec3(0.0, 0.0, 0.0)";
            case SHADER_1:
                return with_alpha ? "vec4(1.0, 1.0, 1.0, 1.0)" : "vec3(1.0, 1.0, 1.0)";
            case SHADER_INPUT_1:
                return with_alpha || !inputs_have_alpha ? "vInput1" : "vInput1.rgb";
            case SHADER_INPUT_2:
                return with_alpha || !inputs_have_alpha ? "vInput2" : "vInput2.rgb";
            case SHADER_INPUT_3:
                return with_alpha || !inputs_have_alpha ? "vInput3" : "vInput3.rgb";
            case SHADER_INPUT_4:
                return with_alpha || !inputs_have_alpha ? "vInput4" : "vInput4.rgb";
            case SHADER_TEXEL0:
                return with_alpha ? "texVal0" : "texVal0.rgb";
            case SHADER_TEXEL0A:
                return hint_single_element ? "texVal0.a"
                                           : (with_alpha ? "vec4(texVal0.a, texVal0.a, texVal0.a, texVal0.a)"
                                                         : "vec3(texVal0.a, texVal0.a, texVal0.a)");
            case SHADER_TEXEL1A:
                return hint_single_element ? "texVal1.a"
                                           : (with_alpha ? "vec4(texVal1.a, texVal1.a, texVal1.a, texVal1.a)"
                                                         : "vec3(texVal1.a, texVal1.a, texVal1.a)");
            case SHADER_TEXEL1:
                return with_alpha ? "texVal1" : "texVal1.rgb";
            case SHADER_COMBINED:
                return with_alpha ? "texel" : "texel.rgb";
            case SHADER_NOISE:
                return with_alpha ? "vec4(" RAND_NOISE ", " RAND_NOISE ", " RAND_NOISE ", " RAND_NOISE ")"
                                  : "vec3(" RAND_NOISE ", " RAND_NOISE ", " RAND_NOISE ")";
        }
    }
    else {
        switch (item) {
            case SHADER_0:
                return "0.0";
            case SHADER_1:
                return "1.0";
            case SHADER_INPUT_1:
                return "vInput1.a";
            case SHADER_INPUT_2:
                return "vInput2.a";
            case SHADER_INPUT_3:
                return "vInput3.a";
            case SHADER_INPUT_4:
                return "vInput4.a";
            case SHADER_TEXEL0:
                return "texVal0.a";
            case SHADER_TEXEL0A:
                return "texVal0.a";
            case SHADER_TEXEL1A:
                return "texVal1.a";
            case SHADER_TEXEL1:
                return "texVal1.a";
            case SHADER_COMBINED:
                return "texel.a";
            case SHADER_NOISE:
                return RAND_NOISE;
        }
    }
    return "";
}

#undef RAND_NOISE

static void append_formula(char* buf, size_t* len, uint8_t c[2][4], bool do_single, bool do_multiply, bool do_mix,
                           bool with_alpha, bool only_alpha, bool opt_alpha) {
    if (do_single) {
        append_str(buf, len, shader_item_to_str(c[only_alpha][3], with_alpha, only_alpha, opt_alpha, false));
    }
    else if (do_multiply) {
        append_str(buf, len, shader_item_to_str(c[only_alpha][0], with_alpha, only_alpha, opt_alpha, false));
        append_str(buf, len, " * ");
        append_str(buf, len, shader_item_to_str(c[only_alpha][2], with_alpha, only_alpha, opt_alpha, true));
    }
    else if (do_mix) {
        append_str(buf, len, "mix(");
        append_str(buf, len, shader_item_to_str(c[only_alpha][1], with_alpha, only_alpha, opt_alpha, false));
        append_str(buf, len, ", ");
        append_str(buf, len, shader_item_to_str(c[only_alpha][0], with_alpha, only_alpha, opt_alpha, false));
        append_str(buf, len, ", ");
        append_str(buf, len, shader_item_to_str(c[only_alpha][2], with_alpha, only_alpha, opt_alpha, true));
        append_str(buf, len, ")");
    }
    else {
        append_str(buf, len, "(");
        append_str(buf, len, shader_item_to_str(c[only_alpha][0], with_alpha, only_alpha, opt_alpha, false));
        append_str(buf, len, " - ");
        append_str(buf, len, shader_item_to_str(c[only_alpha][1], with_alpha, only_alpha, opt_alpha, false));
        append_str(buf, len, ") * ");
        append_str(buf, len, shader_item_to_str(c[only_alpha][2], with_alpha, only_alpha, opt_alpha, true));
        append_str(buf, len, " + ");
        append_str(buf, len, shader_item_to_str(c[only_alpha][3], with_alpha, only_alpha, opt_alpha, false));
    }
}



// OpenXR supplies asymmetric projection centres.  The original renderer only
// accounted for the horizontal centre, so carry the vertical centre in the
// fourth eye-offset component and apply it to clip-space Y below.
const char* vr_shader = R"(
vec4 mvPos = aVtxPos;

// GoldenEye (issue #53): an in-between XR frame redraws the last game frame
// from the head's newer pose - back to that frame's camera space (x/P00,
// y/P11, -w), then through the head's move and the projection. Not the
// screen-locked draws (w = 1, and the HUD's marker values).
if (uReproj == 1) {
    float vr_wm1 = abs(aVtxPos.w - 1.0);
    if (vr_wm1 != 0.0 && vr_wm1 != 7.0 && vr_wm1 != 8.0 && vr_wm1 != 9.0) {
        mvPos = uReprojVP * vec4(aVtxPos.x / uHeadP.x, aVtxPos.y / uHeadP.y, -aVtxPos.w, 1.0);
    }
}

if (uVrFlat == 0) {

bool vr_is_Menu_or_HUD = (abs(mvPos.w - 1.0) == 0.0);
bool vr_is_Menu_or_crosshair_right = (abs(mvPos.w - 1.0) == 9.0);
bool vr_is_crosshair_left = (abs(mvPos.w - 1.0) == 7.0);
bool vr_is_Menu_blur = (abs(mvPos.w - 1.0) == 8.0);

vec4 eyeOffset = (gl_ViewID_OVR == 0u) ? uEyeOffsetLeft : uEyeOffsetRight;
#ifdef GEVR_SHARED_EYE_Y
eyeOffset.w = uEyeOffsetLeft.w;   // the same for both eyes; a capture parks the right eye's at 1000
#endif

// --------------------
// MENU / HUD IN PAUSE MODE (uIsMenu == 1)
// --------------------

if (uIsMenu == 1){
    mvPos.x -= eyeOffset.z * mvPos.w;
}

// --------------------
// GAME (uIsMenu == 0): HUD
// --------------------

if (uIsMenu == 0 && vr_is_Menu_or_HUD) {
    mvPos.w *= 0.90f;
    mvPos.x -= eyeOffset.z * mvPos.w;
    mvPos.y -= eyeOffset.w * mvPos.w;
}
else if (uIsMenu == 0 && vr_is_Menu_or_crosshair_right) {
    mvPos.w *= 0.90f;
    mvPos.x -= eyeOffset.z * mvPos.w;
    mvPos.y -= eyeOffset.w * mvPos.w;
}
else if (uIsMenu == 0) {
    mvPos.x -= eyeOffset.x + (eyeOffset.y * mvPos.w);
    mvPos.y -= eyeOffset.w * mvPos.w;
}

// --------------------
// "Legal" title splash
// --------------------
if (uIsTitleLegal == 1 && vr_is_Menu_or_HUD) {
    mvPos.w = 1.5f;
}

} // uVrFlat == 0

gl_Position = mvPos;
)";





static struct ShaderProgram* gfx_opengl_create_and_load_new_shader(uint64_t shader_id0, uint32_t shader_id1) {
    gevr_mesh_settle();
    GevrCpuSection timing(GEVR_TIME_SHADER_COMPILE);
    struct CCFeatures cc_features = { 0 };
    gfx_cc_get_features(shader_id0, shader_id1, &cc_features);

    // Shader variants used by menus can be substantially larger than gameplay
    // variants.  The VR prelude alone is over 3 KiB, so the former 4 KiB vertex
    // buffer could overflow while entering a menu and corrupt the native stack.
    char vs_buf[16384];
    char fs_buf[16384];
    size_t vs_len = 0;
    size_t fs_len = 0;
    size_t num_floats = 4;


    // Vertex shader

    vs_len += sprintf(vs_buf + vs_len, "#version %s\n", gl_glsl_version_str);
    // the house's room depth test (gevr_env_apply): two-view shaders that have texture arrays,
    // and only the variants made while the headset's depth runs (SHADER_OPT_ENVDEPTH). Compiled
    // into every world shader, even switched off, it cost Bean ~0.4 ms of a 120 Hz frame's GPU
    // time on battery outside any house round (v0.5.34 vs the batch, 2026-12-06).
    const bool envShader = (shader_id1 & SHADER_OPT_ENVDEPTH) != 0 && use_multiview && gl_glsl_version >= 130;
    if (s_buildMesh && s_meshClipDistance && gl_es) {
        append_line(vs_buf, &vs_len, "#extension GL_EXT_clip_cull_distance : require");
    }


    if (use_multiview) { // VR
        append_line(vs_buf, &vs_len,
                    "#extension GL_OVR_multiview2 : require");
        append_line(vs_buf, &vs_len,
                    "layout(num_views = 2) in;");
        if (!gl_es) {
            // Desktop GL (PC VR, NVIDIA): a gl_Position.y that depends on the
            // view came out with its view-dependent part twice in the second
            // view (the right eye drawn one lens-centre shift higher: eye
            // dumps, 2026-11-09). The vertical centre is the same for both
            // eyes, so desktop takes the left eye's, and y no longer depends on
            // the view; only x does. (Not the two eyes' mean: a capture - the
            // weapon wheel, the wrist HUD - parks the right eye's offsets at
            // 1000, and the mean pushed the capture off its image.)
            append_line(vs_buf, &vs_len, "#define GEVR_SHARED_EYE_Y 1");
        }

        // --- New Menu uniforms ---
        append_line(vs_buf, &vs_len, "uniform int uIsMenu;");
        append_line(vs_buf, &vs_len, "uniform vec4 uEyeOffsetLeft;");
        append_line(vs_buf, &vs_len, "uniform vec4 uEyeOffsetRight;");
        append_line(vs_buf, &vs_len, "uniform float uWorldScale;");

        append_line(vs_buf, &vs_len, "uniform int uIsTitleLegal;");
        append_line(vs_buf, &vs_len, "uniform float uTanHalfFovLeft;");
        append_line(vs_buf, &vs_len, "uniform float uTanHalfFovRight;");
        append_line(vs_buf, &vs_len, "uniform int uVrFlat;");
        append_line(vs_buf, &vs_len, "uniform vec2 uDecalBias;");
        // GoldenEye (issue #53): the in-between frame's redraw (gfx_vr_eye_replay)
        append_line(vs_buf, &vs_len, "uniform int uReproj;");
        append_line(vs_buf, &vs_len, "uniform mat4 uReprojVP;");
        // Mixed Reality Diorama cutaway box (view-space -> [-1,1]^3, VS-only uniforms)
        append_line(vs_buf, &vs_len, "uniform int uMrClipOn;");
        append_line(vs_buf, &vs_len, "uniform mat4 uMrClipMat;");

    } else {
        // The decal band's nudge (gevr_set_decal_bias) on a flat game too (#269):
        // without it the band's stencil passes ran with no push or pull, so a
        // decal drew only where it lay exactly on the depth already there.
        // Bullet holes a fraction of a unit off their wall (Bean's rebuilt
        // walls, a hole's rounded corners) and the rooms' own decals (Dam's
        // grates) vanished, or showed as slivers, on the PC, phones and Apple TV.
        append_line(vs_buf, &vs_len, "uniform vec2 uDecalBias;");
        // A flat game's frames between game frames (gfx_flat_redraw_frame): as the
        // two-view shader's uReproj
        append_line(vs_buf, &vs_len, "uniform int uReproj;");
        append_line(vs_buf, &vs_len, "uniform mat4 uReprojVP;");
        append_line(vs_buf, &vs_len, "uniform highp int uDioramaClip;");
        append_line(vs_buf, &vs_len, "uniform mat4 uDioramaMat;");
    }

    // The scope pass uses the recorded camera's projection in flat and stereo.
    append_line(vs_buf, &vs_len, "uniform int uScope;");
    append_line(vs_buf, &vs_len, "uniform mat4 uScopeVP;");
    append_line(vs_buf, &vs_len, "uniform vec2 uHeadP;");

    if (gl_es) {
        append_line(vs_buf, &vs_len, "precision highp float;");
    }

    if (gl_glsl_version >= 130) {
        append_line(vs_buf, &vs_len, "#define INPUT in");
        append_line(vs_buf, &vs_len, "#define OUTPUT out");
    }
    else {
        append_line(vs_buf, &vs_len, "#define INPUT attribute");
        append_line(vs_buf, &vs_len, "#define OUTPUT varying");
    }
    if (use_multiview) {
        append_line(vs_buf, &vs_len, "OUTPUT vec3 vMrClipPos;");
        if (envShader) append_line(vs_buf, &vs_len, "flat OUTPUT int vEnvView;");
    }
    if (!use_multiview) {
        append_line(vs_buf, &vs_len, "OUTPUT vec3 vDioramaPos;");
    }

    if (s_buildMesh) {
        // GoldenEye: a static mesh's Vtx (gevr_mesh_gpu) and what gfx_sp_vertex and
        // gfx_sp_tri1 would make of it (gfx_pc.cpp gevr_mesh_params; DAB's
        // gfx_mesh_vs_main). Below, main() makes the usual inputs of them.
        append_line(vs_buf, &vs_len, "INPUT vec3 aMeshPos; INPUT vec3 aWorldNormal;");
        append_line(vs_buf, &vs_len, "uniform int uNormalTex1; uniform vec3 uNormalAxis[4];");
        append_line(vs_buf, &vs_len, "uniform int uWoundCount; uniform vec4 uWound[8];");
        append_line(vs_buf, &vs_len, "INPUT vec2 aMeshST;");
        append_line(vs_buf, &vs_len, "INPUT vec4 aMeshColor;");
        append_line(vs_buf, &vs_len, "uniform mat4 uMeshMP;");
        append_line(vs_buf, &vs_len, "uniform vec4 uMeshTex[2]; uniform vec2 uMeshTexRotation[2];");
        append_line(vs_buf, &vs_len, "uniform mat4 uMeshInSel[7];");
        append_line(vs_buf, &vs_len, "uniform vec4 uMeshInConst[7];");
        append_line(vs_buf, &vs_len, "INPUT vec4 aSkinWeight;");
        append_line(vs_buf, &vs_len, "INPUT vec4 aSkinBone; INPUT vec4 aSkinTint; INPUT float aSkinUnlit; uniform int uMeshTinted;");
        for (int i = 0; i < 4; i++) {
            vs_len += sprintf(vs_buf + vs_len, "INPUT vec3 aSkinP%d;\nINPUT vec3 aSkinN%d;\n", i, i);
        }
        append_line(vs_buf, &vs_len, "layout(std140) uniform SkinPalette { vec4 uSkinRows[192]; };");
        append_line(vs_buf, &vs_len, "uniform uvec2 uSkinValid;");
        append_line(vs_buf, &vs_len, "uniform int uMeshLit, uMeshNumLights;");
        append_line(vs_buf, &vs_len, "uniform vec3 uMeshAmbient, uMeshLightDir[7], uMeshLightColor[7];");
        append_line(vs_buf, &vs_len, "uniform vec4 uMeshFog;");
        append_line(vs_buf, &vs_len, "uniform vec4 uMeshFogParams;");
        append_line(vs_buf, &vs_len, "uniform vec4 uMeshFogEye;");   // GEVR_ROOM_RADIAL (gfx_pc.cpp gevr_fog_radial_scale)
        append_line(vs_buf, &vs_len, "void skinAdd(int b, float w, vec3 p, vec3 n, inout vec3 pos, inout vec3 norm, inout float total) {");
        append_line(vs_buf, &vs_len, "  if (w == 0.0 || (uSkinValid[b / 32] & (1u << uint(b % 32))) == 0u) return;");
        append_line(vs_buf, &vs_len, "  vec4 r0 = uSkinRows[b*3], r1 = uSkinRows[b*3+1], r2 = uSkinRows[b*3+2];");
        append_line(vs_buf, &vs_len, "  pos += w * vec3(dot(r0, vec4(p,1.0)), dot(r1, vec4(p,1.0)), dot(r2, vec4(p,1.0)));");
        append_line(vs_buf, &vs_len, "  norm += w * vec3(dot(r0.xyz,n), dot(r1.xyz,n), dot(r2.xyz,n)); total += w;");
        append_line(vs_buf, &vs_len, "}");
    } else {
        append_line(vs_buf, &vs_len, "INPUT vec4 aVtxPos;");
    }

    for (int i = 0; i < 2; i++) {
        if (cc_features.used_textures[i]) {
            if (!s_buildMesh) vs_len += sprintf(vs_buf + vs_len, "INPUT vec2 aTexCoord%d;\n", i);
            vs_len += sprintf(vs_buf + vs_len, "OUTPUT vec2 vTexCoord%d;\n", i);
            num_floats += 2;
        }
    }
    if (cc_features.opt_fog) {
        if (!s_buildMesh) append_line(vs_buf, &vs_len, "INPUT vec4 aFog;");
        append_line(vs_buf, &vs_len, "OUTPUT vec4 vFog;");
        // the w the factor came times (SHADER_OPT_FOG_VERTEX: GoldenEye's fog, flat)
        if (cc_features.opt_fog_vertex) append_line(vs_buf, &vs_len, "OUTPUT float vFogW;");
        num_floats += 4;
    }

    if (cc_features.opt_grayscale) {
        append_line(vs_buf, &vs_len, "INPUT vec4 aGrayscaleColor;");
        append_line(vs_buf, &vs_len, "OUTPUT vec4 vGrayscaleColor;");
        num_floats += 4;
    }

    for (int i = 0; i < cc_features.num_inputs; i++) {
        if (!s_buildMesh) vs_len += sprintf(vs_buf + vs_len, "INPUT vec%d aInput%d;\n", cc_features.opt_alpha ? 4 : 3,
                          i + 1);
        vs_len += sprintf(vs_buf + vs_len, "OUTPUT vec%d vInput%d;\n",
                          cc_features.opt_alpha ? 4 : 3, i + 1);
        num_floats += cc_features.opt_alpha ? 4 : 3;
    }

    // Dynamic lights (#386): the vertex in the game camera's space, as the redraw rebuilds it
    // (x / P00, y / P11, -w); every program carries it, a draw with no lights skips it
    const bool dlShader = gl_glsl_version >= 130;
    if (dlShader) {
        append_line(vs_buf, &vs_len, "uniform vec2 uDlHeadP;");
        append_line(vs_buf, &vs_len, "OUTPUT vec3 vDlView;");
    }

    append_line(vs_buf, &vs_len, "void main() {");
    if (s_buildMesh && s_buildStatic) {
        /*
         * A static mesh (Bean rooms and props) has no bones, lights, tint or
         * wounds: gfx_pc.cpp gevr_mesh_draw_run sets those for skins only. The
         * code for them still ran for every vertex, in every bin and both
         * views: with Jungle's ~100 palms and plants as meshes it cost the
         * eye pass 2.6 ms (6.78 -> 4.20 ms at the start view, 91 -> 120 fps).
         */
        append_line(vs_buf, &vs_len, "    vec3 meshPos = aMeshPos, meshNormal = vec3(0.0); float total = 0.0;");
        append_line(vs_buf, &vs_len, "    vec4 meshColor = aMeshColor;");
    }
    if (s_buildMesh && !s_buildStatic) {
        append_line(vs_buf, &vs_len, "    vec3 meshPos = aMeshPos, meshNormal = vec3(0.0), skinnedPos = vec3(0.0); float total = 0.0;");
        append_line(vs_buf, &vs_len, "    vec4 meshColor = aMeshColor;");
        for (int i = 0; i < 4; i++)
            vs_len += sprintf(vs_buf + vs_len, "    skinAdd(int(aSkinBone[%d]), aSkinWeight[%d], aSkinP%d, aSkinN%d, skinnedPos, meshNormal, total);\n", i, i, i, i);
        append_line(vs_buf, &vs_len, "    if (total > 0.0) {");
        append_line(vs_buf, &vs_len, "      vec3 p = skinnedPos / total;");
        append_line(vs_buf, &vs_len, "      meshPos = trunc(clamp(p + sign(p) * 0.5, -32768.0, 32767.0));");
        append_line(vs_buf, &vs_len, "      float len = length(meshNormal);");
        append_line(vs_buf, &vs_len, "      meshNormal = len > 1e-6 ? trunc(meshNormal * (127.0 / len)) : vec3(0.0);");
        append_line(vs_buf, &vs_len, "    } else { meshNormal = aMeshColor.xyz * 255.0; meshNormal -= step(vec3(128.0), meshNormal) * 256.0; }");
        append_line(vs_buf, &vs_len, "    if (total > 0.0 && uMeshLit == 0) meshColor.rgb = mod(meshNormal, 256.0) / 255.0;");
        append_line(vs_buf, &vs_len, "    if (uMeshLit != 0) {");
        append_line(vs_buf, &vs_len, "      vec3 rgb = uMeshAmbient;");
        append_line(vs_buf, &vs_len, "      for (int i = 0; i < uMeshNumLights; i++) rgb = trunc(rgb + max(0.0, dot(meshNormal, uMeshLightDir[i]) / 127.0) * uMeshLightColor[i]);");
        append_line(vs_buf, &vs_len, "      meshColor.rgb = min(rgb, vec3(255.0)) / 255.0;");
        append_line(vs_buf, &vs_len, "    }");
        append_line(vs_buf, &vs_len, "    if (uMeshTinted != 0) meshColor.rgb = aSkinUnlit > 0.0 || uMeshLit == 0 ? aSkinTint.rgb : meshColor.rgb * aSkinTint.rgb;");
        // DAB xblaMeshWoundStrength: a Bean body's bullet wounds (gevr_bean_wounds.inc.h).
        // The chr combiner lerps to the blood tint by shade alpha, times the shade:
        // a wounded vertex loses alpha and is lifted towards white.
        append_line(vs_buf, &vs_len, "    if (uWoundCount > 0) { float clean = 1.0;");
        append_line(vs_buf, &vs_len, "      for (int i = 0; i < 8; i++) { if (i >= uWoundCount) break; vec3 d = meshPos - uWound[i].xyz;");
        // w: 255 less the bruise's alpha, plus 256 times the radius (60 a body, 40 a head)
        append_line(vs_buf, &vs_len, "        float r = floor(uWound[i].w / 256.0); float s = uWound[i].w - r * 256.0;");
        append_line(vs_buf, &vs_len, "        float f = r > 0.0 ? 1.0 - dot(d, d) / (r * r) : 0.0; if (f > 0.0) clean *= 1.0 - s / 255.0 * f; }");
        append_line(vs_buf, &vs_len, "      float s = 1.0 - clean; meshColor.a = min(meshColor.a, 1.0 - s); meshColor.rgb = mix(meshColor.rgb, vec3(1.0), s); }");
    }
    if (s_buildMesh) {
        append_line(vs_buf, &vs_len, "    vec4 aVtxPos = uMeshMP * vec4(meshPos, 1.0);");
        if (cc_features.opt_fog) {
            append_line(vs_buf, &vs_len, "    float fw = abs(aVtxPos.w) < 0.001 ? 0.001 : aVtxPos.w;");
            append_line(vs_buf, &vs_len, "    float wi = fw < 0.0 ? 32767.0 : 1.0 / fw;");
            append_line(vs_buf, &vs_len, "    vec4 aFog = vec4(uMeshFog.rgb, uMeshFogParams.z != 0.0 ? clamp((uMeshFogParams.w != 0.0 ? (uMeshFogEye.w > 0.0 ? length(vec3(aVtxPos.x * uMeshFogEye.x, aVtxPos.y * uMeshFogEye.y, aVtxPos.w)) : aVtxPos.w) : aVtxPos.z * wi) * uMeshFogParams.x + uMeshFogParams.y, uMeshFogEye.z != 0.0 ? -1.0e6 : 0.0, uMeshFogEye.z != 0.0 ? 1.0e6 : 255.0) / 255.0 : uMeshFog.a);");
        }
        if (s_meshClipDistance) {
            // gfx_sp_tri1 drops a triangle past the squashed far plane at all three
            // corners; depth clamp would draw it at the far plane instead (DAB)
            append_line(vs_buf, &vs_len, "    gl_ClipDistance[0] = (aVtxPos.w > 0.0 && aVtxPos.z * 0.3 > aVtxPos.w) ? -1.0 : 1.0e6;");
        }
        for (int i = 0; i < 2; i++) {
            if (cc_features.used_textures[i]) {
                vs_len += sprintf(vs_buf + vs_len, "    vec2 st%d = aMeshST * uMeshTex[%d].xy;\n    vec2 r%d = uMeshTexRotation[%d]; if (dot(r%d,r%d) == 0.0) r%d = vec2(1.0,0.0);\n    vec2 aTexCoord%d = vec2(r%d.x*st%d.x-r%d.y*st%d.y, r%d.y*st%d.x+r%d.x*st%d.y) + uMeshTex[%d].zw;\n", i,i,i,i,i,i,i,i,i,i,i,i,i,i,i,i,i);
            }
        }
        if(cc_features.used_textures[1]) {
            // DAB G_ENVMAP_EXT: the view ray reflected in the normal, on the mirror
            // sphere (gfx_pc.cpp gevr_reflect_uv; uNormalAxis: right, up, back, eye)
            append_line(vs_buf,&vs_len,"    if(uNormalTex1 != 0) { vec3 n=total>0.0 ? meshNormal : aWorldNormal; float l=length(n); n=l>1e-6 ? n/l : vec3(0.0);");
            append_line(vs_buf,&vs_len,"      vec3 e=meshPos-uNormalAxis[3]; float el=length(e); e=el>1e-6 ? e/el : -uNormalAxis[2]; vec3 r=e-2.0*dot(e,n)*n;");
            append_line(vs_buf,&vs_len,"      vec3 q=vec3(dot(r,uNormalAxis[0]),dot(r,uNormalAxis[1]),dot(r,uNormalAxis[2])); float m=2.0*sqrt(q.x*q.x+q.y*q.y+(q.z+1.0)*(q.z+1.0));");
            append_line(vs_buf,&vs_len,"      aTexCoord1=m>1e-6 ? clamp(q.xy/m+vec2(.5),vec2(0.0),vec2(1.0)) : vec2(.5); }");
        }
        for (int i = 0; i < cc_features.num_inputs; i++) {
            vs_len += sprintf(vs_buf + vs_len, "    vec%d aInput%d = (uMeshInSel[%d] * meshColor + uMeshInConst[%d])%s;\n",
                              cc_features.opt_alpha ? 4 : 3, i + 1, i, i, cc_features.opt_alpha ? "" : ".xyz");
        }
    }
    for (int i = 0; i < 2; i++) {
        if (cc_features.used_textures[i]) {
            vs_len += sprintf(vs_buf + vs_len, "    vTexCoord%d = aTexCoord%d;\n", i, i);
        }
    }
    if (cc_features.opt_fog) {
        append_line(vs_buf, &vs_len, "    vFog = aFog;");
        if (cc_features.opt_fog_vertex) append_line(vs_buf, &vs_len, "    vFogW = aVtxPos.w;");
    }
    if (cc_features.opt_grayscale) {
        append_line(vs_buf, &vs_len, "    vGrayscaleColor = aGrayscaleColor;");
    }
    for (int i = 0; i < cc_features.num_inputs; i++) {
        vs_len += sprintf(vs_buf + vs_len, "    vInput%d = aInput%d;\n", i + 1, i + 1);
    }


    if (dlShader) {
        append_line(vs_buf, &vs_len, "    vDlView = vec3(aVtxPos.x / uDlHeadP.x, aVtxPos.y / uDlHeadP.y, -aVtxPos.w);");
    }

    // VR
    if (use_multiview) {
        append_line(vs_buf, &vs_len, vr_shader);
        append_line(vs_buf, &vs_len, "vMrClipPos = vec3(0.0);");
        if (envShader) append_line(vs_buf, &vs_len, "vEnvView = int(gl_ViewID_OVR);");
        append_line(vs_buf, &vs_len, "if (uMrClipOn != 0 && uIsMenu == 0 && uVrFlat == 0 && uScope == 0 && abs(uHeadP.x) > 0.0001 && abs(uHeadP.y) > 0.0001) {");
        append_line(vs_buf, &vs_len, "    float mr_wm1 = abs(aVtxPos.w - 1.0);");
        append_line(vs_buf, &vs_len, "    if (mr_wm1 != 0.0 && mr_wm1 != 7.0 && mr_wm1 != 8.0 && mr_wm1 != 9.0) {");
        append_line(vs_buf, &vs_len, "        vec3 mrCam = vec3(aVtxPos.x / uHeadP.x, aVtxPos.y / uHeadP.y, -aVtxPos.w);");
        append_line(vs_buf, &vs_len, "        vMrClipPos = (uMrClipMat * vec4(mrCam, 1.0)).xyz;");
        append_line(vs_buf, &vs_len, "    }");
        append_line(vs_buf, &vs_len, "}");
        // GoldenEye decal band (gfx_opengl_draw_triangles): a view-space nudge
        append_line(vs_buf, &vs_len, "gl_Position.z += uDecalBias.x / max(gl_Position.w, max(uDecalBias.y, 0.0001));");
    } else {
        // One view (a flat game: PC, the phone APK): the vertex as fast3d has it.
        // Only the VR prelude above wrote gl_Position, so without it every draw
        // was clipped away and the flat frame stayed black.
        append_line(vs_buf, &vs_len, "    gl_Position = aVtxPos;");
        // back to the game frame's camera space (x / P00, y / P11, -w), through the
        // camera's turn since, and the projection; not what is drawn on the screen (w = 1)
        append_line(vs_buf, &vs_len, "    if (uReproj == 1 && aVtxPos.w != 1.0) gl_Position = uReprojVP * vec4(aVtxPos.x / uHeadP.x, aVtxPos.y / uHeadP.y, -aVtxPos.w, 1.0);");
        append_line(vs_buf, &vs_len, "    vDioramaPos = (uDioramaClip != 0 && aVtxPos.w != 1.0) ? (uDioramaMat * vec4(aVtxPos.x / max(abs(uHeadP.x), 0.0001), aVtxPos.y / max(abs(uHeadP.y), 0.0001), -aVtxPos.w, 1.0)).xyz : vec3(0.0);");
        append_line(vs_buf, &vs_len, "    gl_Position.z += uDecalBias.x / max(gl_Position.w, max(uDecalBias.y, 0.0001));");
    }


    // The far reach (gfx_pc.h GEVR_FAR_DEPTH_SCALE), with or without depth
    // clamp: clamp then only catches what lies past 3.3x the far distance.
    append_line(vs_buf, &vs_len, "    gl_Position.z *= 0.3f;");
    if (use_multiview) {
        // The scope pass: back from the head's clip space to its camera space
        // (the head projection is symmetric, w = -z), then through the scope's
        // camera. It draws into a flat target, so the second view is dropped.
        append_line(vs_buf, &vs_len,
                    "if (uScope == 1) {"
                    " vec4 c = vec4(aVtxPos.x / uHeadP.x, aVtxPos.y / uHeadP.y, -aVtxPos.w, 1.0);"
                    " gl_Position = (gl_ViewID_OVR == 0u) ? uScopeVP * c : vec4(0.0, 0.0, 2.0, 1.0);"
                    " }");
    } else {
        append_line(vs_buf, &vs_len,
                    "if (uScope == 1) gl_Position = uScopeVP * vec4(aVtxPos.x / uHeadP.x, aVtxPos.y / uHeadP.y, -aVtxPos.w, 1.0);");
    }
    append_line(vs_buf, &vs_len, "}");

    // Fragment shader

    fs_len += sprintf(fs_buf + fs_len, "#version %s\n", gl_glsl_version_str);
    const bool edgeCoverage = cc_features.opt_texture_edge && cc_features.opt_alpha;

    if (gl_es) {
        append_line(fs_buf, &fs_len, "precision highp float;");
    }

    if (gl_glsl_version >= 130) {
        append_line(fs_buf, &fs_len, "#define INPUT in");
        append_line(fs_buf, &fs_len, "#define OUTPUT_COLOR outColor");
        append_line(fs_buf, &fs_len, "#define SAMPLE_TEX(tex, uv) texture(tex, uv)");
    }
    else {
        append_line(fs_buf, &fs_len, "#define INPUT varying");
        append_line(fs_buf, &fs_len, "#define OUTPUT_COLOR gl_FragColor");
        append_line(fs_buf, &fs_len, "#define SAMPLE_TEX(tex, uv) texture2D(tex, uv)");
    }

    // Reference approach to color wrapping as in GLideN64
    // Return the wrapped value of x in the interval [low, high)
    append_line(fs_buf, &fs_len, "#define WRAP(x, low, high) mod((x)-(low), (high)-(low)) + (low)");

    append_line(fs_buf, &fs_len,
                "#define TEX_OFFSET(tex, uv, texSize, off) SAMPLE_TEX(tex, uv - (off)/texSize)");

    // append_line(fs_buf, &fs_len, "precision mediump float;");
    for (int i = 0; i < 2; i++) {
        if (cc_features.used_textures[i]) {
            fs_len += sprintf(fs_buf + fs_len, "INPUT vec2 vTexCoord%d;\n", i);
        }
    }
    if (cc_features.opt_fog) {
        append_line(fs_buf, &fs_len, "INPUT vec4 vFog;");
        if (cc_features.opt_fog_vertex) append_line(fs_buf, &fs_len, "INPUT float vFogW;");
    }
    if (cc_features.opt_grayscale) {
        append_line(fs_buf, &fs_len, "INPUT vec4 vGrayscaleColor;");
    }
    for (int i = 0; i < cc_features.num_inputs; i++) {
        fs_len += sprintf(fs_buf + fs_len, "INPUT vec%d vInput%d;\n", cc_features.opt_alpha ? 4 : 3,
                          i + 1);
    }

    if (cc_features.used_textures[0]) {
        append_line(fs_buf, &fs_len, "uniform sampler2D uTex0;");
        if (current_filter_mode == FILTER_THREE_POINT)
            append_line(fs_buf, &fs_len, "uniform int three_point_filter0;");
    }
    if (cc_features.used_textures[1]) {
        append_line(fs_buf, &fs_len, "uniform sampler2D uTex1;");
        if (current_filter_mode == FILTER_THREE_POINT)
            append_line(fs_buf, &fs_len, "uniform int three_point_filter1;");
    }

    append_line(fs_buf, &fs_len, "uniform int frame_count;");
    append_line(fs_buf, &fs_len, "uniform float noise_scale;");
    if (cc_features.opt_alpha) {
        append_line(fs_buf, &fs_len, "uniform int uOpaqueDepthPass;");
    }
    if (edgeCoverage) {
        append_line(fs_buf, &fs_len, "uniform int uEdgeA2C;");
    }
    if (use_multiview) {
        // GoldenEye (issue #72): files/gevr_zdebug.txt mode 1 tints draws by depth state
        append_line(fs_buf, &fs_len, "uniform vec4 uZTint;");
        // Mixed Reality Diorama cutaway box + sightline occlusion dissolve (FS-only uniforms)
        append_line(fs_buf, &fs_len, "INPUT vec3 vMrClipPos;");
        append_line(fs_buf, &fs_len, "uniform vec4 uMrOccCam;");
        append_line(fs_buf, &fs_len, "uniform vec4 uMrOccBond;");
        append_line(fs_buf, &fs_len, "uniform float uMrRoofHeight;");
        if (envShader) {
            // the house's room depth (gevr_envdepth.h, gevr_env_apply)
            append_line(fs_buf, &fs_len, "flat INPUT int vEnvView;");
            append_line(fs_buf, &fs_len, "uniform int uEnvOn;");
            append_line(fs_buf, &fs_len, "uniform highp sampler2DArray uEnvTex;");
            append_line(fs_buf, &fs_len, "uniform mat3 uEnvRot[2];");
            append_line(fs_buf, &fs_len, "uniform vec3 uEnvTrans[2];");
            append_line(fs_buf, &fs_len, "uniform vec4 uEnvUv[2];");
            append_line(fs_buf, &fs_len, "uniform vec4 uEnvZ;");     // near, far (0: none), view units a metre, margin
            append_line(fs_buf, &fs_len, "uniform vec4 uEnvEye[2];"); // NDC of straight ahead, NDC per unit tangent
            append_line(fs_buf, &fs_len, "uniform vec2 uEnvVp;");     // 2 / the eye target's size
        }
    } else {
        append_line(fs_buf, &fs_len, "INPUT vec3 vDioramaPos;");
        // highp in both stages: GLSL ES gives an int highp in a vertex shader and mediump in a
        // fragment one, and WebGL2 refuses to link a uniform whose precisions differ
        append_line(fs_buf, &fs_len, "uniform highp int uDioramaClip;");
        append_line(fs_buf, &fs_len, "uniform vec4 uDioramaBounds;");
    }

    append_line(fs_buf, &fs_len, "float random(in vec3 value) {");
    append_line(fs_buf, &fs_len,
                "    float random = dot(sin(value), vec3(12.9898, 78.233, 37.719));");
    append_line(fs_buf, &fs_len, "    return fract(sin(random) * 143758.5453);");
    append_line(fs_buf, &fs_len, "}");

    if (current_filter_mode == FILTER_THREE_POINT) {
        append_line(fs_buf, &fs_len,
                    "vec4 filter3point(in sampler2D tex, in vec2 texCoord, in vec2 texSize) {");
        append_line(fs_buf, &fs_len, "    vec2 offset = fract(texCoord*texSize - vec2(0.5));");
        append_line(fs_buf, &fs_len, "    offset -= step(1.0, offset.x + offset.y);");
        append_line(fs_buf, &fs_len, "    vec4 c0 = TEX_OFFSET(tex, texCoord, texSize, offset);");
        append_line(fs_buf, &fs_len,
                    "    vec4 c1 = TEX_OFFSET(tex, texCoord, texSize, vec2(offset.x - sign(offset.x), offset.y));");
        append_line(fs_buf, &fs_len,
                    "    vec4 c2 = TEX_OFFSET(tex, texCoord, texSize, vec2(offset.x, offset.y - sign(offset.y)));");
        append_line(fs_buf, &fs_len,
                    "    return c0 + abs(offset.x)*(c1-c0) + abs(offset.y)*(c2-c0);");
        append_line(fs_buf, &fs_len, "}");
    }

    if (cc_features.opt_blur) {
        // blur filter, used for menu backgrounds
        // used to be two for loops from 0 to 4, but apparently Intel drivers crashed when trying to unroll it
        // used to have a const weight array, but apparently drivers for the GT620 do not like const array initializers
        if (current_filter_mode == FILTER_THREE_POINT)
            append_line(fs_buf, &fs_len,
                        "lowp vec4 hookTexture2D(in sampler2D t, in vec2 uv, in vec2 texSize, in int three_point_filter) {");
        else
            append_line(fs_buf, &fs_len,
                        "lowp vec4 hookTexture2D(in sampler2D t, in vec2 uv, in vec2 texSize) {");

        append_line(fs_buf, &fs_len, "    lowp vec4 cw = vec4(0.0);");
        append_line(fs_buf, &fs_len, "    for (int i = 0; i < 16; ++i) {");
        append_line(fs_buf, &fs_len, "        vec2 xy = vec2(float(i & 3), float(i >> 2));");
        append_line(fs_buf, &fs_len, "        lowp float w = 0.009947 - length(xy) * 0.001;");
        append_line(fs_buf, &fs_len, "        vec2 scaled_uv = uv + (vec2(-1.5) + xy) / texSize;");

        if (current_filter_mode == FILTER_THREE_POINT)
            append_line(fs_buf, &fs_len,
                        "        lowp vec4 tex = mix(SAMPLE_TEX(t, scaled_uv), filter3point(t, scaled_uv, texSize), float(three_point_filter));");
        else
            append_line(fs_buf, &fs_len, "        lowp vec4 tex = SAMPLE_TEX(t, scaled_uv);");

        append_line(fs_buf, &fs_len, "        cw += vec4(tex.rgb * w, w);");
        append_line(fs_buf, &fs_len, "    }");
        append_line(fs_buf, &fs_len, "    return vec4(cw.rgb / cw.a, 1.0);");
        append_line(fs_buf, &fs_len, "}");
    }
    else {
        if (current_filter_mode == FILTER_THREE_POINT) {
            append_line(fs_buf, &fs_len,
                        "vec4 hookTexture2D(in sampler2D tex, in vec2 uv, in vec2 texSize, in int three_point_filter) {");
            append_line(fs_buf, &fs_len,
                        "    return mix(SAMPLE_TEX(tex, uv), filter3point(tex, uv, texSize), float(three_point_filter));");
            append_line(fs_buf, &fs_len, "}");
        }
        else {
            append_line(fs_buf, &fs_len,
                        "vec4 hookTexture2D(in sampler2D tex, in vec2 uv, in vec2 texSize) {");
            append_line(fs_buf, &fs_len, "    return SAMPLE_TEX(tex, uv);");
            append_line(fs_buf, &fs_len, "}");
        }
    }

    if (gl_glsl_version >= 130) {
        append_line(fs_buf, &fs_len, "out vec4 outColor;");
    }

    if (dlShader) {
        append_line(fs_buf, &fs_len, "uniform int uDlMask;");
        append_line(fs_buf, &fs_len, "uniform vec4 uDlPos[8];");
        append_line(fs_buf, &fs_len, "uniform vec4 uDlCol[8];");
        append_line(fs_buf, &fs_len, "INPUT vec3 vDlView;");
    }

    append_line(fs_buf, &fs_len, "void main() {");
    if (use_multiview) {
        append_line(fs_buf, &fs_len, "    if (abs(vMrClipPos.x) > 1.0 || abs(vMrClipPos.z) > 1.0 || vMrClipPos.y < -1.0 || vMrClipPos.y > 1.0) discard;");
        append_line(fs_buf, &fs_len, "    if (uMrOccCam.w != 0.0 && (vMrClipPos.x != 0.0 || vMrClipPos.y != 0.0 || vMrClipPos.z != 0.0)) {");
        append_line(fs_buf, &fs_len, "        bool mrDollhouse = (uMrOccCam.w < 0.0);");
        append_line(fs_buf, &fs_len, "        float mrYRatio = abs(uMrOccCam.w);");
        append_line(fs_buf, &fs_len, "        vec3 mrP = vec3(vMrClipPos.x, vMrClipPos.y * mrYRatio, vMrClipPos.z);");
        append_line(fs_buf, &fs_len, "        vec3 mrC = vec3(uMrOccCam.x, uMrOccCam.y * mrYRatio, uMrOccCam.z);");
        append_line(fs_buf, &fs_len, "        vec3 mrB = vec3(uMrOccBond.x, uMrOccBond.y * mrYRatio, uMrOccBond.z);");
        append_line(fs_buf, &fs_len, "        float mrM = uMrOccBond.w;");
        append_line(fs_buf, &fs_len, "        float mrH = mrP.y - mrB.y;");
        append_line(fs_buf, &fs_len, "        if (mrH > mrM * 0.85) {");
        append_line(fs_buf, &fs_len, "            float mrFade = 1.0;");
        /* 0. Dollhouse ceiling cutoff (gevrRoomDl only — never clips Bond, guards, or props):
         * slices off ALL ceilings, tunnel roofs, guardhouse roofs, and overhead overhangs
         * above head height (~2.45m) across the whole diorama so every enemy inside tunnels
         * and indoor rooms is visible when zoomed out. */
        append_line(fs_buf, &fs_len, "            if (mrDollhouse) {");
        append_line(fs_buf, &fs_len, "                float mrRoofH = mrM * max(uMrRoofHeight, 0.5);");
        append_line(fs_buf, &fs_len, "                if (mrH > mrRoofH) mrFade = 0.0;");
        append_line(fs_buf, &fs_len, "                else if (mrH > mrRoofH - mrM * 0.30) mrFade = min(mrFade, clamp((mrRoofH - mrH) / (mrM * 0.30), 0.0, 1.0));");
        append_line(fs_buf, &fs_len, "            }");
        /* 1. Balanced dynamic view-facing cutaway ramp: rotates & shifts live with
         * your headset, map move, and map rotation. Keeps everything around and behind
         * Bond full-height while smoothly clearing foreground cliffs, walls, and roofs
         * between your eyes and Bond. */
        append_line(fs_buf, &fs_len, "            float mrViewS = mrDollhouse ? 1.0 : clamp(uMrRoofHeight, 0.35, 2.5);");
        append_line(fs_buf, &fs_len, "            vec2 mrToCam = mrC.xz - mrB.xz;");
        append_line(fs_buf, &fs_len, "            float mrCamXZ = length(mrToCam);");
        append_line(fs_buf, &fs_len, "            if (mrFade > 0.0 && mrCamXZ > 0.01) {");
        append_line(fs_buf, &fs_len, "                vec2 mrFwd = mrToCam / mrCamXZ;");
        append_line(fs_buf, &fs_len, "                float mrNear = dot(mrP.xz - mrB.xz, mrFwd);");
        append_line(fs_buf, &fs_len, "                float mrFrontT = clamp((mrNear - (0.08 / mrViewS)) / (0.72 / mrViewS), 0.0, 1.0);");
        append_line(fs_buf, &fs_len, "                float mrInvT = 1.0 - mrFrontT;");
        append_line(fs_buf, &fs_len, "                float mrCutH = mrM * (1.45 + 20.0 * mrInvT * mrInvT);");
        append_line(fs_buf, &fs_len, "                if (mrH > mrCutH) mrFade = 0.0;");
        append_line(fs_buf, &fs_len, "                else if (mrH > mrCutH - mrM * 1.8) mrFade = min(mrFade, clamp((mrCutH - mrH) / (mrM * 1.8), 0.0, 1.0));");
        append_line(fs_buf, &fs_len, "            }");
        /* 2. Direct eye-to-Bond sightline window: dissolves arches, ceilings, and
         * walls directly blocking your view of Bond from any viewing angle. */
        append_line(fs_buf, &fs_len, "            vec3 mrBChest = mrB + vec3(0.0, mrM * 1.15, 0.0);");
        append_line(fs_buf, &fs_len, "            vec3 mrSeg = mrBChest - mrC;");
        append_line(fs_buf, &fs_len, "            float mrLen2 = dot(mrSeg, mrSeg);");
        append_line(fs_buf, &fs_len, "            if (mrFade > 0.0 && mrLen2 > 0.0001) {");
        append_line(fs_buf, &fs_len, "                float mrLen = sqrt(mrLen2);");
        append_line(fs_buf, &fs_len, "                float mrT = dot(mrP - mrC, mrSeg) / mrLen2;");
        append_line(fs_buf, &fs_len, "                float mrMargin = min(0.30, (mrM * 2.3) / mrLen);");
        append_line(fs_buf, &fs_len, "                if (mrT > 0.0 && mrT < (1.0 - mrMargin)) {");
        append_line(fs_buf, &fs_len, "                    float mrD = length((mrP - mrC) - mrSeg * mrT);");
        append_line(fs_buf, &fs_len, "                    float mrRad = mrM * (6.2 - 3.0 * mrT) * mrViewS;");
        append_line(fs_buf, &fs_len, "                    if (mrD < mrRad) mrFade = min(mrFade, clamp((mrD - mrRad * 0.45) / (mrRad * 0.55), 0.0, 1.0));");
        append_line(fs_buf, &fs_len, "                }");
        append_line(fs_buf, &fs_len, "            }");
        append_line(fs_buf, &fs_len, "            if (mrFade < 0.999) {");
        append_line(fs_buf, &fs_len, "                if (mrFade <= 0.001) discard;");
        append_line(fs_buf, &fs_len, "                vec2 mrBp = floor(mod(gl_FragCoord.xy, 4.0));");
        append_line(fs_buf, &fs_len, "                float mrB0 = mod(mrBp.x, 2.0); float mrB1 = mod(mrBp.y, 2.0);");
        append_line(fs_buf, &fs_len, "                float mrB2 = floor(mrBp.x * 0.5); float mrB3 = floor(mrBp.y * 0.5);");
        append_line(fs_buf, &fs_len, "                float mrBayer = ((mod(mrB0 + mrB1, 2.0) * 8.0 + mrB1 * 4.0 + mod(mrB2 + mrB3, 2.0) * 2.0 + mrB3) + 0.5) / 16.0;");
        append_line(fs_buf, &fs_len, "                if (mrFade < mrBayer) discard;");
        append_line(fs_buf, &fs_len, "            }");
        append_line(fs_buf, &fs_len, "        }");
        append_line(fs_buf, &fs_len, "    }");
    }
    if (!use_multiview) {
        append_line(fs_buf, &fs_len, "    if (uDioramaClip != 0) {");
        append_line(fs_buf, &fs_len, "        if (abs(vDioramaPos.x) > uDioramaBounds.x || abs(vDioramaPos.y) > uDioramaBounds.y || abs(vDioramaPos.z) > uDioramaBounds.z) discard;");
        append_line(fs_buf, &fs_len, "        if (uDioramaClip == 2 && uDioramaBounds.w > -1e5 && vDioramaPos.y > uDioramaBounds.w) discard;");
        append_line(fs_buf, &fs_len, "    }");
    }

    for (int i = 0; i < 2; i++) {
        if (cc_features.used_textures[i]) {
            bool s = cc_features.clamp[i][0], t = cc_features.clamp[i][1];

            fs_len += sprintf(fs_buf + fs_len,
                              "    vec2 texSize%d = vec2(textureSize(uTex%d, 0));\n", i, i);

            if (current_filter_mode == FILTER_THREE_POINT)
                fs_len += sprintf(fs_buf + fs_len, "    vec4 texVal%d = hookTexture2D(uTex%d, vTexCoord%d, texSize%d, three_point_filter%d);\n", i, i, i, i, i);
            else
                fs_len += sprintf(fs_buf + fs_len, "    vec4 texVal%d = hookTexture2D(uTex%d, vTexCoord%d, texSize%d);\n", i, i, i, i);
        }
    }

    if(cc_features.opt_reflect_diffuse && cc_features.used_textures[0] && cc_features.used_textures[1])
        append_line(fs_buf,&fs_len,"    texVal1.rgb *= texVal0.rgb;");
    append_line(fs_buf, &fs_len, cc_features.opt_alpha ? "    vec4 texel;" : "    vec3 texel;");
    for (int c = 0; c < (cc_features.opt_2cyc ? 2 : 1); c++) {
        append_str(fs_buf, &fs_len, "    texel = ");
        if (!cc_features.color_alpha_same[c] && cc_features.opt_alpha) {
            append_str(fs_buf, &fs_len, "vec4(");
            append_formula(fs_buf, &fs_len, cc_features.c[c], cc_features.do_single[c][0],
                           cc_features.do_multiply[c][0], cc_features.do_mix[c][0], false, false,
                           true);
            append_str(fs_buf, &fs_len, ", ");
            append_formula(fs_buf, &fs_len, cc_features.c[c], cc_features.do_single[c][1],
                           cc_features.do_multiply[c][1], cc_features.do_mix[c][1], true, true,
                           true);
            append_str(fs_buf, &fs_len, ")");
        }
        else {
            append_formula(fs_buf, &fs_len, cc_features.c[c], cc_features.do_single[c][0],
                           cc_features.do_multiply[c][0], cc_features.do_mix[c][0],
                           cc_features.opt_alpha, false,
                           cc_features.opt_alpha);
        }
        append_line(fs_buf, &fs_len, ";");

        if (c == 0) {
            append_line(fs_buf, &fs_len, "    texel = WRAP(texel, -1.01, 1.01);");
        }
    }

    append_line(fs_buf, &fs_len, "    texel = WRAP(texel, -0.51, 1.51);");
    append_line(fs_buf, &fs_len, "    texel = clamp(texel, 0.0, 1.0);");
    if (dlShader) {
        /*
         * Dynamic lights (#386, gevr_dlight.h): each light the room's mask lets in
         * brightens the surface by a smooth falloff to its radius, before fog. The
         * rooms carry no normals: the face's own, from the screen derivatives, dims
         * what faces away (a pillar's far side) without a hard terminator. Added in
         * proportion to the surface's colour, with a little white so a dark wall
         * still catches the flash, and the sum capped (GEVR_DL_PIXEL_CAP).
         */
        append_line(fs_buf, &fs_len, "    if (uDlMask != 0) {");
        append_line(fs_buf, &fs_len, "        vec3 dlP = vDlView;");
        append_line(fs_buf, &fs_len, "        vec3 dlN = cross(dFdx(dlP), dFdy(dlP));");
        append_line(fs_buf, &fs_len, "        float dlNN = dot(dlN, dlN);");
        append_line(fs_buf, &fs_len, "        dlN = dlNN > 1e-12 ? dlN * inversesqrt(dlNN) : vec3(0.0);");
        append_line(fs_buf, &fs_len, "        if (dot(dlN, dlP) > 0.0) dlN = -dlN;");
        append_line(fs_buf, &fs_len, "        vec3 dlSum = vec3(0.0);");
        append_line(fs_buf, &fs_len, "        for (int i = 0; i < 8; i++) {");
        append_line(fs_buf, &fs_len, "            if ((uDlMask & (1 << i)) == 0) continue;");
        append_line(fs_buf, &fs_len, "            vec3 d = (uDlPos[i].xyz - dlP) * uDlPos[i].w;");
        append_line(fs_buf, &fs_len, "            float dd = dot(d, d);");
        append_line(fs_buf, &fs_len, "            if (dd >= 1.0) continue;");
        append_line(fs_buf, &fs_len, "            float a = 1.0 - dd; a *= a;");
        append_line(fs_buf, &fs_len, "            float f = (dlNN > 1e-12 && dd > 1e-8) ? 0.4 + 0.6 * max(dot(dlN, d * inversesqrt(dd)), 0.0) : 1.0;");
        append_line(fs_buf, &fs_len, "            dlSum += uDlCol[i].rgb * (a * f);");
        append_line(fs_buf, &fs_len, "        }");
        append_line(fs_buf, &fs_len, "        dlSum = min(dlSum, vec3(1.2));");
        append_line(fs_buf, &fs_len, "        texel.rgb = min(texel.rgb + dlSum * (texel.rgb * 0.85 + 0.15), vec3(1.0));");
        append_line(fs_buf, &fs_len, "    }");
    }
    // TODO discard if alpha is 0?
    if (cc_features.opt_fog) {
        /*
         * SHADER_OPT_FOG_VERTEX: the factor came times its corner's w, and
         * over the w interpolated the same way it is carried linearly on the
         * screen, as the RDP carries shade alpha (DAB EMIT_SLOT_FOG_LINE).
         * Otherwise clamped here: Bean's line comes unclamped on the flat
         * screen (gfx_sp_vertex).
         */
        if (cc_features.opt_fog_vertex) {
            append_line(fs_buf, &fs_len, "    float fogA = clamp(vFog.a / max(vFogW, 0.0001), 0.0, 1.0);");
        } else {
            append_line(fs_buf, &fs_len, "    float fogA = clamp(vFog.a, 0.0, 1.0);");
        }
        if (cc_features.opt_alpha) {
            append_line(fs_buf, &fs_len,
                        "    texel = vec4(mix(texel.rgb, vFog.rgb, fogA), texel.a);");
        }
        else {
            append_line(fs_buf, &fs_len, "    texel = mix(texel, vFog.rgb, fogA);");
        }
    }

    if (edgeCoverage) {
        // A cutout (leaves, fences, grates) keeps alpha above 0.19. Plain MSAA only
        // smooths triangle edges, so under Anti-aliasing (uEdgeA2C, gevr_edge_coverage)
        // the edge in the texture becomes coverage: alpha sharpened to about a pixel
        // of its slope, half coverage at the cut, through alpha-to-coverage. Writing
        // gl_SampleMask instead dropped the whole draw on Quest 3's multiview MSAA.
        // A soft cut-out's solid core (GEVR_NODE_CORE, DAB G_ALPHA_CORE_EXT): three quarters
        // alpha and more, the rest blended over it by the list's fringe batch
        const char *cut = cc_features.opt_alpha_core ? "0.75" : "0.19";
        append_line(fs_buf, &fs_len, "    if (uEdgeA2C != 0) {");
        fs_len += sprintf(fs_buf + fs_len,
                    "        texel.a = clamp((texel.a - %s) / max(fwidth(texel.a), 0.0001) + 0.5, 0.0, 1.0);\n", cut);
        append_line(fs_buf, &fs_len, "        if (texel.a <= 0.0) discard;");
        fs_len += sprintf(fs_buf + fs_len, "    } else if (texel.a > %s) texel.a = 1.0; else discard;\n", cut);
    }

    if (cc_features.opt_alpha && cc_features.opt_noise) {
        append_line(fs_buf, &fs_len,
                    "    texel.a *= floor(clamp(random(vec3(floor(gl_FragCoord.xy * noise_scale), float(frame_count))) + "
                    "texel.a, 0.0, 1.0));");
    }

    if (cc_features.opt_grayscale) {
        append_line(fs_buf, &fs_len, "    float intensity = (texel.r + texel.g + texel.b) / 3.0;");
        append_line(fs_buf, &fs_len, "    vec3 new_texel = vGrayscaleColor.rgb * intensity;");
        append_line(fs_buf, &fs_len,
                    "    texel.rgb = mix(texel.rgb, new_texel, vGrayscaleColor.a);");
    }


    if (cc_features.opt_alpha) {
        if (cc_features.opt_alpha_threshold) {
            append_line(fs_buf, &fs_len, "    if (texel.a < 8.0 / 256.0) discard;");
        }
        if (cc_features.opt_invisible) {
            append_line(fs_buf, &fs_len, "    texel.a = 0.0;");
        }
        // Issue #71: the depth-only draw after a blended Z_UPD draw keeps
        // only the pixels that blending made opaque. Glass stays see-through.
        // uOpaqueDepthPass is the draw's fade (gevrFadeDepthAlpha, 255 none):
        // a prop fading at range keeps the pixels as solid as its fade lets them be.
        append_line(fs_buf, &fs_len, "    if (uOpaqueDepthPass != 0 && texel.a < float(uOpaqueDepthPass) * (0.99 / 255.0)) discard;");

        append_line(fs_buf, &fs_len, "    OUTPUT_COLOR = texel;");
    }
    else {
        append_line(fs_buf, &fs_len, "    OUTPUT_COLOR = vec4(texel, 1.0);");
    }
    if (use_multiview) {
        append_line(fs_buf, &fs_len, "    if (uZTint.a > 0.0) OUTPUT_COLOR = vec4(mix(OUTPUT_COLOR.rgb, uZTint.rgb, uZTint.a), OUTPUT_COLOR.a);");
        /* Smooth tabletop perimeter & bottom edge feather in Diorama mode (premultiplied
         * alpha into Quest passthrough so clipped roads/cliffs soften gently instead of
         * showing a razor-sharp geometric border). */
        append_line(fs_buf, &fs_len, "    if (vMrClipPos.x != 0.0 || vMrClipPos.y != 0.0 || vMrClipPos.z != 0.0) {");
        append_line(fs_buf, &fs_len, "        float mrEdge = max(abs(vMrClipPos.x), abs(vMrClipPos.z));");
        append_line(fs_buf, &fs_len, "        float mrEdgeFade = smoothstep(1.0, 0.91, mrEdge) * smoothstep(-1.0, -0.92, vMrClipPos.y);");
        append_line(fs_buf, &fs_len, "        OUTPUT_COLOR *= mrEdgeFade;");
        append_line(fs_buf, &fs_len, "    }");
    }
    if (envShader) {
        /* The house (docs/house-mixed-reality.md step 4): a real thing the headset measures in
         * front of this pixel (a person, a pet, a moved chair) clears it to passthrough.
         * gevr_envdepth.c gevrEnvDepthMetres, line for line; the pixel's own depth is
         * 1 / gl_FragCoord.w, the game's view units (w = -z). */
        append_line(fs_buf, &fs_len, "    if (uEnvOn != 0 && OUTPUT_COLOR.a > 0.0) {");
        append_line(fs_buf, &fs_len, "        int ev = vEnvView;");
        append_line(fs_buf, &fs_len, "        vec2 en = gl_FragCoord.xy * uEnvVp - 1.0;");
        append_line(fs_buf, &fs_len, "        vec3 ed = uEnvRot[ev] * vec3((en - uEnvEye[ev].xy) / uEnvEye[ev].zw, -1.0);");
        append_line(fs_buf, &fs_len, "        if (ed.z < -0.0001) {");
        append_line(fs_buf, &fs_len, "            vec2 et = ed.xy / -ed.z;");
        append_line(fs_buf, &fs_len, "            vec2 euv = et * uEnvUv[ev].xz + uEnvUv[ev].yw;");
        append_line(fs_buf, &fs_len, "            if (all(greaterThanEqual(euv, vec2(0.0))) && all(lessThanEqual(euv, vec2(1.0)))) {");
        /* the four texels around the ray, each hiding the pixel or not, weighed as a bilinear
         * filter would: the cut's edge fades over a texel instead of stepping */
        append_line(fs_buf, &fs_len, "                vec2 esz = vec2(textureSize(uEnvTex, 0).xy);");
        append_line(fs_buf, &fs_len, "                vec2 ef = euv * esz - 0.5;");
        append_line(fs_buf, &fs_len, "                vec2 eb = floor(ef);");
        append_line(fs_buf, &fs_len, "                vec2 ew = ef - eb;");
        append_line(fs_buf, &fs_len, "                vec3 erow = uEnvRot[ev][2];");
        append_line(fs_buf, &fs_len, "                float etz = dot(uEnvTrans[ev], erow);");
        append_line(fs_buf, &fs_len, "                float ez = dot(vec3(et, -1.0), erow);");
        append_line(fs_buf, &fs_len, "                float edepth = 1.0 / gl_FragCoord.w;");
        append_line(fs_buf, &fs_len, "                vec4 eh = vec4(0.0);");
        append_line(fs_buf, &fs_len, "                for (int k = 0; k < 4; k++) {");
        append_line(fs_buf, &fs_len, "                    vec2 tuv = clamp((eb + vec2(float(k & 1), float(k >> 1)) + 0.5) / esz, 0.0, 1.0);");
        append_line(fs_buf, &fs_len, "                    float es = texture(uEnvTex, vec3(tuv, float(ev))).r * 2.0 - 1.0;");
        append_line(fs_buf, &fs_len, "                    if (es >= 1.0) continue;");
        append_line(fs_buf, &fs_len, "                    float el = uEnvZ.y <= 0.0 ? 2.0 * uEnvZ.x / (1.0 - es)");
        append_line(fs_buf, &fs_len, "                                              : 2.0 * uEnvZ.x * uEnvZ.y / (uEnvZ.y + uEnvZ.x - es * (uEnvZ.y - uEnvZ.x));");
        append_line(fs_buf, &fs_len, "                    float epz = ez * el - etz;");   // (rot^T (pd - trans)).z
        append_line(fs_buf, &fs_len, "                    eh[k] = (epz < 0.0 && (uEnvZ.w - epz) * uEnvZ.z < edepth) ? 1.0 : 0.0;");
        append_line(fs_buf, &fs_len, "                }");
        append_line(fs_buf, &fs_len, "                float ehide = mix(mix(eh.x, eh.y, ew.x), mix(eh.z, eh.w, ew.x), ew.y);");
        append_line(fs_buf, &fs_len, "                OUTPUT_COLOR *= 1.0 - ehide;");   // premultiplied into passthrough: fades to the room
        /* a hole's mark (uEnvOn 2, gevrEnvDepthPortalRule): no colour, only the stencil, so
         * a hidden pixel must not be drawn at all */
        append_line(fs_buf, &fs_len, "                if (uEnvOn == 2 && ehide >= 0.5) discard;");
        append_line(fs_buf, &fs_len, "            }");
        append_line(fs_buf, &fs_len, "        }");
        append_line(fs_buf, &fs_len, "    }");
    }

    append_line(fs_buf, &fs_len, "}");

    vs_buf[vs_len] = '\0';
    fs_buf[fs_len] = '\0';

    const GLchar* sources[2] = { vs_buf, fs_buf };
    const GLint lengths[2] = { (GLint)vs_len, (GLint)fs_len };
    GLint success;

    GLuint vertex_shader = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(vertex_shader, 1, &sources[0], &lengths[0]);
    glCompileShader(vertex_shader);
    glGetShaderiv(vertex_shader, GL_COMPILE_STATUS, &success);
    if (!success) {
        GLint max_length = 1024;
        glGetShaderiv(vertex_shader, GL_INFO_LOG_LENGTH, &max_length);
        char error_log[1024];
        glGetShaderInfoLog(vertex_shader, max_length, &max_length, &error_log[0]);
        sysLogPrintf(LOG_ERROR, "Failed to compile this vertex shader (ID %llx, %x):\n%s",
                     shader_id0, shader_id1, vs_buf);
        if (s_buildMesh) {   // GoldenEye: the CPU draws what this mesh variant would have
            sysLogPrintf(LOG_ERROR, "%s", error_log);
            glDeleteShader(vertex_shader);
            return NULL;
        }
        sysFatalError("Vertex shader compilation failed:\n%s", error_log);
    }

    GLuint fragment_shader = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(fragment_shader, 1, &sources[1], &lengths[1]);
    glCompileShader(fragment_shader);
    glGetShaderiv(fragment_shader, GL_COMPILE_STATUS, &success);
    if (!success) {
        GLint max_length = 1024;
        glGetShaderiv(fragment_shader, GL_INFO_LOG_LENGTH, &max_length);
        char error_log[1024];
        glGetShaderInfoLog(fragment_shader, max_length, &max_length, &error_log[0]);
        sysLogPrintf(LOG_ERROR, "Failed to compile this fragment shader (ID %llx, %x):\n%s",
                     shader_id0, shader_id1, fs_buf);
        sysFatalError("Fragment shader compilation failed:\n%s", error_log);
    }

    GLuint shader_program = glCreateProgram();
    glAttachShader(shader_program, vertex_shader);
    glAttachShader(shader_program, fragment_shader);
    if (s_buildMesh) {   // one vertex array layout for every mesh variant (gevr_mesh_gpu)
        glBindAttribLocation(shader_program, 0, "aMeshPos");
        glBindAttribLocation(shader_program, 1, "aMeshST");
        glBindAttribLocation(shader_program, 2, "aMeshColor");
        glBindAttribLocation(shader_program, 3, "aSkinWeight");
        glBindAttribLocation(shader_program, 4, "aSkinBone");
        glBindAttribLocation(shader_program, 13, "aSkinTint");
        glBindAttribLocation(shader_program, 14, "aSkinUnlit");
        glBindAttribLocation(shader_program,15,"aWorldNormal");
        for (int i = 0; i < 4; i++) {
            char name[32];
            snprintf(name, sizeof(name), "aSkinP%d", i);
            glBindAttribLocation(shader_program, 5 + i, name);
            snprintf(name, sizeof(name), "aSkinN%d", i);
            glBindAttribLocation(shader_program, 9 + i, name);
        }
    }
    glLinkProgram(shader_program);
    glGetProgramiv(shader_program, GL_LINK_STATUS, &success);
    if (!success) {
        GLint max_length = 1024;
        glGetProgramiv(shader_program, GL_INFO_LOG_LENGTH, &max_length);
        char error_log[1024];
        glGetProgramInfoLog(shader_program, max_length < (GLint)sizeof(error_log) ? max_length : (GLint)sizeof(error_log) - 1, &max_length, error_log);
        sysLogPrintf(LOG_ERROR, "Shader link failed (ID %llx, %x): %s", shader_id0, shader_id1, error_log);
    }

    glDetachShader(shader_program, vertex_shader);
    glDetachShader(shader_program, fragment_shader);
    glDeleteShader(vertex_shader);
    glDeleteShader(fragment_shader);

    if (s_buildMesh) {
        GLint linked = 0;
        glGetProgramiv(shader_program, GL_LINK_STATUS, &linked);
        if (!linked) {
            sysLogPrintf(LOG_ERROR, "mesh: the static-mesh variant of %llx/%x did not link",
                         (unsigned long long)shader_id0, shader_id1);
            glDeleteProgram(shader_program);
            return NULL;
        }
    }

    size_t cnt = 0;

    struct ShaderProgram* prg = &(s_buildMesh ? (s_buildStatic ? static_program_pool : mesh_program_pool)
                                  : shader_program_pool)[make_pair(shader_id0, shader_id1)];
    prg->attrib_locations[cnt] = glGetAttribLocation(shader_program, "aVtxPos");
    prg->attrib_sizes[cnt] = 4;
    ++cnt;

    for (int i = 0; i < 2; i++) {
        if (cc_features.used_textures[i]) {
            char name[32];
            sprintf(name, "aTexCoord%d", i);
            prg->attrib_locations[cnt] = glGetAttribLocation(shader_program, name);
            prg->attrib_sizes[cnt] = 2;
            ++cnt;
        }
    }

    if (cc_features.opt_fog) {
        prg->attrib_locations[cnt] = glGetAttribLocation(shader_program, "aFog");
        prg->attrib_sizes[cnt] = 4;
        ++cnt;
    }

    if (cc_features.opt_grayscale) {
        prg->attrib_locations[cnt] = glGetAttribLocation(shader_program, "aGrayscaleColor");
        prg->attrib_sizes[cnt] = 4;
        ++cnt;
    }

    for (int i = 0; i < cc_features.num_inputs; i++) {
        char name[16];
        sprintf(name, "aInput%d", i + 1);
        prg->attrib_locations[cnt] = glGetAttribLocation(shader_program, name);
        prg->attrib_sizes[cnt] = cc_features.opt_alpha ? 4 : 3;
        ++cnt;
    }

    prg->opengl_program_id = shader_program;
    prg->num_inputs = cc_features.num_inputs;
    prg->used_textures[0] = cc_features.used_textures[0];
    prg->used_textures[1] = cc_features.used_textures[1];
    prg->num_floats = num_floats;
    prg->num_attribs = s_buildMesh ? 0 : cnt;   // a mesh's attributes are its vertex array's
    prg->shader_id0 = shader_id0;
    prg->shader_id1 = shader_id1;
    prg->opt_fog = cc_features.opt_fog;
    prg->opt_grayscale = cc_features.opt_grayscale;
    prg->is_mesh = s_buildMesh;
    prg->motion_cut = !cc_features.opt_alpha || !cc_features.used_textures[0] ? 0.0f
        : cc_features.opt_texture_edge ? (cc_features.opt_alpha_core ? 0.7501f : 0.1901f)
        : cc_features.opt_alpha_threshold ? 8.0f / 256.0f : 0.0f;
    prg->meshNormalTexLocation=s_buildMesh ? glGetUniformLocation(shader_program,"uNormalTex1") : -1;
    prg->meshWoundCountLocation=s_buildMesh ? glGetUniformLocation(shader_program,"uWoundCount") : -1;
    prg->meshWoundLocation=s_buildMesh ? glGetUniformLocation(shader_program,"uWound") : -1;
    prg->meshNormalAxisLocation=s_buildMesh ? glGetUniformLocation(shader_program,"uNormalAxis") : -1;
    prg->meshMPLocation = s_buildMesh ? glGetUniformLocation(shader_program, "uMeshMP") : -1;
    for (int i = 0; i < GFX_MESH_MAX_INPUTS; i++) {
        char name[32];
        if (i < 2) {
            snprintf(name, sizeof(name), "uMeshTex[%d]", i);
            prg->meshTexLocation[i] = s_buildMesh ? glGetUniformLocation(shader_program, name) : -1;
            snprintf(name, sizeof(name), "uMeshTexRotation[%d]", i);
            prg->meshTexRotationLocation[i] = s_buildMesh ? glGetUniformLocation(shader_program, name) : -1;
        }
        snprintf(name, sizeof(name), "uMeshInSel[%d]", i);
        prg->meshInSelLocation[i] = s_buildMesh ? glGetUniformLocation(shader_program, name) : -1;
        snprintf(name, sizeof(name), "uMeshInConst[%d]", i);
        prg->meshInConstLocation[i] = s_buildMesh ? glGetUniformLocation(shader_program, name) : -1;
    }

    if (s_buildMesh) {
        GLuint block = glGetUniformBlockIndex(shader_program, "SkinPalette");
        if (block != GL_INVALID_INDEX) glUniformBlockBinding(shader_program, block, 0);
    }
    prg->meshLitLocation = s_buildMesh ? glGetUniformLocation(shader_program, "uMeshLit") : -1;
    prg->meshTintLocation = s_buildMesh ? glGetUniformLocation(shader_program, "uMeshTinted") : -1;
    prg->meshAmbientLocation = s_buildMesh ? glGetUniformLocation(shader_program, "uMeshAmbient") : -1;
    prg->meshLightDirLocation = s_buildMesh ? glGetUniformLocation(shader_program, "uMeshLightDir[0]") : -1;
    prg->meshLightColorLocation = s_buildMesh ? glGetUniformLocation(shader_program, "uMeshLightColor[0]") : -1;
    prg->meshNumLightsLocation = s_buildMesh ? glGetUniformLocation(shader_program, "uMeshNumLights") : -1;
    prg->meshFogLocation = s_buildMesh ? glGetUniformLocation(shader_program, "uMeshFog") : -1;
    prg->meshFogParamsLocation = s_buildMesh ? glGetUniformLocation(shader_program, "uMeshFogParams") : -1;
    prg->meshFogEyeLocation = s_buildMesh ? glGetUniformLocation(shader_program, "uMeshFogEye") : -1;
    prg->meshValidLocation = s_buildMesh ? glGetUniformLocation(shader_program, "uSkinValid") : -1;
    glUseProgram(shader_program);

    if (cc_features.used_textures[0]) {
        GLint sampler_location = glGetUniformLocation(shader_program, "uTex0");
        glUniform1i(sampler_location, 0);
    }
    if (cc_features.used_textures[1]) {
        GLint sampler_location = glGetUniformLocation(shader_program, "uTex1");
        glUniform1i(sampler_location, 1);
    }
    {   // the house's room depth: its own unit (a sampler left on 0 would clash with uTex0's type)
        GLint envTex = glGetUniformLocation(shader_program, "uEnvTex");
        if (envTex >= 0) glUniform1i(envTex, GEVR_ENV_TEX_UNIT);
    }

    prg->frame_count_location = glGetUniformLocation(shader_program, "frame_count");
    prg->noise_scale_location = glGetUniformLocation(shader_program, "noise_scale");
    prg->opaque_depth_pass_location = cc_features.opt_alpha
            ? glGetUniformLocation(shader_program, "uOpaqueDepthPass") : -1;
    prg->edge_a2c_location = edgeCoverage ? glGetUniformLocation(shader_program, "uEdgeA2C") : -1;
    prg->edge_samples = 1;
    prg->edge_a2c_set = 0;   // a new program's uniforms are 0
    prg->three_point_filter_locations[0] = glGetUniformLocation(shader_program,
                                                                "three_point_filter0");
    prg->three_point_filter_locations[1] = glGetUniformLocation(shader_program,
                                                                "three_point_filter1");

    // VR...
    prg->vrFlatLocation = -1;
    prg->reprojLocation = prg->reprojVPLocation = -1;
    // The VR-only uniforms: none (-1) without the two-view shaders that declare
    // them. Left at the pool's zeroed 0 they all pointed at the uniform in
    // location 0, and every draw of a single-view game (the flat game, the
    // phone APK) failed on GL_INVALID_OPERATION and drew nothing.
    prg->zTintLocation = prg->reprojLocation = prg->reprojVPLocation = -1;
    prg->mrClipOnLocation = prg->mrClipMatLocation = prg->mrOccCamLocation = prg->mrOccBondLocation = prg->mrRoofHeightLocation = -1;
    prg->eyeOffsetLeftLocation = prg->eyeOffsetRightLocation = prg->isMenuLocation = -1;
    prg->worldScaleLocation = prg->IsTitleLegal = prg->TanHalfFovRight = prg->TanHalfFovLeft = -1;
    prg->vrFlatLocation = prg->decalBiasLocation = -1;
    prg->dioramaClipLocation = prg->dioramaMatLocation = prg->dioramaBoundsLocation = -1;
    // the scope pass's (and a pack optic's), declared in every shader
    prg->scopeLocation = glGetUniformLocation(shader_program, "uScope");
    prg->scopeVPLocation = glGetUniformLocation(shader_program, "uScopeVP");
    prg->scopeHeadPLocation = glGetUniformLocation(shader_program, "uHeadP");
    if (use_multiview) {
        prg->zTintLocation = glGetUniformLocation(shader_program, "uZTint");
        prg->mrClipOnLocation = glGetUniformLocation(shader_program, "uMrClipOn");
        prg->mrClipMatLocation = glGetUniformLocation(shader_program, "uMrClipMat");
        prg->mrOccCamLocation = glGetUniformLocation(shader_program, "uMrOccCam");
        prg->mrOccBondLocation = glGetUniformLocation(shader_program, "uMrOccBond");
        prg->mrRoofHeightLocation = glGetUniformLocation(shader_program, "uMrRoofHeight");
        prg->reprojLocation = glGetUniformLocation(shader_program, "uReproj");
        prg->reprojVPLocation = glGetUniformLocation(shader_program, "uReprojVP");
        prg->dioramaClipLocation = glGetUniformLocation(shader_program, "uDioramaClip");
        prg->dioramaMatLocation = glGetUniformLocation(shader_program, "uDioramaMat");
        prg->dioramaBoundsLocation = glGetUniformLocation(shader_program, "uDioramaBounds");
        prg->eyeOffsetLeftLocation = glGetUniformLocation(shader_program, "uEyeOffsetLeft");
        prg->eyeOffsetRightLocation = glGetUniformLocation(shader_program, "uEyeOffsetRight");
        prg->isMenuLocation = glGetUniformLocation(shader_program, "uIsMenu");
        prg->worldScaleLocation = glGetUniformLocation(shader_program, "uWorldScale");
        prg->IsTitleLegal = glGetUniformLocation(shader_program, "uIsTitleLegal");
        prg->TanHalfFovRight = glGetUniformLocation(shader_program, "uTanHalfFovRight");
        prg->TanHalfFovLeft = glGetUniformLocation(shader_program, "uTanHalfFovLeft");
        prg->vrFlatLocation = glGetUniformLocation(shader_program, "uVrFlat");
        prg->decalBiasLocation = glGetUniformLocation(shader_program, "uDecalBias");

    } else {
        prg->decalBiasLocation = glGetUniformLocation(shader_program, "uDecalBias");   /* the flat band (#269) */
        // a flat game's redraw (gfx_flat_redraw_frame)
        prg->reprojLocation = glGetUniformLocation(shader_program, "uReproj");
        prg->reprojVPLocation = glGetUniformLocation(shader_program, "uReprojVP");
        prg->dioramaClipLocation = glGetUniformLocation(shader_program, "uDioramaClip");
        prg->dioramaMatLocation = glGetUniformLocation(shader_program, "uDioramaMat");
        prg->dioramaBoundsLocation = glGetUniformLocation(shader_program, "uDioramaBounds");
    }

    // Dynamic lights (#386): none set yet (a new program's uniforms are 0: no mask)
    prg->dlMaskLocation = glGetUniformLocation(shader_program, "uDlMask");
    prg->dlPosLocation = glGetUniformLocation(shader_program, "uDlPos");
    prg->dlColLocation = glGetUniformLocation(shader_program, "uDlCol");
    prg->dlHeadPLocation = glGetUniformLocation(shader_program, "uDlHeadP");
    prg->dlGen = 0;
    prg->dlMaskSet = 0;
    // the house's room depth (gevr_env_apply): off until a house frame
    prg->envOnLocation = glGetUniformLocation(shader_program, "uEnvOn");
    prg->envRotLocation = glGetUniformLocation(shader_program, "uEnvRot");
    prg->envTransLocation = glGetUniformLocation(shader_program, "uEnvTrans");
    prg->envUvLocation = glGetUniformLocation(shader_program, "uEnvUv");
    prg->envZLocation = glGetUniformLocation(shader_program, "uEnvZ");
    prg->envEyeLocation = glGetUniformLocation(shader_program, "uEnvEye");
    prg->envVpLocation = glGetUniformLocation(shader_program, "uEnvVp");
    prg->envGen = 0;
    prg->envOnSet = 0;
    prg->envMargin = 0.0f;

    gfx_opengl_load_shader(prg);
    if (prg->dlHeadPLocation >= 0) glUniform2f(prg->dlHeadPLocation, 1.0f, 1.0f);   // no division by 0 unlit

    return prg;
}

static struct ShaderProgram* gfx_opengl_lookup_shader(uint64_t shader_id0, uint32_t shader_id1) {
    auto it = shader_program_pool.find(make_pair(shader_id0, shader_id1));
    return it == shader_program_pool.end() ? nullptr : &it->second;
}

static void gfx_opengl_shader_get_info(struct ShaderProgram* prg, uint8_t* num_inputs, bool used_textures[2]) {
    *num_inputs = prg->num_inputs;
    used_textures[0] = prg->used_textures[0];
    used_textures[1] = prg->used_textures[1];
}

static void gfx_opengl_clear_shaders(void) {
    gevr_mesh_settle();
    glUseProgram(0);
    for (auto& pair : shader_program_pool) {
        glDeleteProgram(pair.second.opengl_program_id);
    }
    shader_program_pool.clear();
    for (auto& pair : mesh_program_pool) {
        if (pair.second.opengl_program_id != 0) {
            glDeleteProgram(pair.second.opengl_program_id);
        }
    }
    mesh_program_pool.clear();
    for (auto& pair : static_program_pool) {
        if (pair.second.opengl_program_id != 0) {
            glDeleteProgram(pair.second.opengl_program_id);
        }
    }
    static_program_pool.clear();
    s_meshUniforms.clear();
    s_meshDrawUniforms.clear();

}

static GLuint gfx_opengl_new_texture(void) {
    GLuint ret;
    glGenTextures(1, &ret);
    return ret;
}

static void gfx_opengl_delete_texture(uint32_t texID) {
    gevr_mesh_settle();
    glDeleteTextures(1, &texID);
}

/*
 * Issue #25: textures from a texture pack (gevr_texpack.cpp) carry mipmaps and
 * always filter trilinearly, whatever the N64 asked for: hi-res detail
 * minified without them shimmers in VR. Tracked per GL texture name, since
 * the texture cache reuses names for native uploads.
 */
// Per GL name: 0 a native texture, else a pack/Bean one, holding the
// anisotropy it was last given (the setting can change while it lives).
static std::vector<uint8_t> s_texIsHd;
static GLuint s_boundTex[2];
static int s_activeTexUnit;
static GLfloat s_maxAniso = -1.0f;
extern "C" int VrTextureAniso;   // vr_settings_defaults.c: the Anisotropic filtering row, 0 Auto, 1 off .. 16
extern "C" int gevrAutoAniso(void);   // gevr_settings.c: Auto's, this headset's (Quest 3 and a desktop 16x)

static bool gevr_tex_is_hd(GLuint id) {
    return id < s_texIsHd.size() && s_texIsHd[id];
}

static void gevr_tex_mark_hd(GLuint id, uint8_t aniso) {
    if (id >= s_texIsHd.size()) {
        if (!aniso) return;
        s_texIsHd.resize(id + 256, 0);
    }
    s_texIsHd[id] = aniso;
}

// The setting, 1..16: what a pack/Bean texture is marked with. Auto (0, the default)
// is this headset's: 16x on Quest 3 and a desktop (1-5 points of Quest 3's GPU,
// 2026-11-23), 4x on Quest 2 and Pro, 2x elsewhere (4x cost the pack's big textures
// GPU time on Quest's outdoor levels, #52).
static uint8_t gevr_hd_aniso_wanted(void) {
    const int a = VrTextureAniso > 0 ? VrTextureAniso : gevrAutoAniso();
    return (uint8_t)(a < 1 ? 1 : a > 16 ? 16 : a);
}

// Gives the bound pack/Bean texture the setting's anisotropy, held to the driver's maximum.
static void gevr_hd_apply_aniso(GLuint id, uint8_t wanted) {
    if (s_maxAniso > 1.0f) {
        const GLfloat level = (GLfloat)wanted < s_maxAniso ? (GLfloat)wanted : s_maxAniso;
        glTexParameterf(GL_TEXTURE_2D, 0x84FE /* GL_TEXTURE_MAX_ANISOTROPY_EXT */, level);
    }
    gevr_tex_mark_hd(id, wanted);
}

static void gfx_opengl_select_texture(int tile, GLuint texture_id, bool linear_filter) {
    s_boundTex[tile] = texture_id;
    s_activeTexUnit = tile;

    glActiveTexture(GL_TEXTURE0 + tile);
    glBindTexture(GL_TEXTURE_2D, texture_id);

    // a changed Anisotropic filtering row reaches pack/Bean textures already
    // cached as each is next bound (the cache's hits come through here)
    if (gevr_tex_is_hd(texture_id)) {
        const uint8_t wanted = gevr_hd_aniso_wanted();
        if (s_texIsHd[texture_id] != wanted) gevr_hd_apply_aniso(texture_id, wanted);
    }

    // the console's three-point filter (Texture filtering's N64 accurate) is for the
    // cartridge's pictures: an HD pack or Bean one keeps its mipmapped filtering
    current_textures_linear_filter[tile] = linear_filter && !gevr_tex_is_hd(texture_id);
}

static void gfx_opengl_upload_texture(const uint8_t* rgba32_buf, uint32_t width, uint32_t height) {
    GevrCpuSection timing(GEVR_TIME_TEXTURE_UPLOAD);
    gevrFrameTimingCounters(0,0,0,(uint64_t)width*height*4,0,0);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba32_buf);
    // a name that held a pack image keeps its old mip levels: sample level 0 only
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
    if (gevr_tex_is_hd(s_boundTex[s_activeTexUnit]) && s_maxAniso > 1.0f) {
        // ... and its anisotropy, which a native texture doesn't need (issue #52)
        glTexParameterf(GL_TEXTURE_2D, 0x84FE /* GL_TEXTURE_MAX_ANISOTROPY_EXT */, 1.0f);
    }
    gevr_tex_mark_hd(s_boundTex[s_activeTexUnit], 0);
}

static void gfx_opengl_upload_texture_hd(const uint8_t* rgba32_buf, uint32_t width, uint32_t height) {
    GevrCpuSection timing(GEVR_TIME_TEXTURE_UPLOAD);
    gevrFrameTimingCounters(0,0,0,(uint64_t)width*height*4,0,0);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba32_buf);
    // before generating: the cache reuses names, and a native upload left this
    // one at MAX_LEVEL 0 - glGenerateMipmap stops there, and raising it after
    // left the texture incomplete (sampled as opaque black: blocks for text)
    GLint levels = 0;
    for (uint32_t d = width > height ? width : height; d > 1; d >>= 1) levels++;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, 0);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, levels);
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    if (s_maxAniso < 0.0f) {
        // GL_EXT_texture_filter_anisotropic, which Quest has; an error means it's absent
        s_maxAniso = 0.0f;
        while (glGetError() != GL_NO_ERROR) {
        }
        glGetFloatv(0x84FF /* GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT */, &s_maxAniso);
        if (glGetError() != GL_NO_ERROR) s_maxAniso = 0.0f;
    }
    // the Anisotropic filtering row: 2x by default, as 4x cost the pack's big
    // textures a lot of GPU time on outdoor levels (issue #52)
    gevr_hd_apply_aniso(s_boundTex[s_activeTexUnit], gevr_hd_aniso_wanted());
    // ... and not the three-point filter, bound before it was known to be one (select_texture)
    current_textures_linear_filter[s_activeTexUnit] = false;
}

static uint32_t gfx_cm_to_opengl(uint32_t val) {
    switch (val) {
        case G_TX_NOMIRROR | G_TX_CLAMP:
            return GL_CLAMP_TO_EDGE;
        case G_TX_MIRROR | G_TX_WRAP:
            return GL_MIRRORED_REPEAT;
        case G_TX_MIRROR | G_TX_CLAMP:
            return gl_mirror_clamp;
        case G_TX_NOMIRROR | G_TX_WRAP:
            return GL_REPEAT;
    }
    return 0;
}

static void gfx_opengl_set_sampler_parameters(int tile, bool linear_filter, uint32_t cms, uint32_t cmt) {
    const GLint filter = linear_filter && (current_filter_mode == FILTER_LINEAR) ? GL_LINEAR : GL_NEAREST;
    glActiveTexture(GL_TEXTURE0 + tile);
    s_activeTexUnit = tile;
    if (gevr_tex_is_hd(s_boundTex[tile])) {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    } else {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    }
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, gfx_cm_to_opengl(cms));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, gfx_cm_to_opengl(cmt));
}

// GoldenEye: the two-pass decal band below, on since HANDOFF 90. It was off
// from 0.1.0 because every tuning cut or popped decals: the band's view-space
// distance was scaled by P[3][2] of a matrix that has the camera folded in
// (gfx_pc.cpp gfx_decal_proj_z), the wrong sign and ~27x too large. With the
// real depth term, 3 view units held the Dam's stripes and bullet holes on the
// headset (files/gevr_decal.txt still overrides for testing).
#define GEVR_DECAL_BAND 1

static void gfx_opengl_set_depth_mode(bool depth_test, bool depth_update, bool depth_compare, bool depth_source_prim, uint16_t zmode) {
    s_depthZmode = zmode;   /* with its GEVR_ZMODE_PULL level, so a recorded draw keeps it */
    const int pull = (zmode & GEVR_ZMODE_PULL_MASK) >> GEVR_ZMODE_PULL_SHIFT;
    s_painter = (zmode & GEVR_ZMODE_PAINTER) != 0 && depth_test && depth_update && depth_compare;
    zmode &= ZMODE_DEC;
    // issue #72 test switch (gevr_zdebug.txt): the class of what follows, and mode 2's forced compare
    s_zDebugClass = !depth_test ? 0 : !depth_compare ? 1 : zmode == ZMODE_DEC ? 2 : zmode == ZMODE_XLU ? 3 : !depth_update ? 4 : 5;
    if (gevrZDebugMode == 2 && depth_test && !depth_compare) {
        depth_compare = true;
    }
    s_depthArgs[0] = depth_test;
    s_depthArgs[1] = depth_update;
    s_depthArgs[2] = depth_compare;
    s_depthArgs[3] = depth_source_prim;
    // The custom XLU + Z_UPD mode asks for a second, depth-only draw of
    // fully opaque fragments. The color draw keeps ordinary XLU blending.
    s_opaqueDepthWrite = depth_test && depth_compare && depth_update && zmode == ZMODE_XLU;
    s_isDecal = depth_test && depth_compare && zmode == ZMODE_DEC;
    s_decalZ = ((GEVR_DECAL_BAND && (s_decalMode == 0 || s_decalMode == 4)) || s_decalMode == 3) && s_isDecal;
    if (depth_test) {
        glEnable(GL_DEPTH_TEST);
        /* a painter's draw writes its depth in a pass of its own (gevr_issue_draw) */
        glDepthMask(depth_update && !s_opaqueDepthWrite && !s_painter ? GL_TRUE : GL_FALSE);
        current_depth_mask = depth_update && !s_opaqueDepthWrite && !s_painter;

        if (depth_compare) {
            switch (zmode) {
                case ZMODE_INTER:
                    glDepthFunc(GL_LEQUAL);
                    glDisable(GL_POLYGON_OFFSET_FILL);
                    glPolygonOffset(0, 0);
                    break;

                case ZMODE_OPA:
                case ZMODE_XLU:
                    if (s_painter) {
                        /* GEVR_ZMODE_PAINTER: no offset; a tie with the push's depth passes */
                        glDepthFunc(GL_LEQUAL);
                        glDisable(GL_POLYGON_OFFSET_FILL);
                        glPolygonOffset(0, 0);
                        break;
                    }
                    if (pull) {
                        /* GEVR_ZMODE_PULL: a held model's lists in painter's
                         * order, each level a slope and two depth steps further.
                         * Steps alone held faces seen straight on, but the grip's
                         * pattern fought its grey at an angle, where a tie's error
                         * grows with the slope (user, 2026-11-19) */
                        glDepthFunc(GL_LEQUAL);
                        glEnable(GL_POLYGON_OFFSET_FILL);
                        glPolygonOffset(-(float)pull, -2.0f * (float)pull);
                        break;
                    }
                    if (depth_source_prim) {
                        glDepthFunc(GL_LEQUAL);
                    }
                    else {
                        glDepthFunc(GL_LESS);
                    }
                    glDisable(GL_POLYGON_OFFSET_FILL);
                    glPolygonOffset(0, 0);
                    break;

                case ZMODE_DEC:
                    glDepthFunc(GL_LEQUAL);
                    glEnable(GL_POLYGON_OFFSET_FILL);
                    if (s_decalMode == 1) {
                        glPolygonOffset(s_decalA, s_decalB);
                    } else {
                        glPolygonOffset(-2, -2);
                    }
                    break;
            }
        }
        else {
            glDepthFunc(GL_ALWAYS);
            glDisable(GL_POLYGON_OFFSET_FILL);
            glPolygonOffset(0, 0);
        }
    }
    else {
        glDisable(GL_DEPTH_TEST);
    }
}

static void gfx_opengl_set_depth_range(float znear, float zfar) {
    if (glDepthRangef) {
        glDepthRangef(znear, zfar);
    }
    else {
        glDepthRange(znear, zfar);
    }
}

static void gfx_opengl_set_viewport(int x, int y, int width, int height) {
    if (width < 0) width = 0;
    if (height < 0) height = 0;
    s_curViewport[0] = x; s_curViewport[1] = y; s_curViewport[2] = width; s_curViewport[3] = height;
    glViewport(x, y, width, height);
}

static void gfx_opengl_set_scissor(int x, int y, int width, int height) {
    if (width < 0) width = 0;
    if (height < 0) height = 0;
    s_curScissor[0] = x; s_curScissor[1] = y; s_curScissor[2] = width; s_curScissor[3] = height;
    glScissor(x, y, width, height);
}

static void gfx_opengl_set_use_alpha(bool use_alpha, bool modulate) { // VR
    s_alphaArgs[0] = use_alpha;
    s_alphaArgs[1] = modulate;
    if (use_alpha) glEnable(GL_BLEND);
    else glDisable(GL_BLEND);

    if (modulate) {
        glBlendFuncSeparate(GL_DST_COLOR, GL_ZERO, GL_DST_COLOR, GL_ZERO);
    } else {
        // RGB: standard straight-alpha blending
        // Alpha: correct destination alpha accumulation (no src_alpha squared)
        glBlendFuncSeparate(
                GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA,   // RGB
                GL_ONE,       GL_ONE_MINUS_SRC_ALPHA);  // Alpha
    }
}




// ============================================================================
// VR - the sniper scope (issue #40)
// ============================================================================
/*
 * bondview2.c gevrScopeBegin puts a camera on the sniper's shot line and
 * lvlRender tags the world's draws (VR_SCOPE_REC_*). Each is kept here as it
 * is drawn - its program, its range of the frame's vertex ring, its textures,
 * depth and blend modes - and drawn a second time after the eye pass, into a
 * small target through the scope's camera (the vertex shader's uScope branch).
 * The ring's segment is not written again until two frames later, so the
 * vertices are still there. Draws the scope's narrow view misses are dropped
 * as they are kept. vr_openxr.cpp shows the target as the lens.
 */
#include "gevr_scope.h"   // bondview2.c: one scope per hand (GUNRIGHT 0, GUNLEFT 1)

struct GevrScopeDraw {
    struct ShaderProgram* prg;
    GLint first;
    GLsizei count;
    bool lineMode;
    GLuint tex[2];
    bool linear[2];
    bool depth[4];
    uint16_t zmode;
    bool alpha[2];
    bool decalDepth;
    float decalPull;
    float painterReach;   // GEVR_ZMODE_PAINTER's push (s_painterReach)
    uint8_t faded;  // 255 minus gevrFadeDepthAlpha: 0 a draw that does not fade
    uint32_t mesh; // 1 + scope mesh record, zero for the vertex ring
    uint32_t volumetric; // 1 + s_scopeVolBatches entry, zero for regular draws
    uint8_t mask;   // which scopes see it: bit (1 << hand)
    uint8_t portal; // a house breach's stencil mode (s_portalMode, GEVR_PORTAL_*)
    uint8_t dlMask; // dynamic lights (#386): the room's mask, its set (gevrDlightGetSet) and that set's gen
    int8_t dlSet;
    uint32_t dlGen;
};

#define GEVR_SCOPE_RES 512
static std::vector<GevrScopeDraw> s_scopeDraws;
struct GevrScopeMesh { GLuint vao; GfxMeshDrawParams params; };
static std::vector<GevrScopeMesh> s_scopeMeshes;
struct GevrVolRecordedBatch {
    GevrVolumetricBatch meta;
    std::vector<GevrVolumetricPuff> puffs;
};
static std::vector<GevrVolRecordedBatch> s_scopeVolBatches;
static std::vector<GevrVolRecordedBatch> s_eyeVolBatches;
static void gevr_vol_draw_recorded(const GevrVolRecordedBatch* batch, const float delta[16],
                                   const float proj[16], bool applyStereo, bool depthSquash,
                                   const float* eyeBase, bool flipProjY, bool flipCullY);
static void gevr_mesh_uniforms(const ShaderProgram*, const GfxMeshDrawParams*, bool* = NULL);
static void gevr_mesh_clip(bool);
static void gevr_mesh_cull(int);
// Owned by one scope/eye pass. External renderers never inherit this cache.
struct GevrReplayBindings {
    GLuint vao = 0;
    GLuint ring = 0;   // the ring draws' buffer (gevr_ring_replay_vbo), 0 opengl_vbo
    GLuint attribs = 0;
    int cull = 0;
    bool haveVao = false, mesh = false, haveCull = false, paletteBound = false;
};
static void gevr_replay_vao(GevrReplayBindings&, GLuint, bool);
static void gevr_replay_mesh(GevrReplayBindings&, const ShaderProgram*, const GfxMeshDrawParams*, int);
static bool s_scopeRec;
static bool s_scopeTaken[2], s_scopeDrawn[2];   // per hand: recording this frame / image ready
static uint8_t s_scopeOnlyMask;   // VR_SCOPE_ONLY: kept for that scope alone, not drawn to the eyes
static bool s_scopeSkip;          // VR_SCOPE_SKIP: drawn to the eyes, not kept for the scopes
static float s_scopeVP[2][16], s_scopeHeadP[2][2];
static GLuint s_scopeFbo[2], s_scopeTex[2], s_scopeDepth[2];
static GLuint s_scopeMvTex[2], s_scopeMvDepth[2], s_scopeReadFbo[2], s_scopeDrawFbo[2];
static bool s_scopeMultiview[2];
/* gevr_modoptic_render.inc.h: the slot a pack optic's lens took this frame
 * (its camera is set as the lens is drawn), and whether it set one */
static int s_opticScopeSlot = -1;
static bool s_opticScopeReady;

static bool gevr_scope_any_taken(void)
{
    return s_scopeTaken[0] || s_scopeTaken[1];
}

void gfx_vr_scope_record(bool on, bool invert_y)
{
    gevr_mesh_settle();
    s_scopeRec = false;
    s_scopeSkip = false;
    if (!on) {
        return;
    }
    s_scopeDraws.clear();
    s_scopeMeshes.clear();
    s_scopeVolBatches.clear();
    s_scopeTaken[0] = s_scopeTaken[1] = false;
    s_opticScopeSlot = -1;
    s_opticScopeReady = false;
    // needs the mapped ring: without it every draw overwrites the last one's vertices
    if (!gevrScopeOn || s_pmPtr == NULL || gVrFlatPass) {
        return;
    }
    for (int h = 0; h < 2; h++) {
        const GevrScopeState& st = gevrScope[h];
        if (!(gevrScopeOn & (1 << h)) || fabsf(st.headP[0]) < 1e-6f || fabsf(st.headP[1]) < 1e-6f) {
            continue;
        }
        memcpy(s_scopeVP[h], st.vp, sizeof(s_scopeVP[h]));
        s_scopeHeadP[h][0] = st.headP[0];
        s_scopeHeadP[h][1] = invert_y ? -st.headP[1] : st.headP[1];
        s_scopeTaken[h] = true;
    }
    s_scopeRec = gevr_scope_any_taken();
}

// gfx_pc.cpp GEVR_OPTIC_SCOPE_RECORD (lv.c): the game's scopes as usual, and a
// free slot kept for a pack optic's lens, flat or in VR; its camera is only
// known when the lens is drawn, so the slot keeps every draw of the world
void gfx_mod_optic_scope_record(const float* projection, bool invert_y)
{
    gfx_vr_scope_record(true, invert_y);
    if (!s_pmPtr || fabsf(projection[0]) < 1e-6f || fabsf(projection[5]) < 1e-6f) return;
    const int slot = s_scopeTaken[0] ? 1 : 0;
    if (s_scopeTaken[slot]) return;
    s_opticScopeSlot = slot;
    s_scopeTaken[slot] = s_scopeRec = true;
    s_scopeHeadP[slot][0] = projection[0];
    s_scopeHeadP[slot][1] = invert_y ? -projection[5] : projection[5];
}

// Whether any of a batch can show through a hand's scope: not when all its
// vertices lie outside one side of the scope's view (each side is a plane in
// clip space, so this holds for the whole triangle), or all behind it.
static bool gevr_scope_sees(int hand, const float* v, size_t len, size_t tris)
{
    if (hand == s_opticScopeSlot) return true;
    const size_t n = 3 * tris;
    if (n == 0) {
        return false;
    }
    const size_t stride = len / n;
    const float* M = s_scopeVP[hand];
    const float ix = 1.0f / s_scopeHeadP[hand][0], iy = 1.0f / s_scopeHeadP[hand][1];
    unsigned all = 0x1f;
    for (size_t i = 0; i < n; i++, v += stride) {
        const float cx = v[0] * ix, cy = v[1] * iy, cz = -v[3];
        const float x = M[0] * cx + M[4] * cy + M[8] * cz + M[12];
        const float y = M[1] * cx + M[5] * cy + M[9] * cz + M[13];
        const float w = M[3] * cx + M[7] * cy + M[11] * cz + M[15];
        unsigned out = 0;
        if (x < -w) out |= 1;
        if (x > w) out |= 2;
        if (y < -w) out |= 4;
        if (y > w) out |= 8;
        if (w <= 0.0f) out |= 16;
        all &= out;
        if (all == 0) {
            return true;
        }
    }
    return false;
}

static uint8_t gevr_scope_mesh_mask(const float* mp, const float* lo, const float* hi)
{
    uint8_t mask = 0;
    for (int h = 0; h < 2; h++) {
        if (!s_scopeTaken[h]) continue;
        if (h == s_opticScopeSlot) {
            mask |= 1 << h;
            continue;
        }
        float scopeMP[16];
        const float* vp = s_scopeVP[h];
        for (int c = 0; c < 4; c++) {
            const float view[4] = {mp[c*4] / s_scopeHeadP[h][0], mp[c*4+1] / s_scopeHeadP[h][1],
                                   -mp[c*4+3], c == 3 ? 1.0f : 0.0f};
            for (int r = 0; r < 4; r++)
                scopeMP[c*4+r] = vp[r]*view[0] + vp[4+r]*view[1] + vp[8+r]*view[2] + vp[12+r]*view[3];
        }
        if (gevrMeshBoundsVisible(lo, hi, scopeMP, 0, 0, 0, 0)) mask |= 1 << h;
    }
    return mask;
}

static bool gfx_opengl_scope_sees_mesh(const float* mp, const float* lo, const float* hi)
{
    return s_scopeRec && gevr_scope_mesh_mask(mp, lo, hi) != 0;
}

// gunfire.c gunDrawSight: a hand's sight drawn for its scope alone, after the world (-1 ends)
void gfx_vr_scope_only(int hand)
{
    gevr_mesh_settle();
    s_scopeOnlyMask = (hand == 0 || hand == 1) && s_scopeTaken[hand] ? (uint8_t)(1 << hand) : 0;
}

// gevr_house_setup.c: over passthrough a house round's walls are see-through for the eyes
// (the real room shows) and drawn plain for the scopes alone (owner, 2026-12-09: the scope
// was "just all black" where the room is); these draws are the eyes' only
void gfx_vr_scope_skip(bool on)
{
    gevr_mesh_settle();
    s_scopeSkip = on;
}

static GevrScopeDraw gevr_scope_draw_state(uint8_t mask, GLint first, GLsizei count)
{
    GevrScopeDraw d = {};
    d.mask = mask;
    d.prg = s_curPrg;
    d.first = first;
    d.count = count;
    d.lineMode = get_debug_VisCVG_flag() != 0;
    for (int t = 0; t < 2; t++) {
        d.tex[t] = s_boundTex[t];
        d.linear[t] = current_textures_linear_filter[t];
    }
    memcpy(d.depth, s_depthArgs, sizeof(d.depth));
    d.zmode = s_depthZmode;
    d.alpha[0] = s_alphaArgs[0];
    d.alpha[1] = s_alphaArgs[1];
    d.decalDepth = gevr_decal_writes_depth();
    d.decalPull = s_drawDecalPull;
    d.painterReach = s_painterReach;
    d.portal = s_portalMode;
    d.faded = (uint8_t)(255 - gevrFadeDepthAlpha);
    d.dlGen = gevr_dl_live_gen();
    d.dlMask = d.dlGen ? gevrDlMask : 0;
    d.dlSet = (int8_t)gevrDlSetId;
    return d;
}

static void gevr_scope_keep_mesh(GLuint vao, GLint first, GLsizei count, const GfxMeshDrawParams* params)
{
    if (!s_scopeRec || s_scopeSkip) return;
    const uint8_t mask = params->has_bounds ? gevr_scope_mesh_mask(params->mp, params->lo, params->hi)
                                           : (s_scopeTaken[0] ? 1 : 0) | (s_scopeTaken[1] ? 2 : 0);
    if (!mask) return;
    GevrScopeDraw d = gevr_scope_draw_state(mask, first, count);
    s_scopeMeshes.push_back({vao, *params});
    d.mesh = (uint32_t)s_scopeMeshes.size();
    s_scopeDraws.push_back(d);
}

static void gevr_scope_keep(GLint first, const float* buf_vbo, size_t buf_vbo_len, size_t buf_vbo_num_tris)
{
    // the HUD, rects and menus (w == 1: the shader's HUD branch) are not the world
    if (s_curPrg == NULL || gForceFlatShaderForMenu || vr_dl_is_pause_or_menu || buf_vbo[3] == 1.0f || s_scopeSkip) {
        return;
    }
    s_scopeSeg = s_pmSeg;
    s_scopeNeed = s_pmOff - gevr_pm_base();
    uint8_t mask = s_scopeOnlyMask;
    if (mask == 0) {
        for (int h = 0; h < 2; h++) {
            if (s_scopeTaken[h] && gevr_scope_sees(h, buf_vbo, buf_vbo_len, buf_vbo_num_tris)) {
                mask |= (uint8_t)(1 << h);
            }
        }
        if (mask == 0) {
            return;
        }
    }
    s_scopeDraws.push_back(gevr_scope_draw_state(mask, first, (GLsizei)(3 * buf_vbo_num_tris)));
}

/* a hand's scope target, once (gfx_vr_scope_prepare makes both ahead of use) */
static void gevr_scope_make_target(int hand)
{
    if (s_scopeFbo[hand]) {
        return;
    }
    GLint prevFbo = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo);
    glGenTextures(1, &s_scopeTex[hand]);
    glBindTexture(GL_TEXTURE_2D, s_scopeTex[hand]);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, GEVR_SCOPE_RES, GEVR_SCOPE_RES, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glGenFramebuffers(1, &s_scopeFbo[hand]);
    GLenum st = GL_FRAMEBUFFER_INCOMPLETE_ATTACHMENT;

    // Issue #321: when real GL_OVR_multiview is active, Fast3D and volumetric
    // shaders carry layout(num_views = 2) in;. The GL_OVR_multiview spec
    // rejects drawing them into a non-multiview 2D FBO with GL_INVALID_OPERATION
    // (strictly enforced on Mesa/Zink / Steam Frame, leaving the scope black).
    // Render into a 2-layer multiview array target and blit layer 0 to the
    // public 2D s_scopeTex[hand] when the pass ends.
    if (use_multiview && !gevrMvEmuActive && glFramebufferTextureMultiviewOVR && glTexImage3D && glFramebufferTextureLayer) {
        GLint prevArrTex = 0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D_ARRAY, &prevArrTex);
        glGenTextures(1, &s_scopeMvTex[hand]);
        glBindTexture(GL_TEXTURE_2D_ARRAY, s_scopeMvTex[hand]);
        glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA8, GEVR_SCOPE_RES, GEVR_SCOPE_RES, 2, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

        glGenTextures(1, &s_scopeMvDepth[hand]);
        glBindTexture(GL_TEXTURE_2D_ARRAY, s_scopeMvDepth[hand]);
        glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_DEPTH24_STENCIL8, GEVR_SCOPE_RES, GEVR_SCOPE_RES, 2, 0,
                     GL_DEPTH_STENCIL, GL_UNSIGNED_INT_24_8, NULL);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindTexture(GL_TEXTURE_2D_ARRAY, (GLuint)prevArrTex);

        glBindFramebuffer(GL_FRAMEBUFFER, s_scopeFbo[hand]);
        glFramebufferTextureMultiviewOVR(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, s_scopeMvTex[hand], 0, 0, 2);
        glFramebufferTextureMultiviewOVR(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, s_scopeMvDepth[hand], 0, 0, 2);
        st = glCheckFramebufferStatus(GL_FRAMEBUFFER);
        if (st == GL_FRAMEBUFFER_COMPLETE) {
            glGenFramebuffers(1, &s_scopeReadFbo[hand]);
            glBindFramebuffer(GL_FRAMEBUFFER, s_scopeReadFbo[hand]);
            glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, s_scopeMvTex[hand], 0, 0);
            const GLenum stRead = glCheckFramebufferStatus(GL_FRAMEBUFFER);

            glGenFramebuffers(1, &s_scopeDrawFbo[hand]);
            glBindFramebuffer(GL_FRAMEBUFFER, s_scopeDrawFbo[hand]);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, s_scopeTex[hand], 0);
            const GLenum stDraw = glCheckFramebufferStatus(GL_FRAMEBUFFER);

            if (stRead == GL_FRAMEBUFFER_COMPLETE && stDraw == GL_FRAMEBUFFER_COMPLETE) {
                s_scopeMultiview[hand] = true;
            } else {
                st = (stRead != GL_FRAMEBUFFER_COMPLETE) ? stRead : stDraw;
                glDeleteFramebuffers(1, &s_scopeReadFbo[hand]);
                glDeleteFramebuffers(1, &s_scopeDrawFbo[hand]);
                s_scopeReadFbo[hand] = s_scopeDrawFbo[hand] = 0;
            }
        }
        if (!s_scopeMultiview[hand]) {
            glBindFramebuffer(GL_FRAMEBUFFER, s_scopeFbo[hand]);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
            glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, 0);
            glDeleteTextures(1, &s_scopeMvTex[hand]);
            glDeleteTextures(1, &s_scopeMvDepth[hand]);
            s_scopeMvTex[hand] = s_scopeMvDepth[hand] = 0;
        }
    }

    if (!s_scopeMultiview[hand]) {
        glGenRenderbuffers(1, &s_scopeDepth[hand]);
        glBindRenderbuffer(GL_RENDERBUFFER, s_scopeDepth[hand]);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, GEVR_SCOPE_RES, GEVR_SCOPE_RES);
        glBindRenderbuffer(GL_RENDERBUFFER, 0);
        glBindFramebuffer(GL_FRAMEBUFFER, s_scopeFbo[hand]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, s_scopeTex[hand], 0);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, s_scopeDepth[hand]);
        st = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    }

    sysLogPrintf(st == GL_FRAMEBUFFER_COMPLETE ? LOG_NOTE : LOG_WARNING,
                 "scope: hand %d %dx%d %s target %s (0x%x), texture %u", hand, GEVR_SCOPE_RES, GEVR_SCOPE_RES,
                 s_scopeMultiview[hand] ? "multiview" : "2D",
                 st == GL_FRAMEBUFFER_COMPLETE ? "ready" : "incomplete", st, (unsigned)s_scopeTex[hand]);
    glBindTexture(GL_TEXTURE_2D, s_boundTex[s_activeTexUnit]);
    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)prevFbo);
}

static void gevr_scope_resolve_target(int hand)
{
    if (!s_scopeMultiview[hand]) {
        return;
    }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, s_scopeReadFbo[hand]);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, s_scopeDrawFbo[hand]);
    glBlitFramebuffer(0, 0, GEVR_SCOPE_RES, GEVR_SCOPE_RES,
                      0, 0, GEVR_SCOPE_RES, GEVR_SCOPE_RES,
                      GL_COLOR_BUFFER_BIT, GL_NEAREST);
}

/*
 * vr_openxr.cpp, on the first XR frame: the targets made then, not the moment
 * a rifle first comes out (with its model loading and the lens shader
 * compiling, that swap was a big stutter: user).
 */
void gfx_vr_scope_prepare(void)
{
    gevr_mesh_settle();
    gevr_scope_make_target(0);
    gevr_scope_make_target(1);
}

// After the eye pass (gfx_pc.cpp gfx_run): the kept draws again, through each
// hand's scope. The GL state is saved and put back once around both passes.
void gfx_vr_scope_render(void)
{
    gevr_mesh_settle();
    GevrProfileSection profile(GEVR_TIME_SCOPE);
    s_scopeRec = false;
    s_scopeOnlyMask = 0;
    if (s_opticScopeSlot >= 0 && !s_opticScopeReady) {
        s_scopeTaken[s_opticScopeSlot] = false;
    }
    s_scopeSkip = false;
    if (!gevr_scope_any_taken()) {
        return;
    }
    bool taken[2] = { s_scopeTaken[0], s_scopeTaken[1] };
    s_scopeTaken[0] = s_scopeTaken[1] = false;

    // everything this changes, to put back for the rest of the frame
    GLint prevDraw = 0, prevRead = 0, prevVao = 0, vp[4], sc[4], depthFunc = GL_LEQUAL;
    GLint blendSrcRgb = GL_ONE, blendDstRgb = GL_ZERO, blendSrcA = GL_ONE, blendDstA = GL_ZERO;
    GLfloat clearCol[4], offFactor = 0.0f, offUnits = 0.0f;
    GLboolean depthMask = GL_TRUE;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &prevDraw);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &prevRead);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &prevVao);
    glGetIntegerv(GL_VIEWPORT, vp);
    glGetIntegerv(GL_SCISSOR_BOX, sc);
    glGetIntegerv(GL_DEPTH_FUNC, &depthFunc);
    glGetIntegerv(GL_BLEND_SRC_RGB, &blendSrcRgb);
    glGetIntegerv(GL_BLEND_DST_RGB, &blendDstRgb);
    glGetIntegerv(GL_BLEND_SRC_ALPHA, &blendSrcA);
    glGetIntegerv(GL_BLEND_DST_ALPHA, &blendDstA);
    glGetFloatv(GL_COLOR_CLEAR_VALUE, clearCol);
    glGetFloatv(GL_POLYGON_OFFSET_FACTOR, &offFactor);
    glGetFloatv(GL_POLYGON_OFFSET_UNITS, &offUnits);
    glGetBooleanv(GL_DEPTH_WRITEMASK, &depthMask);
    const GLboolean scissorOn = glIsEnabled(GL_SCISSOR_TEST);
    const GLboolean depthOn = glIsEnabled(GL_DEPTH_TEST);
    const GLboolean blendOn = glIsEnabled(GL_BLEND);
    const GLboolean offsetOn = glIsEnabled(GL_POLYGON_OFFSET_FILL);
    const GLboolean stencilOn = glIsEnabled(GL_STENCIL_TEST);
    if (stencilOn) glDisable(GL_STENCIL_TEST);
    struct ShaderProgram* const prevPrg = s_curPrg;
    bool savedDepth[4], savedAlpha[2];
    memcpy(savedDepth, s_depthArgs, sizeof(savedDepth));
    memcpy(savedAlpha, s_alphaArgs, sizeof(savedAlpha));
    const uint16_t savedZmode = s_depthZmode;
    const bool savedMask = current_depth_mask, savedIsDecal = s_isDecal, savedDecalZ = s_decalZ;
    const bool savedOpaqueDepthWrite = s_opaqueDepthWrite;
    const uint8_t savedFade = gevrFadeDepthAlpha;
    const uint8_t savedPortal = s_portalMode;

    if (opengl_vao) {
        glBindVertexArray(opengl_vao);
    }
    const GLuint ringVbo = gevr_ring_replay_vbo(s_scopeSeg, s_scopeNeed);
    glBindBuffer(GL_ARRAY_BUFFER, ringVbo);

    static std::vector<struct ShaderProgram*> touched;
    touched.clear();
    struct ShaderProgram* bound = prevPrg;
    unsigned drawn[2] = { 0, 0 };
    GevrPainterReachKeep painterReachKeep;
    for (int hand = 0; hand < 2; hand++) {
        if (!taken[hand]) {
            continue;
        }
        gevr_scope_make_target(hand);
        glBindFramebuffer(GL_FRAMEBUFFER, s_scopeFbo[hand]);
        glViewport(0, 0, GEVR_SCOPE_RES, GEVR_SCOPE_RES);
        glDisable(GL_SCISSOR_TEST);
        glDepthMask(GL_TRUE);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);

        // each pass starts afresh (last == NULL): its first draw sets this scope's
        // camera, depth and blend state whatever the previous pass left
        const GevrScopeDraw* last = NULL;
        GevrReplayBindings bindings;
        bindings.ring = ringVbo;
        GLuint replayTex[2] = {};
        bool haveTexture[2] = {};
        int replayFilter[2] = { -1, -1 };
        for (const GevrScopeDraw& d : s_scopeDraws) {
            if (!(d.mask & (1 << hand))) {
                continue;
            }
            if (d.volumetric) {
                static const float kId[16] = { 1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1 };
                gevr_vol_draw_recorded(&s_scopeVolBatches[d.volumetric - 1], kId, s_scopeVP[hand],
                                       false, false, gevrScope[hand].origin, false, false);
                drawn[hand]++;
                last = NULL;
                continue;
            }
            drawn[hand]++;
            gevr_replay_vao(bindings, d.mesh ? s_scopeMeshes[d.mesh - 1].vao : opengl_vao, d.mesh != 0);
            if (last == NULL || d.prg != bound) {
                if (last != NULL || d.prg != bound) {
                    gfx_opengl_unload_shader(bound);
                }
                gfx_opengl_load_shader(d.prg);
                bindings.attribs = 0;
                replayFilter[0] = replayFilter[1] = -1;
                bound = d.prg;
                if (std::find(touched.begin(), touched.end(), d.prg) == touched.end()) {
                    touched.push_back(d.prg);
                }
                if (d.prg->scopeLocation >= 0) glUniform1i(d.prg->scopeLocation, 1);
                if (d.prg->scopeVPLocation >= 0) glUniformMatrix4fv(d.prg->scopeVPLocation, 1, GL_FALSE, s_scopeVP[hand]);
                if (d.prg->scopeHeadPLocation >= 0) glUniform2f(d.prg->scopeHeadPLocation, s_scopeHeadP[hand][0], s_scopeHeadP[hand][1]);
            }
            for (int t = 0; t < 2; t++) {
                if (d.prg->used_textures[t]) {
                    if (!haveTexture[t] || replayTex[t] != d.tex[t]) {
                        glActiveTexture(GL_TEXTURE0 + t);
                        glBindTexture(GL_TEXTURE_2D, d.tex[t]);
                        replayTex[t] = d.tex[t];
                        haveTexture[t] = true;
                    }
                    if (d.prg->three_point_filter_locations[t] >= 0 && replayFilter[t] != (int)d.linear[t]) {
                        glUniform1i(d.prg->three_point_filter_locations[t], d.linear[t]);
                        replayFilter[t] = d.linear[t];
                    }
                }
            }
            if (last == NULL || memcmp(d.depth, last->depth, sizeof(d.depth)) != 0 || d.zmode != last->zmode) {
                // a decal takes the plain polygon offset here, not the eye pass's stencil band
                gfx_opengl_set_depth_mode(d.depth[0], d.depth[1], d.depth[2], d.depth[3], d.zmode);
            }
            if (gevrZDebugMode == 1) gevr_zdebug_apply(d.prg, true);
            gevr_dl_apply(d.prg, d.dlMask ? gevr_dl_set(d.dlSet, d.dlGen) : NULL, d.dlMask);   // #386
            gevr_env_apply(d.prg, false);   // the scope's other camera: the room depth is the eyes'
            if (last == NULL || d.alpha[0] != last->alpha[0] || d.alpha[1] != last->alpha[1]) {
                gfx_opengl_set_use_alpha(d.alpha[0], d.alpha[1]);
            }
            if (d.mesh) {
                const GfxMeshDrawParams* params = &s_scopeMeshes[d.mesh - 1].params;
                // Scope VP uses an upright target, undo the eye target winding flip.
                gevr_replay_mesh(bindings, d.prg, params, params->invert_y ? -params->cull : params->cull);
            }
            gevrFadeDepthAlpha = (uint8_t)(255 - d.faded);
            s_portalMode = d.portal;   // the scope's own stencil, cleared above
            s_painterReach = d.painterReach;
            gevr_issue_draw(d.first, d.count, false, d.decalDepth, d.decalPull, d.lineMode);
            last = &d;
        }
        gevr_scope_resolve_target(hand);
        s_scopeDrawn[hand] = true;

        // PORT probe: touching files/gevr_scopedump writes this frame's scope
        // image (the right hand's, or the left's alone) to files/gevr_scope.pam
        // (top row first) and logs how much of it was drawn, with the first
        // draws' first vertex through the scope camera.
        if (hand == 0 || !taken[0]) {
            static unsigned tick;
            const char* trig = "/sdcard/Android/data/com.gevr.port/files/gevr_scopedump";
            FILE* t = ((tick++ % 30) == 0) ? fopen(trig, "r") : NULL;
            if (t != NULL) {
                fclose(t);
                remove(trig);
                static std::vector<uint8_t> px;
                px.resize(GEVR_SCOPE_RES * GEVR_SCOPE_RES * 4);
                glReadPixels(0, 0, GEVR_SCOPE_RES, GEVR_SCOPE_RES, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
                unsigned lit = 0;
                for (size_t i = 0; i < px.size(); i += 4) {
                    if (px[i] > 8 || px[i + 1] > 8 || px[i + 2] > 8) lit++;
                }
                FILE* f = fopen("/sdcard/Android/data/com.gevr.port/files/gevr_scope.pam", "wb");
                if (f != NULL) {
                    fprintf(f, "P7\nWIDTH %d\nHEIGHT %d\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n",
                            GEVR_SCOPE_RES, GEVR_SCOPE_RES);
                    for (int y = GEVR_SCOPE_RES - 1; y >= 0; y--) {
                        fwrite(&px[(size_t)y * GEVR_SCOPE_RES * 4], 1, GEVR_SCOPE_RES * 4, f);
                    }
                    fclose(f);
                }
                sysLogPrintf(LOG_NOTE, "scope: hand %d dump, %u of %u pixels lit, %u draws, headP %.3f %.3f",
                             hand, lit, GEVR_SCOPE_RES * GEVR_SCOPE_RES, drawn[hand],
                             s_scopeHeadP[hand][0], s_scopeHeadP[hand][1]);
                unsigned k = 0;
                for (const GevrScopeDraw& d : s_scopeDraws) {
                    if (d.mesh || !(d.mask & (1 << hand)) || k >= 4) continue;
                    const float* v = (const float*)(s_pmPtr + (size_t)d.first * d.prg->num_floats * sizeof(float));
                    const float cx = v[0] / s_scopeHeadP[hand][0], cy = v[1] / s_scopeHeadP[hand][1], cz = -v[3];
                    const float* M = s_scopeVP[hand];
                    sysLogPrintf(LOG_NOTE, "scope: draw %u first %d count %d clip (%.2f %.2f %.2f %.2f) -> (%.2f %.2f %.2f %.2f)",
                                 k, d.first, d.count, v[0], v[1], v[2], v[3],
                                 M[0] * cx + M[4] * cy + M[8] * cz + M[12], M[1] * cx + M[5] * cy + M[9] * cz + M[13],
                                 M[2] * cx + M[6] * cy + M[10] * cz + M[14], M[3] * cx + M[7] * cy + M[11] * cz + M[15]);
                    k++;
                }
            }
        }
    }

    s_drawElements = false;
    gevr_mesh_clip(false);
    gevr_mesh_cull(0);
    glBindVertexArray(opengl_vao);
    // the programs back to the eye pass, and the state as fast3d left it
    for (struct ShaderProgram* p : touched) {
        if (p->scopeLocation >= 0) {
            glUseProgram(p->opengl_program_id);
            glUniform1i(p->scopeLocation, 0);
        }
    }
    if (bound != prevPrg) {
        gfx_opengl_unload_shader(bound);
    }
    if (prevPrg != NULL) {
        gfx_opengl_load_shader(prevPrg);
    } else {
        s_curPrg = NULL;
        glUseProgram(0);
    }
    for (int t = 0; t < 2; t++) {
        glActiveTexture(GL_TEXTURE0 + t);
        glBindTexture(GL_TEXTURE_2D, s_boundTex[t]);
    }
    glActiveTexture(GL_TEXTURE0 + s_activeTexUnit);
    memcpy(s_depthArgs, savedDepth, sizeof(savedDepth));
    memcpy(s_alphaArgs, savedAlpha, sizeof(savedAlpha));
    s_depthZmode = savedZmode;
    current_depth_mask = savedMask;
    s_opaqueDepthWrite = savedOpaqueDepthWrite;
    gevrFadeDepthAlpha = savedFade;
    s_portalMode = savedPortal;
    s_isDecal = savedIsDecal;
    s_decalZ = savedDecalZ;
    if (depthOn) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST);
    glDepthMask(depthMask);
    glDepthFunc((GLenum)depthFunc);
    if (offsetOn) glEnable(GL_POLYGON_OFFSET_FILL); else glDisable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(offFactor, offUnits);
    if (blendOn) glEnable(GL_BLEND); else glDisable(GL_BLEND);
    glBlendFuncSeparate((GLenum)blendSrcRgb, (GLenum)blendDstRgb, (GLenum)blendSrcA, (GLenum)blendDstA);
    glClearColor(clearCol[0], clearCol[1], clearCol[2], clearCol[3]);
    gevr_ring_replay_done();
    glBindVertexArray((GLuint)prevVao);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint)prevDraw);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)prevRead);
    glViewport(vp[0], vp[1], vp[2], vp[3]);
    glScissor(sc[0], sc[1], sc[2], sc[3]);
    if (scissorOn) glEnable(GL_SCISSOR_TEST); else glDisable(GL_SCISSOR_TEST);
    if (stencilOn) glEnable(GL_STENCIL_TEST); else glDisable(GL_STENCIL_TEST);
    s_uniCacheValid = false;

    static uint32_t logged;
    if ((logged++ % 300) == 0) {
        sysLogPrintf(LOG_NOTE, "scope: %u of the world's draws through the lens (right %u, left %u)",
                     (unsigned)s_scopeDraws.size(), drawn[0], drawn[1]);
    }
    s_scopeDraws.clear();
    s_scopeMeshes.clear();
    s_scopeVolBatches.clear();
}

// vr_openxr.cpp: this game frame's scope image for a hand, or 0 when there is none
GLuint gfx_vr_scope_texture(int hand)
{
    /* a pack optic's lens is composited on its housing in the eye pass;
     * only the game's own scopes use the OpenXR quad layers */
    return (hand == 0 || hand == 1) && hand != s_opticScopeSlot && s_scopeDrawn[hand] ? s_scopeTex[hand] : 0;
}

static void gevr_eye_present_draw(void) {
    /* Presentation-only correction on fresh eye and flat high-refresh draws.
     * Scope captures and held/screen-locked gun geometry keep camera-relative poses. */
    if ((use_multiview || s_flatRec) && s_curPrg && s_curPrg->reprojLocation >= 0) {
        static int s_uniPresentation = -1, s_uniPresentView = -1;
        const bool present = s_eyePresent && s_eyeHand < 0 && !gForceFlatShaderForMenu
                          && (use_multiview ? !gVrFlatPass : current_framebuffer == 0);
        const int view = s_viewMode ? gevr_cur_view() : -1;   // a views frame: each view's own camera
        if (!s_uniCacheValid || s_uniPresentation != (int)present || (present && view != s_uniPresentView)) {
            glUniform1i(s_curPrg->reprojLocation, present ? 1 : 0);
            s_uniPresentView = view;
            if (present) {
                glUniformMatrix4fv(s_curPrg->reprojVPLocation, 1, GL_FALSE, view >= 0 ? s_viewVP[view] : s_eyePresentationVP);
                glUniform2f(s_curPrg->scopeHeadPLocation, view >= 0 ? s_viewProj[view][0] : s_eyeHeadP[0],
                            view >= 0 ? s_viewProj[view][5] : s_eyeHeadP[1]);
                if (std::find(s_eyePresentationPrograms.begin(), s_eyePresentationPrograms.end(), s_curPrg) == s_eyePresentationPrograms.end())
                    s_eyePresentationPrograms.push_back(s_curPrg);
            }
            s_uniPresentation = present;
        }
    }
}

/*
 * The house's room depth (docs/house-mixed-reality.md step 4, gevr_envdepth.h): the
 * headset's depth of the real room (XR_META_environment_depth), the latest frame from
 * vr_openxr.cpp vr_envdepth_frame. Each world draw's shader (envShader) looks along its
 * pixel's ray into it and clears the pixel to passthrough where a real thing (a person,
 * a pet, a moved chair) stands nearer: only the game's own pixels pay for it. Not the
 * hands, the body, the HUD or menus.
 */
static GevrEnvDepthFrame s_envFrame;
static uint32_t s_envGen, s_envBoundGen;
static bool s_envWorldDraw;   // the draw being kept is a world draw (GevrEyeDraw envWorld)
float* vr_get_eye_proj_mtx(int eye);   // vr_openxr.cpp
extern "C" int vr_get_internal_render_width(void);
extern "C" int vr_get_internal_render_height(void);

/* vr_openxr.cpp: the headset's depth provider started or stopped. While it runs, fast3d
 * asks for its shaders' SHADER_OPT_ENVDEPTH variants (gfx_pc.cpp); outside a house round
 * no shader carries the test. */
static bool s_envRunning;
extern "C" void gfx_opengl_set_env_depth_running(int on)
{
    s_envRunning = on != 0;
}
extern "C" int gfx_opengl_env_depth_running(void)
{
    return s_envRunning;
}

extern "C" void gfx_opengl_set_env_depth(const GevrEnvDepthFrame* frame)
{
    if (frame && frame->valid && frame->nearZ > 0.0f) {
        s_envFrame = *frame;
        if (++s_envGen == 0) s_envGen = 1;
    } else {
        s_envFrame.valid = 0;
    }
}

/* env: gevrEnvDepthPortalRule's (0 no test, 1 the test, 2 the test discarding: a hole's mark) */
static void gevr_env_apply(struct ShaderProgram* prg, int env, float margin)
{
    if (prg == NULL || prg->envOnLocation < 0) return;
    const bool on = env != 0 && s_envFrame.valid && !gVrFlatPass && !gForceFlatShaderForMenu && current_framebuffer == 0;
    if (on && s_envBoundGen != s_envGen) {   // the frame's image on its unit: nearest, clamped, no compare
        glActiveTexture(GL_TEXTURE0 + GEVR_ENV_TEX_UNIT);
        glBindTexture(GL_TEXTURE_2D_ARRAY, s_envFrame.texture);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_MODE, GL_NONE);
        glActiveTexture(GL_TEXTURE0 + s_activeTexUnit);
        s_envBoundGen = s_envGen;
    }
    if (on && (prg->envGen != s_envGen || prg->envMargin != margin)) {
        float rot[18], trans[6], uv[8], eye[8];
        for (int i = 0; i < 2; i++) {
            // as the vignette's: where straight ahead lands in the eye image, NDC per unit tangent
            const float* p = vr_get_eye_proj_mtx(i);
            eye[i * 4 + 0] = -s_eye_offsets[i * 4 + 1];
            eye[i * 4 + 1] = -s_eye_offsets[i * 4 + 3];
            eye[i * 4 + 2] = (p && p[0] > 0.01f) ? p[0] : 1.0f;
            eye[i * 4 + 3] = (p && p[5] > 0.01f) ? p[5] : 1.0f;
            memcpy(&rot[i * 9], s_envFrame.view[i].rot, sizeof(float) * 9);
            memcpy(&trans[i * 3], s_envFrame.view[i].trans, sizeof(float) * 3);
            memcpy(&uv[i * 4], s_envFrame.view[i].uv, sizeof(float) * 4);
        }
        const int w = vr_get_internal_render_width(), h = vr_get_internal_render_height();
        glUniformMatrix3fv(prg->envRotLocation, 2, GL_FALSE, rot);
        glUniform3fv(prg->envTransLocation, 2, trans);
        glUniform4fv(prg->envUvLocation, 2, uv);
        glUniform4fv(prg->envEyeLocation, 2, eye);
        glUniform4f(prg->envZLocation, s_envFrame.nearZ, s_envFrame.farZ, vr_world_scale, margin);
        glUniform2f(prg->envVpLocation, w > 0 ? 2.0f / (float)w : 0.0f, h > 0 ? 2.0f / (float)h : 0.0f);
        prg->envGen = s_envGen;
        prg->envMargin = margin;
    }
    if (prg->envOnSet != (on ? env : 0)) {
        prg->envOnSet = on ? env : 0;
        glUniform1i(prg->envOnLocation, prg->envOnSet);
    }
}

static void gfx_opengl_draw_triangles(float buf_vbo[], size_t buf_vbo_len, size_t buf_vbo_num_tris) {
    gevr_mesh_settle();
    GevrCpuSection timing(GEVR_TIME_DRAW_BATCH);
    gevrFrameTimingCounters(1, 3*buf_vbo_num_tris, 0, 0, 0, 0);

    const bool lineMode = get_debug_VisCVG_flag() && !gForceFlatShaderForMenu && !gVrFlatPass &&
        !vr_dl_is_pause_or_menu && buf_vbo[3] != 1.0f;
    glBindBuffer(GL_ARRAY_BUFFER, opengl_vbo);   /* the menu overlay and hub setups leave theirs bound */
    GLint first = 0;
    if (s_pmPtr != NULL) {
        const GLsizeiptr bytes = (GLsizeiptr)(sizeof(float) * buf_vbo_len);
        const GLsizeiptr stride = bytes / (GLsizeiptr)(3 * buf_vbo_num_tris);
        if (s_pmFrame != frame_count) {
            s_pmFrame = frame_count;
            gevr_pm_next_segment();
        }
        GLsizeiptr off = gevr_pm_base() + (s_pmOff - gevr_pm_base() + stride - 1) / stride * stride;
        if (off + bytes > (GLsizeiptr)(s_pmSeg + 1) * s_pmSegSize) {
            static unsigned s_spills;
            s_spills++;
            if (!(s_spills & (s_spills - 1)))   /* the 1st, 2nd, 4th... */
                sysLogPrintf(LOG_WARNING, "vertex-ring: a frame outgrew its %d MB segment (%u so far): "
                             "its redraws skipped to avoid stale vertices", (int)(s_pmSegSize >> 20), s_spills);
            if (s_eyeRec) s_eyeSpilled = true;
            gevr_pm_next_segment();   /* a frame too big for one segment: take the next */
            off = gevr_pm_base() + (s_pmOff - gevr_pm_base() + stride - 1) / stride * stride;
        }
        memcpy(s_pmPtr + off, buf_vbo, (size_t)bytes);
        s_pmOff = off + bytes;
        first = (GLint)((off - gevr_pm_base()) / stride);
        if (s_stageRing) s_stageUsed[s_pmSeg] = s_pmOff - gevr_pm_base();
    } else {
        glBufferData(GL_ARRAY_BUFFER, sizeof(float) * buf_vbo_len, buf_vbo, GL_STREAM_DRAW);
    }
    s_drawDecalPull = 0.0f;
    if ((s_decalMode != 0 || gevrZDebugMode != 0) && gevrRoomDl && s_isDecal && s_curPrg != NULL) {
        const float span = gevr_vbo_span(buf_vbo, buf_vbo_num_tris, s_curPrg->num_floats);
        gevr_room_decal_log(span, gevr_room_decal_reach());
    }

    if (s_scopeRec || s_scopeOnlyMask) {
        gevr_scope_keep(first, buf_vbo, buf_vbo_len, buf_vbo_num_tris);   // issue #40
        if (s_scopeOnlyMask) {
            return;   // a scope's own sight: not for the eyes
        }
    }
    if (s_eyeRec) {
        s_keepInterp = 0;
        if (s_interpBatch != NULL && s_curPrg != NULL) {
            // something moving is in it: its vertices as drawn, for the redraws (gevr_interp_rewrite)
            const size_t n = 3 * buf_vbo_num_tris;
            s_keepInterp = 1 + (uint32_t)s_interpSlots.size();
            s_keepInterpFloat = (uint32_t)s_interpFloats.size();
            s_interpSlots.insert(s_interpSlots.end(), s_interpBatch, s_interpBatch + n);
            s_interpFloats.insert(s_interpFloats.end(), buf_vbo, buf_vbo + buf_vbo_len);
        }
        s_envWorldDraw = !vr_dl_is_pause_or_menu && !gForceFlatShaderForMenu && s_eyeHand < 0 && buf_vbo[3] != 1.0f
                      && gevrEnvDepthPortalRule(s_portalMode, NULL);   // a house slice's own draws: none
        gevr_eye_keep(first, (GLsizei)(3 * buf_vbo_num_tris), lineMode);   // issue #53
        s_envWorldDraw = false;
        s_keepInterp = 0;
    }
    if (gevr_eye_draw_deferred()) {
        return;   // the replay draws it in its XR frame
    }
    if (s_stageRing) {
        // drawn now: its own vertices up (the segment goes up whole for a replay)
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(sizeof(float) * buf_vbo_len), buf_vbo, GL_STREAM_DRAW);
        first = 0;
    }


    // A HUD capture draws into a single 2D texture, so it hides the right eye by
    // pushing that eye's geometry far away. That is correct while capturing --
    // but these uniforms are per shader program, and the real values are only
    // uploaded when a program is bound. Setting them here and never putting them
    // back left every later draw that reused the same program still hiding the
    // right eye, until some unrelated program switch happened to restore them.
    // That is how a full-screen effect could come out left-eye-only after a menu
    // had been opened, and why it looked intermittent. Always write the state
    // this draw actually wants.
    /* Performance pass: these are written only when they change for the bound
     * program (s_uniCache*, reset on every program bind and after the decal band). */
    gfx_opengl_diorama_room(s_curPrg, gevrRoomDl);   /* a flat screen's Diorama */
    if (use_multiview) {
        float eye[8];
        if (gForceFlatShaderForMenu) {
            // Correction : décalage à 1000.0f sur l'axe Z également
            const float flat[8] = { 0.0f, 0.0f, 0.0f, 0.0f, 1000.0f, 1000.0f, 1000.0f, 1000.0f };
            memcpy(eye, flat, sizeof(eye));
        } else {
            memcpy(eye, s_eye_offsets, sizeof(eye));
        }
        const int flatPass = gVrFlatPass ? 1 : 0;
        // GoldenEye: the stereo watch capture turns the menu flag on and off
        // between draws of the same program (bondview2.c bondviewRenderWatch).
        const int isMenu = vr_dl_is_pause_or_menu ? 1 : 0;
        const int hudSize = VrIsTitleLegal ? 1 : 0;
        if (!s_uniCacheValid || hudSize != s_uniHudSize) {
            if (s_curPrg && s_curPrg->IsTitleLegal >= 0) glUniform1i(s_curPrg->IsTitleLegal, hudSize);
            s_uniHudSize = hudSize;
        }
        if (!s_uniCacheValid || memcmp(eye, s_uniEye, sizeof(eye)) != 0) {
            if (gCurEyeOffsetLeftLoc  >= 0) glUniform4f(gCurEyeOffsetLeftLoc,  eye[0], eye[1], eye[2], eye[3]);
            if (gCurEyeOffsetRightLoc >= 0) glUniform4f(gCurEyeOffsetRightLoc, eye[4], eye[5], eye[6], eye[7]);
            memcpy(s_uniEye, eye, sizeof(eye));
        }
        if (!s_uniCacheValid || flatPass != s_uniFlat) {
            if (gCurVrFlatLoc >= 0) glUniform1i(gCurVrFlatLoc, flatPass);
            s_uniFlat = flatPass;
        }
        if (!s_uniCacheValid || isMenu != s_uniMenu) {
            if (gCurIsMenuLoc >= 0) glUniform1i(gCurIsMenuLoc, isMenu);
            s_uniMenu = isMenu;
        }
        if (s_curPrg != NULL) {
            static int s_uniMrOcc = -1;
            const int mrClip = (s_mrClipOn && !s_mrRoomPass && !gVrFlatPass && !vr_dl_is_pause_or_menu && !gForceFlatShaderForMenu && current_framebuffer == 0) ? 1 : 0;
            const int mrOcc = (mrClip && s_mrOccOn && gevrRoomDl) ? 1 : 0;
            if (!s_uniCacheValid) {
                if (s_curPrg->mrClipOnLocation >= 0) glUniform1i(s_curPrg->mrClipOnLocation, mrClip);
                if (mrClip) {
                    if (s_curPrg->mrClipMatLocation >= 0) glUniformMatrix4fv(s_curPrg->mrClipMatLocation, 1, GL_FALSE, s_mrClipMat);
                    if (s_curPrg->scopeHeadPLocation >= 0 && (s_eyeHeadP[0] != 0.0f || s_eyeHeadP[1] != 0.0f))
                        glUniform2f(s_curPrg->scopeHeadPLocation, s_eyeHeadP[0], s_eyeHeadP[1]);
                }
            }
            if (!s_uniCacheValid || mrOcc != s_uniMrOcc) {
                if (s_curPrg->mrOccCamLocation >= 0) {
                    if (mrOcc) glUniform4fv(s_curPrg->mrOccCamLocation, 1, s_mrOccCam);
                    else glUniform4f(s_curPrg->mrOccCamLocation, 0.0f, 0.0f, 0.0f, 0.0f);
                }
                if (mrOcc && s_curPrg->mrOccBondLocation >= 0)
                    glUniform4fv(s_curPrg->mrOccBondLocation, 1, s_mrOccBond);
                if (mrOcc && s_curPrg->mrRoofHeightLocation >= 0)
                    glUniform1f(s_curPrg->mrRoofHeightLocation, s_mrRoofHeight);
                s_uniMrOcc = mrOcc;
            }
        }
    }

    {
        const float bias = (s_isDecal && s_decalMode == 2) ? gfx_decal_proj_z * s_decalA : 0.0f;
        if (!s_uniCacheValid || bias != s_uniBias) {
            gevr_set_decal_bias(bias);
            s_uniBias = bias;
        }
    }
    if (use_multiview) {
        // issue #72 test switch: the world's draws tinted by depth class (gevr_zdebug_poll).
        // Always run, so the tint is written back to none when the switch goes off.
        static int s_uniTint = -1;
        const bool world = !gForceFlatShaderForMenu && !vr_dl_is_pause_or_menu && !gVrFlatPass && buf_vbo[3] != 1.0f;
        const int cls = world ? s_zDebugClass : 5;
        if (world && gevrZDebugMode != 0) {
            s_zDebugCount[cls]++;
        }
        const int shown = gevrZDebugMode == 1 ? cls : 5;
        if (!s_uniCacheValid || shown != s_uniTint) {
            if (s_curPrg && s_curPrg->zTintLocation >= 0) glUniform4fv(s_curPrg->zTintLocation, 1, s_zDebugTints[shown]);
            s_uniTint = shown;
        }
    }
    gevr_eye_present_draw();
    gevr_dl_apply_live(s_curPrg);   // #386
    // the house's room depth (not for a hole's unmarking: it unmarks every pixel its quad covers;
    // nor a slice's own draws, the level past real walls: gevrEnvDepthPortalRule)
    float envMargin = GEVR_ENVDEPTH_MARGIN;
    const int envPortal = gevrEnvDepthPortalRule(s_portalMode, &envMargin);
    gevr_env_apply(s_curPrg, !vr_dl_is_pause_or_menu && s_eyeHand < 0 && buf_vbo[3] != 1.0f ? envPortal : 0, envMargin);
    s_uniCacheValid = use_multiview;   /* without multiview the eye uniforms are never cached */

    s_issueGunDecal = gevrGunDl;
    gevr_issue_draw(first, (GLsizei)(3 * buf_vbo_num_tris), gevr_band_decal(), gevrRoomDl && s_isDecal, 0.0f, lineMode);
}

/* the draw itself, with the decal band (the eye pass, and its redraw: issue #53) */
/* Only the optional online Line mode enters this path. Depth-filled faces
 * hide rear edges while the visible color is restricted to triangle edges.
 * Save the VAO's element binding and polygon offset so HUD draws remain filled. */
static void gevr_draw_world_lines(GLint first, GLsizei count) {
    static GLuint edges = 0;
    static std::vector<uint32_t> indices;
    if (!edges) glGenBuffers(1, &edges);
    indices.resize((size_t)count * 2);
    gevrTriangleEdgeIndices((uint32_t)first, (uint32_t)count, indices.data());
    GLint oldElements=0;
    glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING,&oldElements);
    if (current_depth_mask || s_opaqueDepthWrite) {
        GLfloat factor, units;
        GLboolean offset = glIsEnabled(GL_POLYGON_OFFSET_FILL);
        glGetFloatv(GL_POLYGON_OFFSET_FACTOR,&factor);glGetFloatv(GL_POLYGON_OFFSET_UNITS,&units);
        glEnable(GL_POLYGON_OFFSET_FILL);glPolygonOffset(1,1);
        glColorMask(GL_FALSE,GL_FALSE,GL_FALSE,GL_FALSE);glDepthMask(GL_TRUE);
        if (s_opaqueDepthWrite && s_curPrg && s_curPrg->opaque_depth_pass_location>=0)
            glUniform1i(s_curPrg->opaque_depth_pass_location,gevrFadeDepthAlpha);
        glDrawArrays(GL_TRIANGLES,first,count);
        if (s_opaqueDepthWrite && s_curPrg && s_curPrg->opaque_depth_pass_location>=0)
            glUniform1i(s_curPrg->opaque_depth_pass_location,0);
        glDepthMask(current_depth_mask ? GL_TRUE : GL_FALSE);glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
        glPolygonOffset(factor,units);if (!offset) glDisable(GL_POLYGON_OFFSET_FILL);
    }
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,edges);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,indices.size()*sizeof(uint32_t),indices.data(),GL_STREAM_DRAW);
    glDrawElements(GL_LINES,count*2,GL_UNSIGNED_INT,nullptr);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,(GLuint)oldElements);
}

/* the draw's triangles: from the vertex ring, or the bound static mesh's indices (gfx_opengl_draw_mesh) */
static void gevr_draw_range(GLint first, GLsizei count)
{
    if (s_drawElements) {
        glDrawElements(GL_TRIANGLES, count, GL_UNSIGNED_INT, (const void*)((uintptr_t)first * sizeof(uint32_t)));
    } else {
        glDrawArrays(GL_TRIANGLES, first, count);
    }
}

/*
 * A cutout program (texture edge) drawing unblended into a multisampled target
 * turns its alpha edge into coverage: GL_SAMPLE_ALPHA_TO_COVERAGE for this draw
 * only, and the program's uEdgeA2C so it writes the sharpened edge alpha. Off
 * again as the draw ends, so nothing else (menus, blits, the hub) draws with it.
 */
struct GevrEdgeCoverage {
    bool on = false;
    GevrEdgeCoverage() {
        struct ShaderProgram* p = s_curPrg;
        if (p == NULL || p->edge_a2c_location < 0) return;
        on = p->edge_samples > 1 && !s_alphaArgs[0];
        if (p->edge_a2c_set != (GLint)on) {
            glUniform1i(p->edge_a2c_location, on ? 1 : 0);
            p->edge_a2c_set = on ? 1 : 0;
        }
        if (on) glEnable(GL_SAMPLE_ALPHA_TO_COVERAGE);
    }
    ~GevrEdgeCoverage() {
        if (on) glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
    }
};

/* a breach's hole (s_portalMode MARK or CLEAR): the stencil's portal bit set where its quad
 * passes the depth test, or unset everywhere it covers; no colour, no depth */
static void gevr_portal_quad(GLint first, GLsizei count, bool mark)
{
    GLint depthFunc = GL_LESS;
    if (!mark) glGetIntegerv(GL_DEPTH_FUNC, &depthFunc);
    glEnable(GL_STENCIL_TEST);
    glStencilMask(GEVR_PORTAL_BIT);
    glStencilFunc(GL_ALWAYS, mark ? GEVR_PORTAL_BIT : 0, GEVR_PORTAL_BIT);
    glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    glDepthMask(GL_FALSE);
    if (!mark) glDepthFunc(GL_ALWAYS);
    gevr_draw_range(first, count);
    if (!mark) glDepthFunc((GLenum)depthFunc);
    glDepthMask(current_depth_mask ? GL_TRUE : GL_FALSE);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
    glStencilMask(0xff);
    glDisable(GL_STENCIL_TEST);
}

/* a breach slice's draw (s_portalMode TEST): only where its hole marked the stencil, in every
 * pass below (the depth-only ones too, so the slice leaves no depth outside its hole). The
 * decal band, which tests the stencil itself, adds the bit to its own test. */
struct GevrPortalTest {
    bool on;
    GevrPortalTest() : on(s_portalMode == GEVR_PORTAL_TEST) {
        if (!on) return;
        glEnable(GL_STENCIL_TEST);
        glStencilMask(0x00);
        glStencilFunc(GL_EQUAL, GEVR_PORTAL_BIT, GEVR_PORTAL_BIT);
        glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
    }
    ~GevrPortalTest() {
        if (!on) return;
        glStencilMask(0xff);
        glDisable(GL_STENCIL_TEST);
    }
};

static void gevr_issue_draw(GLint first, GLsizei count, bool decalZ, bool decalDepth, float decalPull, bool lineMode)
{
    GevrCpuSection timing(GEVR_TIME_DRAW_ISSUE);
    // A HUD capture's draw is the left view only (its right eye is parked):
    // without real multiview, no second pass (gevr_mv_emu.h).
    struct MvSingleView {
        MvSingleView() { gevrMvEmuSingleView = gForceFlatShaderForMenu ? 1 : 0; }
        ~MvSingleView() { gevrMvEmuSingleView = 0; }
    } mvSingleView;
    if (s_portalMode == GEVR_PORTAL_MARK || s_portalMode == GEVR_PORTAL_CLEAR) {
        gevr_portal_quad(first, count, s_portalMode == GEVR_PORTAL_MARK);   // a breach's hole
        return;
    }
    GevrPortalTest portalTest;   // a breach slice's draw: inside its hole only
    if (lineMode) { gevr_draw_world_lines(first,count); return; }
    GevrEdgeCoverage coverage;
    if (decalZ && decalDepth) {
        /*
         * A room's decals (bg.c VR_ROOM_DL_*): one pass at the game's depth
         * state (LEQUAL, -2,-2), pulled toward the eye by the reach. Nothing
         * cuts them in front, so a decal wall over a doorway still draws
         * (#72, #84: Depot, Silo, Bunker 2), and a fixture over an alcove
         * too. Overlapping decals pass alike, so the later primitive wins, as
         * on the RDP (Frigate's hull "06": shadow, then face).
         */
        gevr_set_decal_bias(gfx_decal_proj_z * gevr_room_decal_reach());
        gevr_draw_range(first, count);
        gevr_set_decal_bias(0.0f);
        s_uniCacheValid = false;   /* the pass wrote the bias */
        return;
    }
    if (decalZ) {
        /*
         * GoldenEye: the RDP's decal Z mode draws a pixel only where it lies
         * on the surface already in the depth buffer (within a small band).
         * Polygon offset toward the viewer alone passes everything in front,
         * so the part of a bullet-hole quad that hangs over an edge (the Dam
         * bunker's rim) was drawn against whatever lay behind - a torn,
         * angle-dependent sprite. Both sides of the band, with the stencil:
         *  A: mark pixels where the decal, pushed back, is at or behind the
         *     surface (so not hanging in front of a far background). The push
         *     is generous: GoldenEye rounds impact corners to whole units, so a
         *     hole sits up to half a unit off its wall, and a narrow band
         *     (units 8) cut most holes to slivers. Backgrounds behind an edge
         *     are metres away, still well outside it;
         *  B: draw where marked and, pulled forward, at or in front of it;
         *     every marked pixel is zeroed again (pass or fail).
         * The band is a fixed distance in view space (uDecalBias), not in
         * depth-buffer steps: GoldenEye's decals sit a little off their walls
         * (impact corners are rounded to whole units, level decals are
         * modelled apart), and at a grazing angle that offset is a large
         * depth difference while the headset's fine resolution keeps
         * polygon-offset slopes tiny - decals were cut along a diagonal as
         * you walked up to them. The N64's own decal test had coarse depth.
         */
        /* Mode 3 sets the band. Room decals take the pass above.
         *
         * The colour pass must NOT clear the marks as it draws. A decal never
         * writes depth, so on the RDP overlapping decal primitives resolve by
         * submission order: the later one wins. Zeroing the stencil on each
         * colour write made the first primitive in the draw win and reject
         * every later one at that pixel. The Frigate hull "06" is a black
         * shadow followed by a white face in the same batch, and it came out
         * black over white. Marks are cleared by a separate pass after the
         * colour pass. */
        const float bandD = (s_decalMode == 3 && s_decalA > 0.0f) ? s_decalA
                          : s_issueGunDecal ? GEVR_GUN_DECAL_CM * D_800364CC : 3.0f;
        GLboolean prevDepthMask = current_depth_mask ? GL_TRUE : GL_FALSE;
        glEnable(GL_STENCIL_TEST);
        glStencilMask(0x01);

        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
        glDepthMask(GL_FALSE);
        glDepthFunc(GL_GEQUAL);
        glPolygonOffset(0.0f, 0.0f);
        gevr_set_decal_bias(-gfx_decal_proj_z * bandD);   // pushed away
        glStencilFunc(GL_ALWAYS, 1, 0x01);
        glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
        gevr_draw_range(first, count);

        glDepthFunc(GL_LEQUAL);
        gevr_set_decal_bias(gfx_decal_proj_z * bandD);   // pulled near
        {
            const GLuint portal = portalTest.on ? GEVR_PORTAL_BIT : 0u;   // a slice's decal: its hole too
            glStencilFunc(GL_EQUAL, (GLint)(1u | portal), 0x01u | portal);
        }
        /* Colour: marks are kept, so every primitive of the draw can land on
         * a marked pixel and the last one submitted wins. */
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glDepthMask(prevDepthMask);
        glPolygonOffset(-2.0f, -2.0f);
        glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
        gevr_draw_range(first, count);

        /* Clear the marks: same push as the marking pass, so the same pixels
         * are covered; depth and colour untouched. */
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
        glDepthMask(GL_FALSE);
        glDepthFunc(GL_ALWAYS);
        glPolygonOffset(0.0f, 0.0f);
        gevr_set_decal_bias(-gfx_decal_proj_z * bandD);
        glStencilFunc(GL_ALWAYS, 0, 0x01);
        glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
        gevr_draw_range(first, count);
        glDepthFunc(GL_LEQUAL);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glDepthMask(prevDepthMask);
        glPolygonOffset(-2.0f, -2.0f);

        glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
        glStencilMask(0xff);
        glDisable(GL_STENCIL_TEST);
        gevr_set_decal_bias(0.0f);
        s_uniCacheValid = false;   /* the band wrote the bias */
        return;
    }

    if (decalDepth) {
        if (decalPull != 0.0f) gevr_set_decal_bias(gfx_decal_proj_z * decalPull);
        /*
         * Colour first without depth, as the RDP draws a decal, then its depth
         * alone at the surface (no offset). Writing depth in the colour pass
         * left a later decal on the same spot (Bunker II's bullet holes over
         * their stain, Frigate's hull letters) only an exact tie against the
         * earlier one. GPUs break such ties their own way: ANGLE on Metal
         * tile by tile and frame by frame (#261, Bunker II's holes in blocks),
         * the Quest along the letters' edges (Frigate's "06", N64 art, user
         * 2026-11-19; written depth since v0.5.10), the PC not at all. Pushed
         * back by the offset, the written depth leaves the next decal the same
         * margin it has over its wall.
         */
        if (current_depth_mask) glDepthMask(GL_FALSE);
        gevr_draw_range(first, count);
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
        glDepthMask(GL_TRUE);
        glPolygonOffset(0.0f, 0.0f);
        if (decalPull != 0.0f) gevr_set_decal_bias(0.0f);   /* the surface itself */
        gevr_draw_range(first, count);
        if (s_decalMode == 1) glPolygonOffset(s_decalA, s_decalB);   /* as set_depth_mode left it */
        else glPolygonOffset(-2.0f, -2.0f);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        if (!current_depth_mask) glDepthMask(GL_FALSE);
        if (decalPull != 0.0f) {
            gevr_set_decal_bias(0.0f);
            s_uniCacheValid = false;
        }
        return;
    }

    if (gevrFadeDepthAlpha < 255 && gevrHouseFadeNoDepth) {
        gevr_draw_range(first, count);   /* colour only (gevrHouseFadeNoDepth) */
        return;
    }
    if (gevrFadeDepthAlpha < 255 && s_opaqueDepthWrite && s_curPrg && s_curPrg->opaque_depth_pass_location >= 0) {
        /*
         * A model fading at range (VR_FADE_DEPTH): its solid pixels' depth
         * first, then its colour where it is the nearest surface. One draw
         * holds a whole CCTV, whose faces blended in list order without it:
         * a far side over the near one, and its top came and went as you
         * walked up (Bunker II, user 2026-10-30). Same program and vertices,
         * so the colour pass meets the depth it wrote (LEQUAL).
         */
        gevr_opaque_depth_after_blend(first, count);
        glDepthFunc(GL_LEQUAL);
        gevr_draw_range(first, count);
        glDepthFunc(s_depthArgs[3] || (s_depthZmode & GEVR_ZMODE_PULL_MASK) ? GL_LEQUAL : GL_LESS);   /* as set_depth_mode left it */
        return;
    }

    if (s_painter) {
        /*
         * A painter's section (GEVR_ZMODE_PAINTER, gevr_model.h): the N64 drew
         * these layers without depth, each over the last. The watch's dial goes
         * over its raised bezel ring (#440); depth-tested, the ring hid the dial
         * and showed its whole picture. The colour first, against what was there
         * before and the earlier layers' pushed depth, writing none; then the
         * depth alone, pushed back by the section's reach: a later layer up to
         * that far behind an earlier one still lands on it, and what comes after
         * the section is hidden by the watch.
         */
        gevr_draw_range(first, count);
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
        glDepthMask(GL_TRUE);
        gevr_set_decal_bias(-gfx_decal_proj_z * s_painterReach);   // pushed away
        gevr_draw_range(first, count);
        gevr_set_decal_bias(0.0f);
        s_uniCacheValid = false;   /* the pass wrote the bias */
        glDepthMask(GL_FALSE);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        return;
    }
    gevr_draw_range(first, count);
    gevr_opaque_depth_after_blend(first, count);

}

static void gevr_opaque_depth_after_blend(GLint first, GLsizei count)
{
    if (!s_opaqueDepthWrite || !s_curPrg || s_curPrg->opaque_depth_pass_location < 0) {
        return;
    }

    // Some model textures are cutouts in a translucent display list. Writing
    // depth during the color draw would also let clear and glass pixels hide
    // geometry. Only pixels whose final combiner alpha is opaque do so.
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    glDepthMask(GL_TRUE);
    glUniform1i(s_curPrg->opaque_depth_pass_location, gevrFadeDepthAlpha);
    gevr_draw_range(first, count);
    glUniform1i(s_curPrg->opaque_depth_pass_location, 0);
    glDepthMask(GL_FALSE);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
}

// ============================================================================
// VR - the in-between frame's redraw (issue #53)
// ============================================================================
/*
 * The game draws at 60 Hz and the display runs at 72 or 90. On the XR frames
 * between game frames the pump handed the compositor the last image again,
 * and it turns that to the head's new orientation only: the gun and hands,
 * leaning and anything near showed double - "reprojection ghosting" at a 12 Hz
 * beat at 72 Hz, 30 at 90 (issue #53). Perfect Dark VR draws a game frame for
 * every XR frame; GoldenEye's engine counts whole 60 Hz ticks and can't (and
 * gepc-ref parked running it faster). Instead the eye pass's draws are kept,
 * as the scope keeps the world's, and an in-between frame draws them again
 * from the head's new pose: the vertex shader's uReproj branch takes each
 * vertex back to the game frame's camera space and through the head's move
 * since (vr_openxr.cpp gevrVrRedrawDelta). Everything stays where it was in
 * the world; what moves on its own still moves at 60 Hz. (No depth range is
 * kept: fast3d never sets one here, and GLES has no glDepthRange for the
 * loader's fallback - calling it crashed.) The vertex ring's
 * segment isn't written again before the next game frame, whose fence then
 * covers these reads too.
 */
struct GevrEyeDraw {
    struct ShaderProgram* prg;
    GLint first;
    GLsizei count;
    bool lineMode;
    GLuint tex[2];
    bool linear[2];
    bool depth[4];
    uint16_t zmode;
    bool alpha[2];
    bool decalZ;
    bool gunDecal;
    bool decalDepth;
    float decalPull;
    float painterReach;   // GEVR_ZMODE_PAINTER's push (s_painterReach)
    bool isMenu;
    bool mrRoom;
    bool isRoomGeom;
    int8_t hand;       // the controller it follows (gunfire.c gevrHandTag), 2 the body, or -1: the world
    GLint viewport[4];
    GLint scissor[4];
    uint32_t mesh;     // a static mesh's draw: 1 + its s_eyeMeshes entry; 0 the vertex ring
    uint32_t volumetric; // a volumetric smoke/explosion batch: 1 + s_eyeVolBatches entry
    uint8_t faded;     // 255 minus gevrFadeDepthAlpha: 0 a draw that does not fade
    bool clearDepthBefore;   // G_CLEAR_DEPTH_EXT before this draw (flat viewmodels on their own depth)
    uint32_t optic;    // a pack optic's lens: 1 + its s_eyeOptics entry (gevr_modoptic_render.inc.h)
    uint8_t dlMask;    // dynamic lights (#386): the room's mask, its set (gevrDlightGetSet) and that set's gen
    int8_t dlSet;
    uint32_t dlGen;
    uint32_t interp;       // what moves on its own (gevr_interp.h): 1 + its first vertex's slot in s_interpSlots, 0 none
    uint32_t interpFloat;  // its first vertex's floats in s_interpFloats
    uint16_t meshSlot;     // a static mesh's slot (its whole matrix), 0 none
    int16_t meshSkin;      // a skinned mesh's bones (gevrInterpSkin), 0 none
    uint8_t view;          // its view (gevr_cur_view), GEVR_VIEW_NONE outside a views frame
    bool envWorld;         // a world draw the house's room depth may hide (gevr_env_apply)
    uint8_t portal;        // a house breach's stencil mode (s_portalMode, GEVR_PORTAL_*)
};

static std::vector<GevrEyeDraw> s_eyeDraws;
/*
 * Frames between game ticks (gevr_interp.h, docs/high-refresh.md): the kept
 * draws' vertices that belong to something moving, as the game frame drew them,
 * and each one's slot. A redraw writes them again where the slot has moved to
 * since (gevr_interp_rewrite), into fresh space in the frame's ring segment.
 */
static float s_eyePresentDelta[16] = { 1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1 };
static uint32_t s_eyeKept, s_eyeMerged;   // gevr_eye_keep: per second, Show stats / profile traces
static uint32_t s_eyeApart, s_eyeApartMesh;   // ... kept apart only by the interpolator's slots (meshes)
extern "C" int VrShowStats;                 // vr_input.cpp: the stats readout is on
struct GevrEyeMesh {
    GLuint vao;
    struct GfxMeshDrawParams params;
};
static std::vector<GevrEyeMesh> s_eyeMeshes;
#include "gevr_modoptic.h"
struct GevrEyeOptic { GevrOpticSurface surface; GLuint scene; };
static std::vector<GevrEyeOptic> s_eyeOptics;   // pack optics' lenses this frame (gevr_modoptic_render.inc.h)
static uint32_t s_eyeKeepMesh;   // gfx_opengl_draw_mesh: the draw gevr_eye_keep keeps
static void gevr_eye_proj_times(const float* delta, float M[16]);

// gfx_pc.cpp gfx_run, around the stereo eye pass
void gfx_vr_eye_record(bool on, const float* proj, bool invert_y, const float* presentation)
{
    gevr_mesh_settle();
    if (on) {
        s_eyeDraws.clear();
        s_eyeOptics.clear();
        s_eyeMeshes.clear();
        s_eyeVolBatches.clear();
        s_interpFloats.clear();
        s_interpSlots.clear();
        ++s_eyeRecGen;   // a new recording: its rewrites are written anew (gevr_interp_rewrite)
        s_eyeReady = false;
        s_eyeSpilled = false;
        s_eyeClearDepth = false;
        s_eyeHand = -1;
        s_eyePresentationPrograms.clear();
        s_uniCacheValid = false;
        s_eyePresent = presentation && proj && !invert_y && fabsf(proj[0]) > 1e-6f && fabsf(proj[5]) > 1e-6f;
        s_viewMode = false;
        // needs the mapped ring (each draw's vertices stay put) and the plain y
        s_eyeRec = proj != NULL && s_pmPtr != NULL && !invert_y
                && fabsf(proj[0]) > 1e-6f && fabsf(proj[5]) > 1e-6f;
        if (s_eyeRec || s_eyePresent) {
            memcpy(s_eyeProj, proj, sizeof(s_eyeProj));   // row-vector rows = GL columns
            s_eyeHeadP[0] = proj[0];
            s_eyeHeadP[1] = proj[5];
            if (s_eyePresent) {
                memcpy(s_eyePresentDelta, presentation, sizeof(s_eyePresentDelta));
                gevr_eye_proj_times(presentation, s_eyePresentationVP);
            }
        }
    } else {
        s_eyeReady = s_eyeRec && !s_eyeSpilled && !s_eyeDraws.empty();
        static uint32_t records;
        if (++records >= 72) {
            if (VrShowStats || gevrFrameTimingTracing())
                vr_log("eye-merge: %u draws kept, %u joined to the one before, %u apart only by slot (%u meshes) in %u records",
                       s_eyeKept, s_eyeMerged, s_eyeApart, s_eyeApartMesh, records);
            records = s_eyeKept = s_eyeMerged = s_eyeApart = s_eyeApartMesh = 0;
        }
        s_eyeRec = false;
        s_eyePresent = false;
        for (struct ShaderProgram* p : s_eyePresentationPrograms) {
            glUseProgram(p->opengl_program_id);
            glUniform1i(p->reprojLocation, 0);
        }
        if (s_curPrg) glUseProgram(s_curPrg->opengl_program_id);
        s_uniCacheValid = false;
    }
}

// gfx_pc.cpp: VR_HAND_DRAW, what follows a controller, 2 the body (gevr_bodyslots.c), -1 the world again
void gfx_vr_eye_hand(int ctrl)
{
    gevr_mesh_settle();
    // 3: fixed to the screen (a flat game's gun, gunfire.c gevrHandTag): not moved at all
    s_eyeHand = (ctrl >= 0 && ctrl <= 3) ? ctrl : -1;
}

bool gfx_vr_eye_replay_ready(void)
{
    return s_eyeReady;
}

/*
 * A flat game's frame, kept for the screen's refreshes between game frames (#274: a 144 or
 * 180 Hz monitor over the 60 Hz game; gfx_pc.cpp gfx_flat_redraw_frame). The eye pass's
 * record, for the one view the flat pass draws. proj: the game's projection. A target drawn
 * upside down holds -y, which is the projection with its y row negated: the redraw's
 * rebuilding (y / P11) and its projecting again then both come out that way up.
 */
/*
 * The staged ring on a GL without a mapped one, other than the Vision Pro's
 * (s_stageAlways): made when a flat frame wants frames between ticks and let go
 * when it no longer does, so with high refresh off or at 60 Hz such a build
 * draws as before 0.5.35 (glBufferData per draw, nothing kept, no ring
 * memory). gfx_pc.cpp calls it before a frame's first draw.
 */
/* The draws the last recording kept, after joining (gevr_eye_keep): what each
 * replay of it issues. A test's burst logs it (flat_render.cpp), and the capture
 * holds it to the control's: interpolating must not split draws (#394). */
extern "C" unsigned gfx_opengl_kept_draws(void)
{
    return (unsigned)s_eyeDraws.size();
}

extern "C" void gfx_opengl_staged_ring_want(bool want)
{
    if (s_stageAlways || s_stageSegment == 0 || want == s_stageRing) return;
    if (want) {
        s_pmPtr = (uint8_t *)malloc((size_t)s_stageSegment * GEVR_PM_SEGMENTS);
        if (s_pmPtr == NULL) {
            s_stageSegment = 0;   // no memory for it: as before, for good
            sysLogPrintf(LOG_WARNING, "GL: no memory for the staged vertex ring: frames between ticks off");
            return;
        }
        s_stageRing = true;
        s_pmSegSize = s_stageSegment;
    } else {
        free(s_pmPtr);
        s_pmPtr = NULL;
        s_stageRing = false;
        s_pmSegSize = 0;
        for (int i = 0; i < GEVR_PM_SEGMENTS; i++) {
            if (s_stageVbo[i]) glDeleteBuffers(1, &s_stageVbo[i]);
            s_stageVbo[i] = 0;
        }
        glBindBuffer(GL_ARRAY_BUFFER, opengl_vbo);
    }
    for (int i = 0; i < GEVR_PM_SEGMENTS; i++) s_stageUsed[i] = s_stageUploaded[i] = s_stageCap[i] = 0;
    s_pmSeg = -1;
    s_pmOff = 0;
    s_pmFrame = 0xffffffffu;
    s_eyeSeg = s_scopeSeg = s_replaySeg = -1;
    s_eyeReady = false;   // nothing kept from the other way
    sysLogPrintf(LOG_NOTE, "GL: staged vertex ring %s", want ? "on (frames between ticks)" : "off");
}

void gfx_flat_record(bool on, const float* proj, bool invert_y, const float* presentation)
{
    gevr_mesh_settle();
    if (on) {
        s_eyeDraws.clear();
        s_eyeOptics.clear();
        s_eyeMeshes.clear();
        s_eyeVolBatches.clear();
        s_interpFloats.clear();
        s_interpSlots.clear();
        ++s_eyeRecGen;   // a new recording: its rewrites are written anew (gevr_interp_rewrite)
        s_eyeReady = false;
        s_eyeSpilled = false;
        s_eyeClearDepth = false;
        s_eyeHand = -1;
        s_eyePresentationPrograms.clear();
        s_uniCacheValid = false;
        s_flatRec = s_eyeRec = proj != NULL && s_pmPtr != NULL && fabsf(proj[0]) > 1e-6f && fabsf(proj[5]) > 1e-6f;
        s_viewMode = s_eyeRec && presentation == NULL && s_viewModeWanted;
        s_eyePresent = s_eyeRec && (presentation != NULL || s_viewMode);
        if (s_eyeRec) {
            memcpy(s_eyeProj, proj, sizeof(s_eyeProj));
            if (invert_y) {
                for (int c = 0; c < 4; c++) s_eyeProj[c * 4 + 1] = -s_eyeProj[c * 4 + 1];
            }
            s_eyeHeadP[0] = s_eyeProj[0];
            s_eyeHeadP[1] = s_eyeProj[5];
            if (presentation != NULL) {
                memcpy(s_eyePresentDelta, presentation, sizeof(s_eyePresentDelta));
                gevr_eye_proj_times(presentation, s_eyePresentationVP);
            }
            // each view's own projection, as the game gave it (gevr_interp.h)
            for (int v = 0; v <= GEVR_VIEW_NONE; v++) {
                float* P = s_viewProj[v];
                if (v == GEVR_VIEW_NONE || !gevrInterpViewProjection(v, P) || fabsf(P[0]) < 1e-6f || fabsf(P[5]) < 1e-6f) {
                    memcpy(P, proj, sizeof(s_viewProj[v]));
                }
                if (invert_y) {
                    for (int c = 0; c < 4; c++) P[c * 4 + 1] = -P[c * 4 + 1];
                }
                gevr_proj_times(P, s_viewMove[v], s_viewVP[v]);
            }
        }
    } else {
        s_eyeReady = s_eyeRec && !s_eyeSpilled && !s_eyeDraws.empty();
        s_eyeRec = s_flatRec = false;
        s_eyePresent = false;
        for (struct ShaderProgram* p : s_eyePresentationPrograms) {
            glUseProgram(p->opengl_program_id);
            glUniform1i(p->reprojLocation, 0);
        }
        if (s_curPrg) glUseProgram(s_curPrg->opengl_program_id);
        s_uniCacheValid = false;
    }
}

/*
 * flat_headset.c: each view's camera move for the frame about to be kept (the tick's,
 * before gfx_flat_record) or redrawn (before gfx_flat_redraw_frame): moves[v] when
 * bit v of mask is set, else the view stays as the game frame drew it. NULL: no
 * views frame (one mouse-turned view, or nothing between ticks).
 */
void gfx_flat_view_moves(const float* moves, unsigned mask)
{
    static const float kId[16] = { 1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1 };
    s_viewModeWanted = moves != NULL;
    for (int v = 0; v <= GEVR_VIEW_NONE; v++) {
        const bool have = moves != NULL && v < GEVR_VIEW_NONE && ((mask >> v) & 1u);
        memcpy(s_viewMove[v], have ? moves + v * 16 : kId, sizeof(s_viewMove[v]));
        gevr_proj_times(s_viewProj[v], s_viewMove[v], s_viewVP[v]);
    }
}

// whether the frame kept last is moved per view (gfx_pc.cpp, the redraw)
bool gfx_flat_view_mode(void)
{
    return s_viewMode;
}

// gfx_pc.cpp: whether gfx_vr_eye_record would keep this pass (s_eyeRec's test)
bool gfx_vr_eye_record_possible(const float* proj, bool invert_y)
{
    return proj != NULL && s_pmPtr != NULL && !invert_y && fabsf(proj[0]) > 1e-6f && fabsf(proj[5]) > 1e-6f;
}

// gfx_pc.cpp, around the early tick's eye pass: keep its draws without drawing them
void gfx_vr_eye_record_only(bool on)
{
    gevr_mesh_settle();
    s_eyeRecordOnly = on;
}

/*
 * Two draws in a row with the same captured state over contiguous vertices
 * are one draw: the replay issues it once (each draw call costs the driver its
 * state validation, and the replay runs twice a game frame at 120 Hz).
 * Primitive order is kept, so blending and depth resolve as before. On Dam
 * while turning, 15-20% of the eye pass's draws were static-mesh pieces of
 * one buffer whose parameters differed only in their culling bounds, which
 * the replay never reads (culling happened at the record). Not the decal
 * passes (stencil bands, per draw), a cutout program's opaque-depth pass
 * (colour then depth, per draw), skinned meshes or lines.
 */
static bool gevr_eye_draw_joins(const GevrEyeDraw& a, const GevrEyeDraw& b, bool slots = true)
{
    if (a.optic || b.optic || a.volumetric || b.volumetric || a.envWorld != b.envWorld || a.portal != b.portal || a.lineMode || b.lineMode || b.clearDepthBefore || a.first + a.count != b.first || a.prg != b.prg
        || a.prg->opaque_depth_pass_location >= 0
        || a.decalZ || b.decalZ || a.decalDepth || b.decalDepth
        || a.gunDecal != b.gunDecal || a.decalPull != b.decalPull || a.painterReach != b.painterReach
        || a.isMenu != b.isMenu || a.mrRoom != b.mrRoom || a.isRoomGeom != b.isRoomGeom || a.hand != b.hand || a.zmode != b.zmode
        || a.dlMask != b.dlMask || a.dlGen != b.dlGen
        || a.tex[0] != b.tex[0] || a.tex[1] != b.tex[1]
        || a.linear[0] != b.linear[0] || a.linear[1] != b.linear[1]
        || a.alpha[0] != b.alpha[0] || a.alpha[1] != b.alpha[1]
        || memcmp(a.depth, b.depth, sizeof(a.depth)) != 0
        || memcmp(a.viewport, b.viewport, sizeof(a.viewport)) != 0
        || memcmp(a.scissor, b.scissor, sizeof(a.scissor)) != 0
        || a.view != b.view
        || (slots && ((a.interp != 0) != (b.interp != 0) || a.meshSlot != b.meshSlot))
        || (slots && a.interp && (b.interp != a.interp + (uint32_t)a.count ||
                         b.interpFloat != a.interpFloat + (uint32_t)a.count * (uint32_t)a.prg->num_floats))) {
        return false;
    }
    if (!a.mesh && !b.mesh) {
        return true;   // the vertex ring
    }
    if (!a.mesh || !b.mesh) {
        return false;
    }
    const GevrEyeMesh& ma = s_eyeMeshes[a.mesh - 1];
    const GevrEyeMesh& mb = s_eyeMeshes[b.mesh - 1];
    if (ma.vao != mb.vao || ma.params.skinned || mb.params.skinned) {
        return false;
    }
    // everything but the bounds (lo, hi), up to the skin palette
    const size_t lo = offsetof(GfxMeshDrawParams, lo), past = offsetof(GfxMeshDrawParams, cull);
    const size_t end = offsetof(GfxMeshDrawParams, palette);
    const char* pa = (const char*)&ma.params;
    const char* pb = (const char*)&mb.params;
    return memcmp(pa, pb, lo) == 0 && memcmp(pa + past, pb + past, end - past) == 0;
}

static void gevr_eye_keep(GLint first, GLsizei count, bool lineMode)
{
    // not the HUD captures, which draw into their own targets
    if (s_curPrg == NULL || gForceFlatShaderForMenu || (gVrFlatPass && !s_flatRec)) {
        return;
    }
    // a flat game: only what goes to the screen itself, not a capture's own target
    if (s_flatRec && current_framebuffer != 0) {
        return;
    }
    if (!s_eyeKeepMesh) {
        s_eyeSeg = s_pmSeg;
        s_eyeNeed = s_pmOff - gevr_pm_base();
    }
    GevrEyeDraw d = {};
    d.prg = s_curPrg;
    d.first = first;
    d.count = count;
    d.lineMode = lineMode;
    for (int t = 0; t < 2; t++) {
        d.tex[t] = s_boundTex[t];
        d.linear[t] = current_textures_linear_filter[t];
    }
    memcpy(d.depth, s_depthArgs, sizeof(d.depth));
    d.zmode = s_depthZmode;
    d.alpha[0] = s_alphaArgs[0];
    d.alpha[1] = s_alphaArgs[1];
    d.decalZ = gevr_band_decal();   // a room's decals take the reach pass, impacts and guns the band
    d.gunDecal = gevrGunDl;  // a hand-held model's decals take the narrow band
    d.decalDepth = gevrRoomDl && s_isDecal;
    d.decalPull = 0.0f;
    d.painterReach = s_painterReach;
    d.isMenu = vr_dl_is_pause_or_menu;
    d.mrRoom = s_mrRoomPass;
    d.isRoomGeom = gevrRoomDl;
    d.hand = (int8_t)s_eyeHand;
    memcpy(d.viewport, s_curViewport, sizeof(d.viewport));
    memcpy(d.scissor, s_curScissor, sizeof(d.scissor));
    d.mesh = s_eyeKeepMesh;
    d.volumetric = 0;
    d.envWorld = s_envWorldDraw;
    d.portal = s_portalMode;
    d.faded = (uint8_t)(255 - gevrFadeDepthAlpha);
    d.clearDepthBefore = s_eyeClearDepth;
    d.dlGen = gevr_dl_live_gen();
    d.dlMask = d.dlGen ? gevrDlMask : 0;
    d.dlSet = (int8_t)gevrDlSetId;
    d.interp = s_keepInterp;
    d.interpFloat = s_keepInterpFloat;
    d.meshSlot = d.mesh ? s_interpMeshSlot : 0;
    d.meshSkin = d.mesh ? (int16_t)s_interpMeshSkin : 0;
    d.view = (uint8_t)gevr_cur_view();
    s_eyeClearDepth = false;
    ++s_eyeKept;
    if (!s_eyeDraws.empty() && gevr_eye_draw_joins(s_eyeDraws.back(), d)) {
        GevrEyeDraw& prev = s_eyeDraws.back();
        prev.count += d.count;
        if (d.mesh) {
            GfxMeshDrawParams& joined = s_eyeMeshes[prev.mesh - 1].params;
            const GfxMeshDrawParams& piece = s_eyeMeshes[d.mesh - 1].params;
            for (int k = 0; k < 3; k++) {
                joined.lo[k] = std::min(joined.lo[k], piece.lo[k]);
                joined.hi[k] = std::max(joined.hi[k], piece.hi[k]);
            }
            if (s_eyeMeshes.size() == d.mesh) s_eyeMeshes.pop_back();
        }
        ++s_eyeMerged;
        return;
    }
    if ((VrShowStats || gevrFrameTimingTracing()) && !s_eyeDraws.empty()
        && gevr_eye_draw_joins(s_eyeDraws.back(), d, false)) {   // what the slots alone keep apart
        ++s_eyeApart;
        if (d.mesh) ++s_eyeApartMesh;
    }
    s_eyeDraws.push_back(d);
}

/* Keep the redraw's cached drawing boxes identical to the restored GL state. */
static void gevr_eye_capture_restored(const GLint vp[4], const GLint scissor[4])
{
    memcpy(s_curViewport, vp, sizeof(s_curViewport));
    memcpy(s_curScissor, scissor, sizeof(s_curScissor));
}

/* projection x a move in the game frame's camera space */
static void gevr_proj_times(const float* P, const float* delta, float M[16])
{
    for (int c = 0; c < 4; c++) {
        for (int r = 0; r < 4; r++) {
            float v = 0.0f;
            for (int k = 0; k < 4; k++) {
                v += P[k * 4 + r] * delta[c * 4 + k];
            }
            M[c * 4 + r] = v;
        }
    }
}

#include "gevr_modoptic_render.inc.h"

static void gevr_eye_proj_times(const float* delta, float M[16])
{
    gevr_proj_times(s_eyeProj, delta, M);
}

/*
 * Into the eye buffers already bound and cleared (gfx_pc.cpp
 * gfx_vr_redraw_frame). delta: the head's move from the game frame's pose,
 * in its camera space (view units), a GL matrix. hand0/hand1: each
 * controller's move in that space, or NULL, for what it holds: kept where it
 * was in the world, a gun lagged the hand every third frame at 90 Hz (user:
 * controller tracking not as smooth). body: what sits on the body (the body
 * slots' weapons), which goes with the head's position but not its turn.
 */
/* GoldenEye: static meshes (gfx_opengl_draw_mesh) - the batch's floats for the bound mesh variant */
static void gevr_mesh_uniforms(const struct ShaderProgram* prg, const struct GfxMeshDrawParams* p, bool* paletteBound)
{
    const bool made = s_skinPaletteBuffer == 0;
    if (made) glGenBuffers(1, &s_skinPaletteBuffer);
    // BindBufferBase also binds the generic UBO target used by BufferData.
    // Only a controlled replay pass can retain ownership across calls.
    if (made || paletteBound == NULL || !*paletteBound) {
        glBindBufferBase(GL_UNIFORM_BUFFER, 0, s_skinPaletteBuffer);
        if (paletteBound != NULL) *paletteBound = true;
    }
    if (made || (p->skinned && (!s_skinPaletteUploaded ||
        memcmp(s_skinPaletteRows, p->palette.rows, sizeof(s_skinPaletteRows)) != 0))) {
        glBufferData(GL_UNIFORM_BUFFER, sizeof(p->palette.rows), p->palette.rows, GL_STREAM_DRAW);
        memcpy(s_skinPaletteRows, p->palette.rows, sizeof(s_skinPaletteRows));
        s_skinPaletteUploaded = true;
    }
    // Uniform values belong to each mesh program. Capture/replay supplies owned
    // parameters; comparing values avoids repeatedly uploading the same room,
    // instance palette and lighting once for every material draw.
    auto &cache = s_meshDrawUniforms[prg];
    const auto &old = cache.params;
    auto changed = [&](const auto &a, const auto &b) { return !cache.valid || memcmp(&a,&b,sizeof(a)) != 0; };
    if (prg->meshValidLocation >= 0 && changed(p->palette.valid,old.palette.valid)) glUniform2uiv(prg->meshValidLocation, 1, p->palette.valid);
    if (prg->meshLitLocation >= 0 && changed(p->lit,old.lit)) glUniform1i(prg->meshLitLocation, p->lit);
    if (prg->meshTintLocation >= 0 && changed(p->authored_color,old.authored_color)) glUniform1i(prg->meshTintLocation, p->authored_color);
    if (prg->meshAmbientLocation >= 0 && changed(p->ambient,old.ambient)) glUniform3fv(prg->meshAmbientLocation, 1, p->ambient);
    if (prg->meshNumLightsLocation >= 0 && changed(p->num_lights,old.num_lights)) glUniform1i(prg->meshNumLightsLocation, p->num_lights);
    if (p->num_lights) {
        const bool more = p->num_lights > old.num_lights;
        if (prg->meshLightDirLocation >= 0 && (more || changed(p->light_dir,old.light_dir))) glUniform3fv(prg->meshLightDirLocation, p->num_lights, &p->light_dir[0][0]);
        if (prg->meshLightColorLocation >= 0 && (more || changed(p->light_color,old.light_color))) glUniform3fv(prg->meshLightColorLocation, p->num_lights, &p->light_color[0][0]);
    }
    if (prg->meshFogLocation >= 0 && changed(p->fog,old.fog)) glUniform4fv(prg->meshFogLocation, 1, p->fog);
    if (prg->meshFogParamsLocation >= 0 && (changed(p->fog_mul,old.fog_mul) || changed(p->fog_offset,old.fog_offset) ||
        changed(p->fog_enabled,old.fog_enabled) || changed(p->fog_linear,old.fog_linear)))
        glUniform4f(prg->meshFogParamsLocation, p->fog_mul, p->fog_offset, p->fog_enabled, p->fog_linear);
    if (prg->meshFogEyeLocation >= 0 && changed(p->fog_radial,old.fog_radial)) glUniform4fv(prg->meshFogEyeLocation, 1, p->fog_radial);
    if(prg->meshWoundCountLocation>=0 && changed(p->num_wounds,old.num_wounds))
        glUniform1i(prg->meshWoundCountLocation,p->num_wounds);
    if(prg->meshWoundLocation>=0 && p->num_wounds && changed(p->wounds,old.wounds))
        glUniform4fv(prg->meshWoundLocation,GEVR_SKIN_WOUNDS,&p->wounds[0][0]);
    if(prg->meshNormalTexLocation>=0 && changed(p->normal_tex1,old.normal_tex1))
        glUniform1i(prg->meshNormalTexLocation,p->normal_tex1);
    if(prg->meshNormalAxisLocation>=0 && p->normal_tex1 && (!cache.valid || !old.normal_tex1 || changed(p->normal_axis,old.normal_axis)))
        glUniform3fv(prg->meshNormalAxisLocation,4,&p->normal_axis[0][0]);
    if (prg->meshMPLocation >= 0 && changed(p->mp,old.mp)) glUniformMatrix4fv(prg->meshMPLocation, 1, GL_FALSE, p->mp);
    for (int t = 0; t < 2; t++) {
        if (prg->meshTexLocation[t] >= 0 && changed(p->tex[t],old.tex[t])) glUniform4fv(prg->meshTexLocation[t], 1, p->tex[t]);
        if (prg->meshTexRotationLocation[t] >= 0 && changed(p->tex_rotation[t],old.tex_rotation[t])) {
            const float *r = p->tex_rotation[t];
            glUniform2f(prg->meshTexRotationLocation[t], r[0] == 0 && r[1] == 0 ? 1 : r[0], r[1]);
        }
    }
    for (int j = 0; j < p->num_inputs && j < GFX_MESH_MAX_INPUTS; j++) {
        const bool more = j >= old.num_inputs;
        if (prg->meshInSelLocation[j] >= 0 && (more || changed(p->in_sel[j],old.in_sel[j]))) glUniformMatrix4fv(prg->meshInSelLocation[j], 1, GL_FALSE, p->in_sel[j]);
        if (prg->meshInConstLocation[j] >= 0 && (more || changed(p->in_const[j],old.in_const[j]))) glUniform4fv(prg->meshInConstLocation[j], 1, p->in_const[j]);
    }
    // The shared UBO owns its own palette snapshot; only validity bits are
    // uniforms. Avoid copying all 64 matrices into every program's cache.
    memcpy(&cache.params, p, offsetof(GfxMeshDrawParams, palette));
    memcpy(cache.params.palette.valid, p->palette.valid, sizeof(p->palette.valid));
    cache.valid = true;
}

/*
 * gfx_sp_tri1's far reject while a mesh variant draws: a triangle past the
 * squashed far plane at all three corners is dropped on the CPU, and depth
 * clamp would draw it at the far plane. With clip distances the shader drops
 * it (DAB's way); without them depth clamp is off for the draw, so what lies
 * past that plane, 3.3 times the game's far distance, is clipped instead.
 */
static void gevr_mesh_clip(bool on)
{
    if (s_meshClipDistance) {
        if (on) glEnable(GL_CLIP_DISTANCE0); else glDisable(GL_CLIP_DISTANCE0);
    } else if (GLAD_GL_ARB_depth_clamp) {
        if (on) glDisable(GL_DEPTH_CLAMP); else glEnable(GL_DEPTH_CLAMP);
    }
}

static void gevr_mesh_cull(int mode)
{
    if (!mode) { glDisable(GL_CULL_FACE); return; }
    glEnable(GL_CULL_FACE);
    glFrontFace(mode < 0 ? GL_CW : GL_CCW);
    glCullFace(abs(mode) == 1 ? GL_BACK : GL_FRONT);
}

/* Bind the destination array before changing programs: unloading a ring
 * program disables attributes on the currently bound VAO. The caller resets
 * attribs after every shader load so mesh attributes are repaired once. */
static void gevr_replay_vao(GevrReplayBindings& state, GLuint vao, bool mesh)
{
    if (!state.haveVao || state.vao != vao) {
        glBindVertexArray(vao);
        state.vao = vao;
        state.attribs = 0;
    }
    if (!state.haveVao || state.mesh != mesh) {
        gevr_mesh_clip(mesh);
        if (!mesh) glBindBuffer(GL_ARRAY_BUFFER, state.ring ? state.ring : opengl_vbo);
    }
    if (!mesh && (!state.haveCull || state.cull != 0)) {
        gevr_mesh_cull(0);
        state.cull = 0;
        state.haveCull = true;
    }
    state.haveVao = true;
    state.mesh = mesh;
    s_drawElements = mesh;
}

static void gevr_replay_mesh(GevrReplayBindings& state, const ShaderProgram* prg,
                             const GfxMeshDrawParams* params, int cull)
{
    const GLuint attribs = params->skinned ? 15u : 3u;
    for (GLuint a = state.attribs; a < attribs; a++) glEnableVertexAttribArray(a);
    state.attribs = attribs;
    gevr_mesh_uniforms(prg, params, &state.paletteBound);
    if (!state.haveCull || state.cull != cull) {
        gevr_mesh_cull(cull);
        state.cull = cull;
        state.haveCull = true;
    }
}

static void gevr_replay_clear_depth(void)
{
    const GLboolean scissorWasOn = glIsEnabled(GL_SCISSOR_TEST);
    glDisable(GL_SCISSOR_TEST);
    glDepthMask(GL_TRUE);
    glStencilMask(0xff);
    glClear(GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    glDepthMask(current_depth_mask ? GL_TRUE : GL_FALSE);
    if (scissorWasOn) glEnable(GL_SCISSOR_TEST);
}

/*
 * Frames between game ticks (gevr_interp.h): each kept draw of something that has
 * moved since the game frame drew it, written again where it is now
 * (gevrInterpRedrawFix, in the frame's eye space), into the frame's ring segment
 * after what the frame wrote, so the GPU never reads a vertex being rewritten and
 * the segment's fence covers it. s_interpFirst[i]: draw i's new first, -1 as kept.
 * Returns the bytes of the segment the replay reads.
 */
static std::vector<GLint> s_interpFirst;
static std::vector<uint8_t> s_interpMoved;
static uint32_t s_interpRewritten = 0xffffffffu, s_interpRewrittenGen;
static GLsizeiptr s_interpRewriteNeed;
static GLsizeiptr gevr_interp_rewrite(void)
{
    // Once a refresh: the second eye of an emulated multiview replay (Vision Pro), or
    // any pass drawing the same refresh again, reads the same rewrite.
    const uint32_t serial = gevrInterpRedrawSerial();
    if (serial == s_interpRewritten && s_interpRewrittenGen == s_eyeRecGen && s_interpFirst.size() == s_eyeDraws.size()) {
        return s_interpRewriteNeed;
    }
    s_interpRewritten = serial;
    s_interpRewrittenGen = s_eyeRecGen;
    s_interpFirst.assign(s_eyeDraws.size(), -1);
    GLsizeiptr need = s_eyeNeed;
    s_interpRewriteNeed = need;
    if (s_interpSlots.empty() || s_pmPtr == NULL || s_eyeSeg < 0 || s_pmSeg != s_eyeSeg || gevrInterpRedrawMoving() == 0) {
        return need;
    }
    const GLsizeiptr base = gevr_pm_base(), end = (GLsizeiptr)(s_pmSeg + 1) * s_pmSegSize;
    // what moves, and room for all of it: a segment that cannot hold every moved draw
    // leaves them all as the frame drew them (the refresh as a still), never a prop
    // half moved and half not
    s_interpMoved.assign(s_eyeDraws.size(), 0);
    GLsizeiptr total = 0;
    for (size_t i = 0; i < s_eyeDraws.size(); i++) {
        const GevrEyeDraw& d = s_eyeDraws[i];
        if (!d.interp || d.mesh || d.volumetric || d.prg == NULL) continue;
        const uint16_t* slots = &s_interpSlots[d.interp - 1];
        bool any = false;
        for (GLsizei v = 0; v < d.count && !any; v++) any = gevrInterpRedrawFix(slots[v]) != NULL;
        if (!any) continue;
        s_interpMoved[i] = 1;
        const GLsizeiptr stride = (GLsizeiptr)((size_t)d.prg->num_floats * sizeof(float));
        total += stride * (d.count + 1);   // its vertices and its alignment at most
    }
    if (total == 0) return need;
    if (s_pmOff + total > end) {
        static unsigned s_full;
        ++s_full;
        if (!(s_full & (s_full - 1)))   // the 1st, 2nd, 4th...
            sysLogPrintf(LOG_WARNING, "interp: a refresh's moved vertices outgrew the %d MB segment (%u so far): "
                         "drawn as the game frame placed them", (int)(s_pmSegSize >> 20), s_full);
        return need;
    }
    for (size_t i = 0; i < s_eyeDraws.size(); i++) {
        if (!s_interpMoved[i]) continue;
        const GevrEyeDraw& d = s_eyeDraws[i];
        // its view's projection, as the kept draws hold y (gfx_flat_record)
        const float* P = s_viewMode ? s_viewProj[d.view] : s_eyeProj;
        const float p00 = P[0], p11 = P[5], p22 = P[10], p32 = P[14];
        if (fabsf(p00) < 1e-6f || fabsf(p11) < 1e-6f) continue;
        const uint16_t* slots = &s_interpSlots[d.interp - 1];
        const size_t nf = (size_t)d.prg->num_floats;
        const GLsizeiptr stride = (GLsizeiptr)(nf * sizeof(float));
        const GLsizeiptr bytes = stride * d.count;
        const GLsizeiptr off = base + (s_pmOff - base + stride - 1) / stride * stride;
        float* out = (float*)(s_pmPtr + off);   // written, never read (write-combined memory)
        const float* in = &s_interpFloats[d.interpFloat];
        memcpy(out, in, (size_t)bytes);
        for (GLsizei v = 0; v < d.count; v++) {
            const float* f = gevrInterpRedrawFix(slots[v]);
            const float* q = in + (size_t)v * nf;
            const float wm1 = fabsf(q[3] - 1.0f);
            if (f == NULL || wm1 == 0.0f || wm1 == 7.0f || wm1 == 8.0f || wm1 == 9.0f) continue;   // HUD markers
            const float ex = q[0] / p00, ey = q[1] / p11, ez = -q[3];
            const float x = f[0] * ex + f[4] * ey + f[8] * ez + f[12];
            const float y = f[1] * ex + f[5] * ey + f[9] * ez + f[13];
            const float z = f[2] * ex + f[6] * ey + f[10] * ez + f[14];
            const float moved[4] = { p00 * x, p11 * y, p22 * z + p32, -z };
            memcpy(out + (size_t)v * nf, moved, sizeof(moved));
        }
        s_pmOff = off + bytes;
        if (s_stageRing) s_stageUsed[s_pmSeg] = s_pmOff - base;
        s_interpFirst[i] = (GLint)((off - base) / stride);
        need = s_pmOff - base;
    }
    s_interpRewriteNeed = need;
    return need;
}

/* A static mesh's matrix (model x projection, row vectors) moved by a slot's eye-space fix */
static void gevr_interp_fix_mesh(GfxMeshDrawParams* p, uint16_t slot, const float* f, int view)
{
    float p00, p11;
    gevrInterpSlotProjection(slot, &p00, &p11);
    if (p->invert_y) p11 = -p11;   // mp holds y as the target does
    const float* P = s_viewMode ? s_viewProj[view] : s_eyeProj;
    const float p22 = P[10], p32 = P[14];
    float e[3][4], m[3][4];
    for (int k = 0; k < 4; k++) {
        e[0][k] = p->mp[k * 4 + 0] / p00;
        e[1][k] = p->mp[k * 4 + 1] / p11;
        e[2][k] = -p->mp[k * 4 + 3];
    }
    for (int i = 0; i < 3; i++) {
        for (int k = 0; k < 4; k++) {
            float v = k == 3 ? f[12 + i] : 0.0f;
            for (int j = 0; j < 3; j++) v += f[j * 4 + i] * e[j][k];
            m[i][k] = v;
        }
    }
    for (int k = 0; k < 4; k++) {
        p->mp[k * 4 + 0] = p00 * m[0][k];
        p->mp[k * 4 + 1] = p11 * m[1][k];
        p->mp[k * 4 + 2] = p22 * m[2][k] + (k == 3 ? p32 : 0.0f);
        p->mp[k * 4 + 3] = -m[2][k];
    }
}

void gfx_vr_eye_replay(const float* delta, const float* hand0, const float* hand1, const float* body)
{
    gevr_mesh_settle();
    if (!s_eyeReady) {
        return;
    }

    float Ms[4][16];   // [0] the world (the head's move), [1] left, [2] right controller, [3] the body
    gevr_eye_proj_times(delta, Ms[0]);
    gevr_eye_proj_times(hand0 != NULL ? hand0 : delta, Ms[1]);
    gevr_eye_proj_times(hand1 != NULL ? hand1 : delta, Ms[2]);
    gevr_eye_proj_times(body != NULL ? body : delta, Ms[3]);

    // everything this changes, to put back as fast3d left it
    GLint prevVao = 0, depthFunc = GL_LEQUAL;
    GLint blendSrcRgb = GL_ONE, blendDstRgb = GL_ZERO, blendSrcA = GL_ONE, blendDstA = GL_ZERO;
    GLfloat offFactor = 0.0f, offUnits = 0.0f;
    GLboolean depthMask = GL_TRUE;
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &prevVao);
    glGetIntegerv(GL_DEPTH_FUNC, &depthFunc);
    glGetIntegerv(GL_BLEND_SRC_RGB, &blendSrcRgb);
    glGetIntegerv(GL_BLEND_DST_RGB, &blendDstRgb);
    glGetIntegerv(GL_BLEND_SRC_ALPHA, &blendSrcA);
    glGetIntegerv(GL_BLEND_DST_ALPHA, &blendDstA);
    glGetFloatv(GL_POLYGON_OFFSET_FACTOR, &offFactor);
    glGetFloatv(GL_POLYGON_OFFSET_UNITS, &offUnits);
    glGetBooleanv(GL_DEPTH_WRITEMASK, &depthMask);
    const GLboolean depthOn = glIsEnabled(GL_DEPTH_TEST);
    const GLboolean blendOn = glIsEnabled(GL_BLEND);
    const GLboolean offsetOn = glIsEnabled(GL_POLYGON_OFFSET_FILL);
    struct ShaderProgram* const prevPrg = s_curPrg;
    bool savedDepth[4], savedAlpha[2];
    memcpy(savedDepth, s_depthArgs, sizeof(savedDepth));
    memcpy(savedAlpha, s_alphaArgs, sizeof(savedAlpha));
    const uint16_t savedZmode = s_depthZmode;
    const bool savedMask = current_depth_mask, savedIsDecal = s_isDecal, savedDecalZ = s_decalZ;
    const bool savedOpaqueDepthWrite = s_opaqueDepthWrite;
    const uint8_t savedFade = gevrFadeDepthAlpha;
    const uint8_t savedPortal = s_portalMode;
    GLint savedViewport[4], savedScissor[4];
    memcpy(savedViewport, s_curViewport, sizeof(savedViewport));
    memcpy(savedScissor, s_curScissor, sizeof(savedScissor));

    if (opengl_vao) {
        glBindVertexArray(opengl_vao);
    }
    const GLsizeiptr ringNeed = gevr_interp_rewrite();   // what moves on its own, where it is now
    const GLuint ringVbo = gevr_ring_replay_vbo(s_eyeSeg, ringNeed);
    glBindBuffer(GL_ARRAY_BUFFER, ringVbo);

    static std::vector<struct ShaderProgram*> touched;
    touched.clear();
    struct ShaderProgram* bound = prevPrg;
    const GevrEyeDraw* last = NULL;
    int lastMenu = -1;
    int lastMrRoom = -1;
    int lastMrOcc = -1;
    int lastMove = -2;
    int lastView = -1;
    GLuint replayTex[2] = {};
    bool haveTexture[2] = {};
    int replayFilter[2] = { -1, -1 };
    GevrReplayBindings bindings;
    bindings.ring = ringVbo;
    GLint curScissor[4] = {};
    uint32_t nDraws = 0, nMeshes = 0, nMoved = 0, nPrograms = 0, nTextures = 0;   // Show stats
    bool haveScissor = false;
    auto applyReplayScissor = [&](const GevrEyeDraw& d) {
        GLint sc[4] = { d.scissor[0], d.scissor[1], d.scissor[2], d.scissor[3] };
        const GLint vx = d.viewport[0], vy = d.viewport[1], vw = d.viewport[2], vh = d.viewport[3];
        // a views frame: the draw's own view's camera move and projection
        const float* const M0 = s_viewMode ? s_viewVP[d.view] : Ms[0];
        const float* const headP = s_viewMode ? s_viewProj[d.view] : s_eyeHeadP;
        const float* const move = s_viewMode ? s_viewMove[d.view] : delta;
        const float hp0 = headP[0], hp1 = s_viewMode ? headP[5] : headP[1];
        /* Flat high-refresh redraws (#274) rotate world draws by delta while keeping
         * GL_SCISSOR_TEST on (#337); shift sub-viewport portal scissors by the same
         * rotation so doorways and tunnels stay aligned as the camera turns. */
        if (!use_multiview && d.hand != 3 && !d.isMenu && vw > 0 && vh > 0 &&
            (hp0 > 1e-6f || hp0 < -1e-6f) &&
            (hp1 > 1e-6f || hp1 < -1e-6f) &&
            (sc[0] > vx || sc[1] > vy || sc[0] + sc[2] < vx + vw || sc[1] + sc[3] < vy + vh)) {
            /* The delta can also carry the walk (flat_headset.c flatApplyLocomotion):
             * a corner can't be moved with it without its depth, so a frame that
             * moves takes the whole view, as before #337, instead of a stale doorway
             * scissor cutting strips off a near room. Turning alone reprojects. */
            const bool walked = move != NULL && (move[12] > 1e-4f || move[12] < -1e-4f || move[13] > 1e-4f ||
                                                 move[13] < -1e-4f || move[14] > 1e-4f || move[14] < -1e-4f);
            const float xs[2] = { (float)sc[0], (float)(sc[0] + sc[2]) };
            const float ys[2] = { (float)sc[1], (float)(sc[1] + sc[3]) };
            float minX = (float)(vx + vw), minY = (float)(vy + vh), maxX = (float)vx, maxY = (float)vy;
            bool ok = !walked;
            for (int ix = 0; ix < 2 && ok; ix++) {
                for (int iy = 0; iy < 2 && ok; iy++) {
                    const float nx = ((xs[ix] - (float)vx) / (float)vw) * 2.0f - 1.0f;
                    const float ny = ((ys[iy] - (float)vy) / (float)vh) * 2.0f - 1.0f;
                    const float cx = nx / hp0;
                    const float cy = ny / hp1;
                    const float cw = M0[3] * cx + M0[7] * cy - M0[11];
                    if (cw <= 1e-4f) {
                        ok = false;
                        break;
                    }
                    const float rx = (M0[0] * cx + M0[4] * cy - M0[8]) / cw;
                    const float ry = (M0[1] * cx + M0[5] * cy - M0[9]) / cw;
                    const float px = (float)vx + (rx * 0.5f + 0.5f) * (float)vw;
                    const float py = (float)vy + (ry * 0.5f + 0.5f) * (float)vh;
                    if (px < minX) minX = px;
                    if (px > maxX) maxX = px;
                    if (py < minY) minY = py;
                    if (py > maxY) maxY = py;
                }
            }
            if (ok) {
                const GLint pad = 4;
                GLint x0 = (GLint)minX - pad;
                GLint y0 = (GLint)minY - pad;
                GLint x1 = (GLint)maxX + 1 + pad;
                GLint y1 = (GLint)maxY + 1 + pad;
                if (x0 < vx) x0 = vx;
                if (y0 < vy) y0 = vy;
                if (x1 > vx + vw) x1 = vx + vw;
                if (y1 > vy + vh) y1 = vy + vh;
                sc[0] = x0;
                sc[1] = y0;
                sc[2] = x1 > x0 ? x1 - x0 : 0;
                sc[3] = y1 > y0 ? y1 - y0 : 0;
            } else {
                sc[0] = vx; sc[1] = vy; sc[2] = vw; sc[3] = vh;
            }
        }
        if (!haveScissor || memcmp(sc, curScissor, sizeof(sc)) != 0) {
            glScissor(sc[0], sc[1], sc[2], sc[3]);
            memcpy(curScissor, sc, sizeof(sc));
            haveScissor = true;
        }
    };
    GevrPainterReachKeep painterReachKeep;
    for (const GevrEyeDraw& d : s_eyeDraws) {
        if (d.optic) {
            glViewport(d.viewport[0], d.viewport[1], d.viewport[2], d.viewport[3]);
            glScissor(d.scissor[0], d.scissor[1], d.scissor[2], d.scissor[3]);
            if (d.clearDepthBefore) gevr_replay_clear_depth();
            drawModLens(s_eyeOptics[d.optic - 1], Ms[d.hand + 1], false);
            haveTexture[0] = haveTexture[1] = false;
            last = NULL;
            continue;
        }
        if (d.volumetric) {
            if (last == NULL || memcmp(d.viewport, last->viewport, sizeof(d.viewport)) != 0) {
                glViewport(d.viewport[0], d.viewport[1], d.viewport[2], d.viewport[3]);
            }
            applyReplayScissor(d);
            if (d.clearDepthBefore) gevr_replay_clear_depth();
            const bool stereo = !s_flatRec && use_multiview && !gVrFlatPass && !d.isMenu;
            const bool invertY = framebuffers[current_framebuffer].invert_y;
            gevr_vol_draw_recorded(&s_eyeVolBatches[d.volumetric - 1], s_viewMode ? s_viewMove[d.view] : delta,
                                   s_viewMode ? s_viewProj[d.view] : s_eyeProj, stereo, true, NULL, false, invertY);
            last = NULL;
            haveScissor = false;
            continue;
        }
        gevr_replay_vao(bindings, d.mesh ? s_eyeMeshes[d.mesh - 1].vao : opengl_vao, d.mesh != 0);
        if (last == NULL || d.prg != bound) {
            if (last != NULL || d.prg != bound) {
                gfx_opengl_unload_shader(bound);
            }
            s_mrRoomPass = d.mrRoom;
            gfx_opengl_load_shader(d.prg);   // the eye offsets, as the eye pass had them
            ++nPrograms;
            bindings.attribs = 0;
            bound = d.prg;
            lastMenu = -1;
            lastMrRoom = -1;
            lastMrOcc = -1;
            if (std::find(touched.begin(), touched.end(), d.prg) == touched.end()) {
                touched.push_back(d.prg);
            }
            if (d.prg->reprojLocation >= 0) glUniform1i(d.prg->reprojLocation, 1);
            if (d.prg->scopeHeadPLocation >= 0) glUniform2f(d.prg->scopeHeadPLocation, s_eyeHeadP[0], s_eyeHeadP[1]);
            lastMove = -2;
            lastView = -1;
            // Filtering uniforms belong to the program; texture bindings do not.
            replayFilter[0] = replayFilter[1] = -1;
        }
        if (d.hand != lastMove || (s_viewMode && d.view != lastView)) {
            if (d.hand == 3) {
                // fixed to the screen (a flat game's gun): as the game frame drew it
                if (d.prg->reprojLocation >= 0) glUniform1i(d.prg->reprojLocation, 0);
            } else {
                if (lastMove == 3 && d.prg->reprojLocation >= 0) glUniform1i(d.prg->reprojLocation, 1);
                // a views frame: the draw's own view's camera move and projection
                const float* const M = s_viewMode && d.hand < 0 ? s_viewVP[d.view] : Ms[d.hand + 1];
                if (d.prg->reprojVPLocation >= 0) glUniformMatrix4fv(d.prg->reprojVPLocation, 1, GL_FALSE, M);
                if (s_viewMode && d.prg->scopeHeadPLocation >= 0)
                    glUniform2f(d.prg->scopeHeadPLocation, s_viewProj[d.view][0], s_viewProj[d.view][5]);
            }
            lastMove = d.hand;
            lastView = d.view;
        }
        if ((int)d.isMenu != lastMenu) {
            if (gCurIsMenuLoc >= 0) glUniform1i(gCurIsMenuLoc, d.isMenu ? 1 : 0);
            lastMenu = d.isMenu ? 1 : 0;
        }
        gevr_dl_apply(d.prg, d.dlMask ? gevr_dl_set(d.dlSet, d.dlGen) : NULL, d.dlMask);   // #386
        {
            float envMargin = GEVR_ENVDEPTH_MARGIN;   // a slice's hole: its own (gevrEnvDepthPortalRule)
            const int env = gevrEnvDepthPortalRule(d.portal, &envMargin);
            gevr_env_apply(d.prg, d.envWorld ? env : 0, envMargin);   // the house's room depth, the latest the headset gave
        }
        if ((int)d.mrRoom != lastMrRoom) {
            s_mrRoomPass = d.mrRoom;
            lastMrRoom = d.mrRoom ? 1 : 0;
            if (d.prg) {
                const int mrClip = (s_mrClipOn && !d.mrRoom && !gVrFlatPass && !d.isMenu && current_framebuffer == 0) ? 1 : 0;
                if (d.prg->mrClipOnLocation >= 0) glUniform1i(d.prg->mrClipOnLocation, mrClip);
            }
        }
        {
            const int wantOcc = (s_mrClipOn && s_mrOccOn && d.isRoomGeom && !d.mrRoom && !gVrFlatPass && !d.isMenu && current_framebuffer == 0) ? 1 : 0;
            if (wantOcc != lastMrOcc) {
                if (d.prg) {
                    if (d.prg->mrOccCamLocation >= 0) {
                        if (wantOcc) glUniform4fv(d.prg->mrOccCamLocation, 1, s_mrOccCam);
                        else glUniform4f(d.prg->mrOccCamLocation, 0.0f, 0.0f, 0.0f, 0.0f);
                    }
                    if (wantOcc && d.prg->mrOccBondLocation >= 0) {
                        glUniform4fv(d.prg->mrOccBondLocation, 1, s_mrOccBond);
                    }
                    if (wantOcc && d.prg->mrRoofHeightLocation >= 0) {
                        glUniform1f(d.prg->mrRoofHeightLocation, s_mrRoofHeight);
                    }
                }
                lastMrOcc = wantOcc;
            }
        }
        gfx_opengl_diorama_room(d.prg, d.isRoomGeom);
        for (int t = 0; t < 2; t++) {
            if (d.prg->used_textures[t]) {
                if (!haveTexture[t] || replayTex[t] != d.tex[t]) {
                    glActiveTexture(GL_TEXTURE0 + t);
                    glBindTexture(GL_TEXTURE_2D, d.tex[t]);
                    ++nTextures;
                    replayTex[t] = d.tex[t];
                    haveTexture[t] = true;
                }
                if (d.prg->three_point_filter_locations[t] >= 0 && replayFilter[t] != (int)d.linear[t]) {
                    glUniform1i(d.prg->three_point_filter_locations[t], d.linear[t]);
                    replayFilter[t] = (int)d.linear[t];
                }
            }
        }
        if (last == NULL || memcmp(d.depth, last->depth, sizeof(d.depth)) != 0 || d.zmode != last->zmode) {
            gfx_opengl_set_depth_mode(d.depth[0], d.depth[1], d.depth[2], d.depth[3], d.zmode);
        }
        if (gevrZDebugMode == 1) gevr_zdebug_apply(d.prg, !d.isMenu);
        if (last == NULL || d.alpha[0] != last->alpha[0] || d.alpha[1] != last->alpha[1]) {
            gfx_opengl_set_use_alpha(d.alpha[0], d.alpha[1]);
        }
        if (last == NULL || memcmp(d.viewport, last->viewport, sizeof(d.viewport)) != 0) {
            glViewport(d.viewport[0], d.viewport[1], d.viewport[2], d.viewport[3]);
        }
        applyReplayScissor(d);
        if (d.mesh) {
            const GfxMeshDrawParams* params = &s_eyeMeshes[d.mesh - 1].params;
            const float* fix = d.meshSlot ? gevrInterpRedrawFix(d.meshSlot) : NULL;
            const float* bones = d.meshSkin ? gevrInterpRedrawSkin(d.meshSkin) : NULL;
            static GfxMeshDrawParams moved;   // gevr_interp.h: where its slot is now, and its pose
            if (fix != NULL || bones != NULL) {
                moved = *params;
                if (fix != NULL) gevr_interp_fix_mesh(&moved, d.meshSlot, fix, d.view);
                if (bones != NULL) memcpy(moved.palette.rows, bones, sizeof(moved.palette.rows));
                params = &moved;
            }
            gevr_replay_mesh(bindings, d.prg, params, params->cull);
        }
        s_issueGunDecal = d.gunDecal;
        s_portalMode = d.portal;
        gevrFadeDepthAlpha = (uint8_t)(255 - d.faded);
        if (d.clearDepthBefore) gevr_replay_clear_depth();
        s_painterReach = d.painterReach;
        const size_t drawIndex = (size_t)(&d - s_eyeDraws.data());
        const GLint first = drawIndex < s_interpFirst.size() && s_interpFirst[drawIndex] >= 0 ? s_interpFirst[drawIndex] : d.first;
        gevr_issue_draw(first, d.count, d.decalZ, d.decalDepth, d.decalPull, d.lineMode);
        ++nDraws;
        nMeshes += d.mesh != 0;
        nMoved += first != d.first;
        last = &d;
    }
    gevr_replay_vao(bindings, opengl_vao, false);
    {
        static uint32_t replays, sDraws, sMeshes, sMoved, sPrograms, sTextures;
        replays++; sDraws += nDraws; sMeshes += nMeshes; sMoved += nMoved; sPrograms += nPrograms; sTextures += nTextures;
        if (replays >= 120) {
            if (VrShowStats || gevrFrameTimingTracing())
                vr_log("eye-replay: per replay %u draws (%u meshes, %u rewritten), %u program binds, %u texture binds",
                       sDraws / replays, sMeshes / replays, sMoved / replays, sPrograms / replays, sTextures / replays);
            replays = sDraws = sMeshes = sMoved = sPrograms = sTextures = 0;
        }
    }

    s_mrRoomPass = false;
    // the programs back to the eye pass, and the state as fast3d left it
    for (struct ShaderProgram* p : touched) {
        if (p->reprojLocation >= 0) {
            glUseProgram(p->opengl_program_id);
            glUniform1i(p->reprojLocation, 0);
        }
    }
    if (bound != prevPrg) {
        gfx_opengl_unload_shader(bound);
    }
    if (prevPrg != NULL) {
        gfx_opengl_load_shader(prevPrg);
    } else {
        s_curPrg = NULL;
        glUseProgram(0);
    }
    for (int t = 0; t < 2; t++) {
        glActiveTexture(GL_TEXTURE0 + t);
        glBindTexture(GL_TEXTURE_2D, s_boundTex[t]);
    }
    glActiveTexture(GL_TEXTURE0 + s_activeTexUnit);
    memcpy(s_depthArgs, savedDepth, sizeof(savedDepth));
    memcpy(s_alphaArgs, savedAlpha, sizeof(savedAlpha));
    s_depthZmode = savedZmode;
    current_depth_mask = savedMask;
    s_opaqueDepthWrite = savedOpaqueDepthWrite;
    gevrFadeDepthAlpha = savedFade;
    s_portalMode = savedPortal;
    s_isDecal = savedIsDecal;
    s_decalZ = savedDecalZ;
    if (depthOn) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST);
    glDepthMask(depthMask);
    glDepthFunc((GLenum)depthFunc);
    if (offsetOn) glEnable(GL_POLYGON_OFFSET_FILL); else glDisable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(offFactor, offUnits);
    if (blendOn) glEnable(GL_BLEND); else glDisable(GL_BLEND);
    glBlendFuncSeparate((GLenum)blendSrcRgb, (GLenum)blendDstRgb, (GLenum)blendSrcA, (GLenum)blendDstA);
    gfx_opengl_set_viewport(savedViewport[0], savedViewport[1], savedViewport[2], savedViewport[3]);
    gfx_opengl_set_scissor(savedScissor[0], savedScissor[1], savedScissor[2], savedScissor[3]);
    gevr_ring_replay_done();
    glBindVertexArray((GLuint)prevVao);
    s_uniCacheValid = false;
}

/*
 * Application SpaceWarp (vr_openxr.cpp vr_spacewarp_begin): the kept eye pass
 * once more into the runtime's motion-vector and depth images, with small
 * programs and no blending: for each pixel, where it was on the frame shown
 * before (this frame's NDC less the previous one's), and its depth (near
 * 0.1 m, far infinite). Positions as the eye pass makes them: back to the game
 * frame's camera space, then through the frame's world, hand and body moves.
 *
 * A mesh draw that matches one of the previous frame's (same buffer, index
 * range and hand, shown nearest where it would be had it not moved) moves from that draw's own placement: its matrix, and
 * a skinned body's bone palette, shown through the previous frame's moves, so a
 * walking guard, an opening door or a swung gun carries its own motion. Others
 * (new this frame, the vertex ring) move with the head, hands and stick only.
 * A cutout (alpha-tested texture) discards as its own program does. Decals
 * are not drawn: each lies on a surface drawn here, and its pixels keep that
 * surface's motion and depth, a moving object's included. Drawn with their
 * own motion they skewed off their walls whenever the two came by different
 * ways - a wall matched to its last placement, a poster moved with the head
 * and stick alone - worse the nearer the wall (user, 2026-10-18: Archives'
 * posters and signs, SpaceWarp on only). A
 * blended draw (smoke, explosions, flashes, glass) writes where its texture is
 * at least half opaque, or wholly when untextured, so a moving effect carries
 * its own motion rather than the wall's behind it. Line mode draws the faces
 * its lines lie on. Not the screen-locked HUD and menus: they follow the head,
 * which the runtime's frames between cannot show from the eye image.
 */
enum { GEVR_MOTION_RING, GEVR_MOTION_MESH, GEVR_MOTION_SKIN, GEVR_MOTION_KINDS };
struct GevrMotionProgram {
    GLuint id;
    GLint cur, prev, headP, offL, offR, units, mp, prevMP, valid, prevValid, tex, cut, meshTex, meshTexRot;
};
static GevrMotionProgram s_motionPrg[GEVR_MOTION_KINDS][2];   // [kind][cutout]
static int s_motionState;                  // 0 not built, 1 ready, -1 failed
static GLuint s_motionPalette[2];          // UBOs: this frame's and the previous frame's bones
extern "C" int VrShowStats;                // vr_input.cpp: the stats readout is on

struct GevrMotionRecord {
    GLuint vao;
    GLint first;
    GLsizei count;
    float view[3];                         // its origin as shown that frame (view units)
    int8_t hand;
    bool skinned;
    uint32_t palette;                      // index in s_motionPalettes, skinned only
    float mp[16];
    uint32_t valid[2];
};
static std::vector<GevrMotionRecord> s_motionRecords[2];
static std::vector<GevrSkinPalette> s_motionPalettes[2];
// the previous frame's records by buffer, index range and hand: guards of one
// model share all three, so a draw takes the nearest of them (gevr_motion_find)
static std::unordered_map<uint64_t, std::vector<uint32_t>> s_motionIndex;
static int s_motionFrame;                  // which of the two holds this frame's
static bool s_motionHavePrev;
static float s_motionPrevC[4][16];         // the previous frame's moves, projected

static uint64_t gevr_motion_key(GLuint vao, GLint first, GLsizei count, uint32_t occurrence)
{
    uint64_t h = 1469598103934665603ull;
    const uint64_t parts[4] = { vao, (uint64_t)(uint32_t)first, (uint64_t)(uint32_t)count, occurrence };
    for (uint64_t v : parts) { h ^= v; h *= 1099511628211ull; }
    return h;
}

static GLuint gevr_motion_shader(GLenum type, const char* src)
{
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, NULL);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024] = "";
        glGetShaderInfoLog(s, sizeof(log), NULL, log);
        vr_log("spacewarp: motion shader failed: %s", log);
        glDeleteShader(s);
        return 0;
    }
    return s;
}

static GLuint gevr_motion_link(int kind, bool cutout)
{
    std::string vs = "#version 300 es\n#extension GL_OVR_multiview2 : require\nlayout(num_views = 2) in;\n"
        "uniform mat4 uCurVP;\nuniform mat4 uPrevVP;\nuniform vec2 uHeadP;\n"
        "uniform vec4 uEyeOffsetLeft;\nuniform vec4 uEyeOffsetRight;\nuniform float uUnitsPerMetre;\n"
        "out highp vec4 vCur;\nout highp vec4 vPrev;\nflat out float vKeep;\n";
    if (kind == GEVR_MOTION_RING) {
        vs += "layout(location = 0) in vec4 aVtxPos;\n";
        if (cutout) vs += "layout(location = 1) in vec2 aTexCoord0;\n";
    } else {
        vs += "layout(location = 0) in vec3 aMeshPos;\nuniform mat4 uMeshMP;\nuniform mat4 uPrevMP;\n";
        if (cutout) vs += "layout(location = 1) in vec2 aMeshST;\nuniform vec4 uMeshTex0;\nuniform vec2 uMeshTexRot0;\n";
    }
    if (kind == GEVR_MOTION_SKIN) {
        // as the mesh programs skin (gfx_opengl_create_and_load_new_shader), once with each palette
        vs += "layout(location = 3) in vec4 aSkinWeight;\nlayout(location = 4) in vec4 aSkinBone;\n"
              "layout(location = 5) in vec3 aSkinP0;\nlayout(location = 6) in vec3 aSkinP1;\n"
              "layout(location = 7) in vec3 aSkinP2;\nlayout(location = 8) in vec3 aSkinP3;\n"
              "layout(std140) uniform MotionSkin { vec4 uSkinRows[192]; };\n"
              "layout(std140) uniform MotionPrevSkin { vec4 uPrevSkinRows[192]; };\n"
              "uniform uvec2 uSkinValid;\nuniform uvec2 uPrevSkinValid;\n"
              "void addCur(int b, float w, vec3 p, inout vec3 pos, inout float total) {\n"
              "  if (w == 0.0 || (uSkinValid[b / 32] & (1u << uint(b % 32))) == 0u) return;\n"
              "  pos += w * vec3(dot(uSkinRows[b*3], vec4(p,1.0)), dot(uSkinRows[b*3+1], vec4(p,1.0)), dot(uSkinRows[b*3+2], vec4(p,1.0)));\n"
              "  total += w;\n}\n"
              "void addPrev(int b, float w, vec3 p, inout vec3 pos, inout float total) {\n"
              "  if (w == 0.0 || (uPrevSkinValid[b / 32] & (1u << uint(b % 32))) == 0u) return;\n"
              "  pos += w * vec3(dot(uPrevSkinRows[b*3], vec4(p,1.0)), dot(uPrevSkinRows[b*3+1], vec4(p,1.0)), dot(uPrevSkinRows[b*3+2], vec4(p,1.0)));\n"
              "  total += w;\n}\n"
              "vec3 skinned(vec3 s, float total) {\n"
              "  if (total <= 0.0) return aMeshPos;\n"
              "  vec3 p = s / total;\n"
              "  return trunc(clamp(p + sign(p) * 0.5, -32768.0, 32767.0));\n}\n";
    }
    if (cutout) vs += "out vec2 vTex;\n";
    vs += "void main() {\n";
    if (kind == GEVR_MOTION_RING) {
        vs += "  vec4 pc = aVtxPos, pp = aVtxPos;\n";
    } else if (kind == GEVR_MOTION_MESH) {
        vs += "  vec4 pc = uMeshMP * vec4(aMeshPos, 1.0), pp = uPrevMP * vec4(aMeshPos, 1.0);\n";
    } else {
        vs += "  vec3 sc = vec3(0.0), sp = vec3(0.0); float tc = 0.0, tp = 0.0;\n";
        for (int k = 0; k < 4; k++) {
            char line[256];
            snprintf(line, sizeof(line), "  addCur(int(aSkinBone[%d]), aSkinWeight[%d], aSkinP%d, sc, tc);\n"
                                         "  addPrev(int(aSkinBone[%d]), aSkinWeight[%d], aSkinP%d, sp, tp);\n", k, k, k, k, k, k);
            vs += line;
        }
        vs += "  vec4 pc = uMeshMP * vec4(skinned(sc, tc), 1.0), pp = uPrevMP * vec4(skinned(sp, tp), 1.0);\n";
    }
    vs += "  float wm1 = abs(pc.w - 1.0);\n"
          "  vKeep = (wm1 == 0.0 || wm1 == 7.0 || wm1 == 8.0 || wm1 == 9.0) ? 0.0 : 1.0;\n"
          "  vec4 cur = uCurVP * vec4(pc.x / uHeadP.x, pc.y / uHeadP.y, -pc.w, 1.0);\n"
          "  vec4 prev = uPrevVP * vec4(pp.x / uHeadP.x, pp.y / uHeadP.y, -pp.w, 1.0);\n"
          "  vec4 off = gl_ViewID_OVR == 0u ? uEyeOffsetLeft : uEyeOffsetRight;\n"
          "  cur.x -= off.x + off.y * cur.w; cur.y -= off.w * cur.w;\n"
          "  prev.x -= off.x + off.y * prev.w; prev.y -= off.w * prev.w;\n"
          "  vCur = cur; vPrev = prev;\n"
          "  float metres = max(cur.w / uUnitsPerMetre, 0.0001);\n"
          "  gl_Position = vec4(cur.xy, (1.0 - 0.2 / metres) * cur.w, cur.w);\n";
    if (cutout && kind == GEVR_MOTION_RING) vs += "  vTex = aTexCoord0;\n";
    if (cutout && kind != GEVR_MOTION_RING)
        vs += "  vec2 st = aMeshST * uMeshTex0.xy; vec2 r = uMeshTexRot0; if (dot(r, r) == 0.0) r = vec2(1.0, 0.0);\n"
              "  vTex = vec2(r.x * st.x - r.y * st.y, r.y * st.x + r.x * st.y) + uMeshTex0.zw;\n";
    vs += "}\n";

    std::string fs = "#version 300 es\nprecision highp float;\nin highp vec4 vCur;\nin highp vec4 vPrev;\nflat in float vKeep;\n"
                     "layout(location = 0) out vec4 outMotion;\n";
    if (cutout) fs += "in vec2 vTex;\nuniform sampler2D uTexCut;\nuniform float uAlphaCut;\n";
    fs += "void main() {\n  if (vKeep < 0.5) discard;\n";
    if (cutout) fs += "  if (texture(uTexCut, vTex).a < uAlphaCut) discard;\n";
    fs += "  outMotion = vec4(vCur.xyz / vCur.w - vPrev.xyz / vPrev.w, 0.0);\n}\n";

    GLuint v = gevr_motion_shader(GL_VERTEX_SHADER, vs.c_str());
    GLuint f = gevr_motion_shader(GL_FRAGMENT_SHADER, fs.c_str());
    if (!v || !f) return 0;
    GLuint prg = glCreateProgram();
    glAttachShader(prg, v);
    glAttachShader(prg, f);
    glLinkProgram(prg);
    glDeleteShader(v);
    glDeleteShader(f);
    GLint ok = 0;
    glGetProgramiv(prg, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[1024] = "";
        glGetProgramInfoLog(prg, sizeof(log), NULL, log);
        vr_log("spacewarp: motion program failed: %s", log);
        glDeleteProgram(prg);
        return 0;
    }
    return prg;
}

static bool gevr_motion_programs(void)
{
    if (s_motionState) return s_motionState > 0;
    s_motionState = -1;
    for (int kind = 0; kind < GEVR_MOTION_KINDS; kind++) {
        for (int cutout = 0; cutout < 2; cutout++) {
            const GLuint prg = gevr_motion_link(kind, cutout != 0);
            if (!prg) return false;
            GevrMotionProgram& m = s_motionPrg[kind][cutout];
            m.id = prg;
            m.cur = glGetUniformLocation(prg, "uCurVP");
            m.prev = glGetUniformLocation(prg, "uPrevVP");
            m.headP = glGetUniformLocation(prg, "uHeadP");
            m.offL = glGetUniformLocation(prg, "uEyeOffsetLeft");
            m.offR = glGetUniformLocation(prg, "uEyeOffsetRight");
            m.units = glGetUniformLocation(prg, "uUnitsPerMetre");
            m.mp = glGetUniformLocation(prg, "uMeshMP");
            m.prevMP = glGetUniformLocation(prg, "uPrevMP");
            m.valid = glGetUniformLocation(prg, "uSkinValid");
            m.prevValid = glGetUniformLocation(prg, "uPrevSkinValid");
            m.tex = glGetUniformLocation(prg, "uTexCut");
            m.cut = glGetUniformLocation(prg, "uAlphaCut");
            m.meshTex = glGetUniformLocation(prg, "uMeshTex0");
            m.meshTexRot = glGetUniformLocation(prg, "uMeshTexRot0");
            if (kind == GEVR_MOTION_SKIN) {
                glUniformBlockBinding(prg, glGetUniformBlockIndex(prg, "MotionSkin"), 2);
                glUniformBlockBinding(prg, glGetUniformBlockIndex(prg, "MotionPrevSkin"), 3);
            }
            if (m.tex >= 0) {
                glUseProgram(prg);
                glUniform1i(m.tex, 0);
            }
        }
    }
    glGenBuffers(2, s_motionPalette);
    s_motionState = 1;
    return true;
}

/* A frame shown without a motion pass: the next one has no previous placements. */
void gfx_vr_motion_forget(void)
{
    s_motionHavePrev = false;
}

/* A mesh's origin through its placement and a frame's move: (x/P00, y/P11, -w)
 * of its game-camera clip position, then the move (column-major). */
static void gevr_motion_origin(const float* move, const float mp[16], float out[3])
{
    const float c[4] = { mp[12] / s_eyeHeadP[0], mp[13] / s_eyeHeadP[1], -mp[15], 1.0f };
    for (int r = 0; r < 3; r++)
        out[r] = move[r] * c[0] + move[4 + r] * c[1] + move[8 + r] * c[2] + move[12 + r] * c[3];
}

/* The previous frame's draw of this one: of the same buffer, index range and
 * hand, the untaken one whose origin was shown nearest to where this draw's
 * would have been if it had not moved (prev: the head and hand move alone),
 * within half a metre. Draw order changes as things come into view, and guards
 * of one model share their buffers: matching by order gave a body another
 * guard's last pose, and the runtime smeared it between frames. */
static const GevrMotionRecord* gevr_motion_find(const std::vector<GevrMotionRecord>& before, std::vector<uint8_t>& taken,
                                                uint64_t key, const float* prev, const float mp[16], float limit,
                                                float* gap)
{
    auto it = s_motionIndex.find(key);
    if (it == s_motionIndex.end()) return NULL;
    float still[3];
    gevr_motion_origin(prev, mp, still);
    int best = -1;
    float bestD = limit * limit;
    for (uint32_t i : it->second) {
        if (taken[i]) continue;
        const float* v = before[i].view;
        const float dx = v[0] - still[0], dy = v[1] - still[1], dz = v[2] - still[2];
        const float dd = dx * dx + dy * dy + dz * dz;
        if (dd < bestD) { bestD = dd; best = (int)i; }
    }
    if (best < 0) return NULL;
    taken[best] = 1;
    *gap = sqrtf(bestD);
    return &before[best];
}

/* cur: the world's, the left and right hands' and the body's moves this frame
 * (gfx_vr_eye_replay's). prev: the same to the previous frame, from this frame's
 * placement (head, hands and stick only). havePrev: that frame was shown just
 * before this one, so its own draws' placements can be used. */
void gfx_vr_motion_pass(const float* const cur[4], const float* const prev[4], bool havePrev, float unitsPerMetre)
{
    gevr_mesh_settle();
    if (!s_eyeReady || unitsPerMetre <= 0.0f || !gevr_motion_programs()) {
        s_motionHavePrev = false;
        return;
    }
    float C[4][16], P[4][16];
    for (int i = 0; i < 4; i++) {
        gevr_eye_proj_times(cur[i], C[i]);
        gevr_eye_proj_times(prev[i], P[i]);
    }
    const bool matchPrev = havePrev && s_motionHavePrev;
    std::vector<GevrMotionRecord>& records = s_motionRecords[s_motionFrame];
    std::vector<GevrSkinPalette>& palettes = s_motionPalettes[s_motionFrame];
    const std::vector<GevrMotionRecord>& before = s_motionRecords[s_motionFrame ^ 1];
    const std::vector<GevrSkinPalette>& beforePalettes = s_motionPalettes[s_motionFrame ^ 1];
    records.clear();
    palettes.clear();
    std::vector<uint8_t> taken(before.size(), 0);

    GLint prevVao = 0, depthFunc = GL_LEQUAL;
    GLboolean depthMask = GL_TRUE;
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &prevVao);
    glGetIntegerv(GL_DEPTH_FUNC, &depthFunc);
    glGetBooleanv(GL_DEPTH_WRITEMASK, &depthMask);
    const GLboolean blendOn = glIsEnabled(GL_BLEND), cullOn = glIsEnabled(GL_CULL_FACE);
    const GLboolean offsetOn = glIsEnabled(GL_POLYGON_OFFSET_FILL), stencilOn = glIsEnabled(GL_STENCIL_TEST);
    const GLboolean depthOn = glIsEnabled(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glDisable(GL_STENCIL_TEST);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_TRUE);
    gevr_mesh_clip(false);
    glActiveTexture(GL_TEXTURE0);
    for (int k = 0; k < GEVR_MOTION_KINDS; k++) {
        for (int c = 0; c < 2; c++) {
            const GevrMotionProgram& m = s_motionPrg[k][c];
            glUseProgram(m.id);
            glUniform2f(m.headP, s_eyeHeadP[0], s_eyeHeadP[1]);
            glUniform4fv(m.offL, 1, &s_eye_offsets[0]);
            glUniform4fv(m.offR, 1, &s_eye_offsets[4]);
            glUniform1f(m.units, unitsPerMetre);
        }
    }
    glBindBufferBase(GL_UNIFORM_BUFFER, 2, s_motionPalette[0]);
    glBindBufferBase(GL_UNIFORM_BUFFER, 3, s_motionPalette[1]);

    const GevrMotionProgram* bound = NULL;
    const GLuint ringVbo = gevr_ring_replay_vbo(s_eyeSeg, s_eyeNeed);
    GLuint vao = 0, tex = 0;
    GLsizei stride = -1;
    bool texCoords = false;
    uint32_t drawn = 0, skipped = 0, matched = 0;
    // a matched still draw's last placement against the head-and-stick estimate (view units)
    static float gapSum, gapMax;
    static uint32_t gapCount;
    for (const GevrEyeDraw& d : s_eyeDraws) {
        const GevrEyeMesh* mesh = d.mesh ? &s_eyeMeshes[d.mesh - 1] : NULL;
        // decals keep the motion of the surface they lie on (see above);
        // volumetric smoke/fire is transparent and never writes motion vectors
        if (d.optic || d.volumetric || d.isMenu || d.decalZ || d.decalDepth) {
            skipped++;
            continue;
        }
        // a breach's hole quad only marks the stencil: nothing of it is seen
        if (d.portal == GEVR_PORTAL_MARK || d.portal == GEVR_PORTAL_CLEAR) {
            skipped++;
            continue;
        }
        // Blended draws give the runtime what they give the eye's depth: none
        // when they leave depth alone (glass: what shows through keeps its own
        // motion; written, SpaceWarp dragged it with the pane - a blurred
        // double image through Facility's windows), and with Z_UPD only their
        // fully opaque fragments (the eye pass's depth-only redraw keeps 0.99).
        if (d.alpha[0] && !d.depth[1]) {
            skipped++;
            continue;
        }
        const bool skin = mesh && mesh->params.skinned;
        const int kind = !mesh ? GEVR_MOTION_RING : skin ? GEVR_MOTION_SKIN : GEVR_MOTION_MESH;
        // blended: where fully opaque (its texture), or wholly when untextured
        const float cut = d.alpha[0] ? (d.prg->used_textures[0] ? std::max(0.99f, d.prg->motion_cut) : 0.0f)
                                     : d.prg->motion_cut;
        const bool cutout = cut > 0.0f;
        const GevrMotionProgram& m = s_motionPrg[kind][cutout ? 1 : 0];
        const GLuint want = mesh ? mesh->vao : opengl_vao;
        if (want != vao) {
            glBindVertexArray(want);
            if (!mesh) glBindBuffer(GL_ARRAY_BUFFER, ringVbo);
            vao = want;
            stride = -1;
        }
        s_drawElements = mesh != NULL;
        if (&m != bound) {
            glUseProgram(m.id);
            bound = &m;
        }
        // this draw's previous placement, if the previous frame drew it
        const GevrMotionRecord* was = NULL;
        if (mesh) {
            const uint64_t key = gevr_motion_key(want, d.first, d.count, (uint32_t)(d.hand + 1));
            if (matchPrev) {
                float gap = 0.0f;
                const GevrMotionRecord* r = gevr_motion_find(before, taken, key, prev[d.hand + 1], mesh->params.mp,
                                                             0.5f * unitsPerMetre, &gap);
                if (r && r->skinned == skin) {
                    was = r;
                    matched++;
                    if (d.hand < 0 && !skin) {
                        gapSum += gap;
                        gapMax = std::max(gapMax, gap);
                        gapCount++;
                    }
                }
            }
            GevrMotionRecord rec;
            rec.vao = want; rec.first = d.first; rec.count = d.count;
            rec.hand = d.hand; rec.skinned = skin; rec.palette = 0;
            memcpy(rec.mp, mesh->params.mp, sizeof(rec.mp));
            memcpy(rec.valid, mesh->params.palette.valid, sizeof(rec.valid));
            gevr_motion_origin(cur[d.hand + 1], mesh->params.mp, rec.view);
            if (skin) {
                rec.palette = (uint32_t)palettes.size();
                palettes.push_back(mesh->params.palette);
            }
            records.push_back(rec);
            glUniformMatrix4fv(m.mp, 1, GL_FALSE, mesh->params.mp);
            glUniformMatrix4fv(m.prevMP, 1, GL_FALSE, was ? was->mp : mesh->params.mp);
            if (skin) {
                const GevrSkinPalette& pal = mesh->params.palette;
                const GevrSkinPalette& old = was ? beforePalettes[was->palette] : pal;
                glBindBuffer(GL_UNIFORM_BUFFER, s_motionPalette[0]);
                glBufferData(GL_UNIFORM_BUFFER, sizeof(pal.rows), pal.rows, GL_STREAM_DRAW);
                glBindBuffer(GL_UNIFORM_BUFFER, s_motionPalette[1]);
                glBufferData(GL_UNIFORM_BUFFER, sizeof(old.rows), old.rows, GL_STREAM_DRAW);
                glUniform2uiv(m.valid, 1, pal.valid);
                glUniform2uiv(m.prevValid, 1, old.valid);
            }
            if (cutout) {
                glUniform4fv(m.meshTex, 1, mesh->params.tex[0]);
                const float* r = mesh->params.tex_rotation[0];
                glUniform2f(m.meshTexRot, r[0] == 0 && r[1] == 0 ? 1 : r[0], r[1]);
            }
        } else {
            const GLsizei s = (GLsizei)(d.prg->num_floats * sizeof(float));
            if (s != stride || cutout != texCoords) {
                glEnableVertexAttribArray(0);
                glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, s, (void*)0);
                if (cutout) {
                    // the first texture's coordinates follow the position (gfx_opengl_vertex_array_set_attribs)
                    glEnableVertexAttribArray(1);
                    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, s, (void*)(4 * sizeof(float)));
                }
                stride = s;
                texCoords = cutout;
            }
        }
        glUniformMatrix4fv(m.cur, 1, GL_FALSE, C[d.hand + 1]);
        glUniformMatrix4fv(m.prev, 1, GL_FALSE, was ? s_motionPrevC[d.hand + 1] : P[d.hand + 1]);
        if (cutout) {
            if (d.tex[0] != tex) {
                glBindTexture(GL_TEXTURE_2D, d.tex[0]);
                tex = d.tex[0];
            }
            glUniform1f(m.cut, cut);
        }
        gevr_draw_range(d.first, d.count);
        drawn++;
    }

    // what the next frame's motion measures from
    s_motionIndex.clear();
    for (uint32_t i = 0; i < records.size(); i++) {
        const GevrMotionRecord& r = records[i];
        s_motionIndex[gevr_motion_key(r.vao, r.first, r.count, (uint32_t)(r.hand + 1))].push_back(i);
    }
    memcpy(s_motionPrevC, C, sizeof(s_motionPrevC));
    s_motionHavePrev = true;
    s_motionFrame ^= 1;

    s_drawElements = false;
    // the ring's attribute layout, textures and program back as fast3d has them
    glBindVertexArray(opengl_vao);
    glBindBuffer(GL_ARRAY_BUFFER, opengl_vbo);
    if (s_curPrg) gfx_opengl_vertex_array_set_attribs(s_curPrg);
    glBindVertexArray((GLuint)prevVao);
    for (int t = 0; t < 2; t++) {
        glActiveTexture(GL_TEXTURE0 + t);
        glBindTexture(GL_TEXTURE_2D, s_boundTex[t]);
    }
    glActiveTexture(GL_TEXTURE0 + s_activeTexUnit);
    glUseProgram(s_curPrg ? s_curPrg->opengl_program_id : 0);
    if (blendOn) glEnable(GL_BLEND);
    if (cullOn) glEnable(GL_CULL_FACE);
    if (offsetOn) glEnable(GL_POLYGON_OFFSET_FILL);
    if (stencilOn) glEnable(GL_STENCIL_TEST);
    if (!depthOn) glDisable(GL_DEPTH_TEST);
    glDepthFunc((GLenum)depthFunc);
    glDepthMask(depthMask);
    s_uniCacheValid = false;
    static uint32_t frames, sumDrawn, sumSkipped, sumMatched;
    frames++; sumDrawn += drawn; sumSkipped += skipped; sumMatched += matched;
    if (frames >= 60) {
        if (VrShowStats || gevrFrameTimingTracing())
            vr_log("spacewarp: motion pass %u draws (%u moved from their own last placement), %u skipped per frame",
                   sumDrawn / frames, sumMatched / frames, sumSkipped / frames);
        /* A still mesh moved from its own last placement and the head-and-stick
         * estimate the unmatched draws take should agree; how far they don't,
         * the skew those draws get against their neighbours (2026-10-18). */
        if (gapCount)
            vr_log("spacewarp: matched world draws vs head-and-stick move: mean %.1f cm, max %.1f cm (%u)",
                   gapSum / gapCount / unitsPerMetre * 100.0f, gapMax / unitsPerMetre * 100.0f, gapCount);
        gapSum = gapMax = 0.0f;
        gapCount = 0;
        frames = sumDrawn = sumSkipped = sumMatched = 0;
    }
}

/*
 * GoldenEye: static meshes (gevr_static_mesh.h; DAB's gfx_opengl_mesh_create
 * and gfx_opengl_mesh_draw, port/licenses/dabs-mod.txt). A mesh's Vtx go into
 * buffers once, with a vertex array of their own: position and s, t as shorts,
 * the colour as normalised bytes, where every mesh variant binds them.
 */
struct GevrMeshGpu {
    GLuint vao, vbo, ibo;
    uint32_t generation;
};

/*
 * The headset's two views, or a flat game's one (Apple TV, iPhone, iPad, an
 * Android phone: GLES 3, and desktop GL 3.0+ with GLSL 330 on PC). The mesh
 * variants have the single view's gl_Position = aVtxPos as every flat program
 * does. Without them a flat game walked every Bean room, prop and body on the
 * CPU: an Apple TV HD spent 61% of its time in gfx_sp_vertex and gfx_sp_tri1
 * and ran Dam at 15 fps (2026-11-20), and desktop PC Bean + CE Dam spent ~10 ms
 * per game frame on the CPU and overflowed a 16 MB vertex ring segment at 144 Hz.
 */
static bool gevr_mesh_supported(void)
{
#ifdef GEVR_FLAT
    const bool glOk = (gl_es && GLVersion.major >= 3) ||
                      (!gl_es && GLVersion.major >= 3 && gl_glsl_version >= 330 &&
                       glUniformBlockBinding != NULL && glBindBufferBase != NULL && glUniform2uiv != NULL);
    return glOk && opengl_vao != 0 && !s_meshBroken;
#else
    return use_multiview && gl_es && GLVersion.major >= 3 && opengl_vao != 0 && !s_meshBroken;
#endif
}

static GevrMeshGpu* gevr_mesh_gpu(void** slot, const void* vertices, uint32_t num_vertices,
                                  const uint32_t* indices, uint32_t num_indices, bool skinned, bool world)
{
    GevrMeshGpu* g = (GevrMeshGpu*)*slot;
    if (g != NULL && g->generation != s_glGeneration) {
        delete g;   // made in a context that is gone, and its names with it
        g = NULL;
        *slot = NULL;
    }
    if (g != NULL) {
        return g;
    }
    g = new GevrMeshGpu();
    s_meshGpuMade++;
    g->generation = s_glGeneration;
    glGenVertexArrays(1, &g->vao);
    glGenBuffers(1, &g->vbo);
    glGenBuffers(1, &g->ibo);
    glBindVertexArray(g->vao);
    glBindBuffer(GL_ARRAY_BUFFER, g->vbo);
    const GLsizei stride = skinned ? sizeof(GevrSkinVertex) : world ? sizeof(GevrWorldVertex) : 16;
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)num_vertices * stride, vertices, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, world ? GL_FLOAT : GL_SHORT, GL_FALSE, stride, (const void*)0);            // Vtx ob
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_SHORT, GL_FALSE, stride, (const void*)(world ? offsetof(GevrWorldVertex,tc) : 8));            // Vtx tc
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, stride, (const void*)(world ? offsetof(GevrWorldVertex,rgba) : 12));    // Vtx cn
    if(world) {
        glEnableVertexAttribArray(15);
        glVertexAttribPointer(15,3,GL_FLOAT,GL_FALSE,stride,(const void*)offsetof(GevrWorldVertex,normal));
    }
    if (skinned) {
        glEnableVertexAttribArray(13);
        glVertexAttribPointer(13,4,GL_UNSIGNED_BYTE,GL_TRUE,stride,(const void*)offsetof(GevrSkinVertex,tint));
        glEnableVertexAttribArray(14);
        glVertexAttribPointer(14,1,GL_UNSIGNED_BYTE,GL_FALSE,stride,(const void*)(offsetof(GevrSkinVertex,tint)+4));
        glEnableVertexAttribArray(3);
        glVertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, GL_FALSE, stride, (const void*)offsetof(GevrSkinVertex, weight));
        glEnableVertexAttribArray(4);
        glVertexAttribPointer(4, 4, GL_UNSIGNED_BYTE, GL_FALSE, stride, (const void*)offsetof(GevrSkinVertex, bone));
        for (int i = 0; i < 4; i++) {
            glEnableVertexAttribArray(5 + i);
            glVertexAttribPointer(5 + i, 3, GL_FLOAT, GL_FALSE, stride, (const void*)(offsetof(GevrSkinVertex, p) + i * 3 * sizeof(float)));
            glEnableVertexAttribArray(9 + i);
            glVertexAttribPointer(9 + i, 3, GL_FLOAT, GL_FALSE, stride, (const void*)(offsetof(GevrSkinVertex, n) + i * 3 * sizeof(float)));
        }
    }
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g->ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)num_indices * sizeof(uint32_t), indices, GL_STATIC_DRAW);
    glBindVertexArray(opengl_vao);
    glBindBuffer(GL_ARRAY_BUFFER, opengl_vbo);
    *slot = g;
    return g;
}

static void gfx_opengl_delete_mesh(void* gpu)
{
    gevr_mesh_settle();
    GevrMeshGpu* g = (GevrMeshGpu*)gpu;
    if (g == NULL) {
        return;
    }
    if (g->generation == s_glGeneration) {
        glDeleteVertexArrays(1, &g->vao);
        glDeleteBuffers(1, &g->vbo);
        glDeleteBuffers(1, &g->ibo);
        s_eyeReady = false;   // the redraw may still name its vertex array
    }
    delete g;
}

/* a mesh variant, its gfx_opengl_set_uniforms written only when they changed */
static void gevr_mesh_refresh(struct ShaderProgram* mp);
static void gevr_mesh_bind(struct ShaderProgram* mp)
{
    s_curPrg = mp;
    glUseProgram(mp->opengl_program_id);
    gCurEyeOffsetLeftLoc = mp->eyeOffsetLeftLocation;
    gCurEyeOffsetRightLoc = mp->eyeOffsetRightLocation;
    gCurVrFlatLoc = mp->vrFlatLocation;
    gCurIsMenuLoc = mp->isMenuLocation;
    gCurDecalBiasLoc = mp->decalBiasLocation;
    s_uniCacheValid = false;
    gevr_mesh_refresh(mp);
}

/* the frontend-wide uniforms a mesh program shares (filters, menu, eyes) */
static void gevr_mesh_refresh(struct ShaderProgram* mp)
{
    GevrMeshUniforms now;
    memset(&now, 0, sizeof(now));
    now.frame = (int)frame_count;
    now.filter[0] = current_textures_linear_filter[0];
    now.filter[1] = current_textures_linear_filter[1];
    now.menu = vr_dl_is_pause_or_menu ? 1 : 0;
    now.title = VrIsTitleLegal ? 1 : 0;
    now.flat = gVrFlatPass ? 1 : 0;
    now.noise = current_noise_scale;
    memcpy(now.eye, s_eye_offsets, sizeof(now.eye));
    now.scale = vr_world_scale;
    now.tan[0] = g_eyeTanHalfFov[0];
    now.tan[1] = g_eyeTanHalfFov[1];
    auto it = s_meshUniforms.find(mp);
    if (it == s_meshUniforms.end() || memcmp(&it->second, &now, sizeof(now)) != 0) {
        gfx_opengl_set_uniforms(mp);
        s_meshUniforms[mp] = now;
    }
}

/* the frontend's program again, with the uniforms it had (they are its own) */
static void gevr_mesh_rebind(struct ShaderProgram* base)
{
    s_curPrg = base;
    glUseProgram(base->opengl_program_id);
    gCurEyeOffsetLeftLoc = base->eyeOffsetLeftLocation;
    gCurEyeOffsetRightLoc = base->eyeOffsetRightLocation;
    gCurVrFlatLoc = base->vrFlatLocation;
    gCurIsMenuLoc = base->isMenuLocation;
    gCurDecalBiasLoc = base->decalBiasLocation;
    s_uniCacheValid = false;
}

static void gevr_mesh_settle(void)
{
    struct ShaderProgram* base = s_meshLazyBase;
    if (base == NULL) return;
    s_meshLazyBase = NULL;
    gevr_mesh_clip(false);
    gevr_mesh_cull(0);
    glBindVertexArray(opengl_vao);
    glBindBuffer(GL_ARRAY_BUFFER, opengl_vbo);
    gevr_mesh_rebind(base);
}

/* gfx_pc.cpp, at the end of a mesh's list: nothing else leaves it bound */
extern "C" void gfx_opengl_mesh_settle(void)
{
    gevr_mesh_settle();
}

static struct ShaderProgram* gevr_mesh_program(struct ShaderProgram* base, bool skinned)
{
    const pair<uint64_t, uint32_t> key = make_pair(base->shader_id0, base->shader_id1);
    auto& pool = skinned ? mesh_program_pool : static_program_pool;
    auto it = pool.find(key);
    if (it != pool.end()) {
        return it->second.opengl_program_id != 0 ? &it->second : NULL;
    }
    s_buildMesh = true;
    s_buildStatic = !skinned;
    struct ShaderProgram* mp = gfx_opengl_create_and_load_new_shader(base->shader_id0, base->shader_id1);
    s_buildMesh = false;
    s_buildStatic = false;
    if (mp == NULL) {
        pool[key].opengl_program_id = 0;   // not again
        s_meshBroken = true;
        sysLogPrintf(LOG_WARNING, "mesh: no static-mesh shader for %llx/%x; the CPU draws the meshes",
                     (unsigned long long)base->shader_id0, base->shader_id1);
    }
    return mp;
}

/*
 * One run of a static mesh with the state fast3d set for it (gfx_pc.cpp
 * gevr_mesh_draw_run): what gfx_opengl_draw_triangles does for a batch, from
 * the mesh's buffers through its program's mesh variant. false where only the
 * vertex ring will do: scope-only sights, HUD/menu captures and line mode.
 * World scope captures retain the mesh VAO and this draw's parameters.
 */
static bool gfx_opengl_draw_mesh(void** gpu, const void* vertices, uint32_t num_vertices, const uint32_t* indices,
                                 uint32_t num_indices, uint32_t first, uint32_t count,
                                 const struct GfxMeshDrawParams* p)
{
    // fast3d's program: the one bound, or the one put back when the run before settles
    struct ShaderProgram* base = s_meshLazyBase != NULL ? s_meshLazyBase : s_curPrg;
    if (!gevr_mesh_supported() || base == NULL || base->is_mesh || base->opt_grayscale ||
        p->num_inputs != base->num_inputs || s_scopeOnlyMask || gForceFlatShaderForMenu ||
        vr_dl_is_pause_or_menu || get_debug_VisCVG_flag()) {
        gevr_mesh_settle();
        return false;
    }
    auto& pool = p->skinned ? mesh_program_pool : static_program_pool;
    if (pool.find(make_pair(base->shader_id0, base->shader_id1)) == pool.end()) {
        gevr_mesh_settle();   // building one binds it
    }
    const unsigned made = s_meshGpuMade;
    GevrMeshGpu* g = gevr_mesh_gpu(gpu, vertices, num_vertices, indices, num_indices, p->skinned, p->world_vertices);
    struct ShaderProgram* mp = gevr_mesh_program(base, p->skinned);
    if (mp == NULL) {
        if (s_meshLazyBase != NULL) gevr_mesh_settle();   // a program known broken: nothing was built
        else gevr_mesh_rebind(base);   // building it bound it
        return false;
    }
    GevrCpuSection timing(GEVR_TIME_DRAW_BATCH);
    gevrFrameTimingCounters(1, count, 0, 0, 0, 0);
    // The run before left its program, array, clip and culling bound (made: a
    // new mesh's buffers went up since, with the ring's array bound after).
    const bool kept = s_meshLazyBase != NULL;
    if (!kept || s_curPrg != mp) {
        gevr_mesh_bind(mp);
    } else {
        gevr_mesh_refresh(mp);
    }
    gevr_mesh_uniforms(mp, p);
    // gfx_opengl_draw_triangles' per-draw uniforms, for this world draw
    gevr_set_decal_bias((s_isDecal && s_decalMode == 2) ? gfx_decal_proj_z * s_decalA : 0.0f);
    if (gevrZDebugMode != 0) {
        s_zDebugCount[s_zDebugClass]++;
    }
    if (mp->zTintLocation >= 0) {
        glUniform4fv(mp->zTintLocation, 1, s_zDebugTints[gevrZDebugMode == 1 ? s_zDebugClass : 5]);
    }
    gevr_eye_present_draw();
    gevr_dl_apply_live(mp);   // #386
    /* a flat screen's Diorama: the table's box round Bean's rooms and bodies too, and the rooms' roofs cut */
    if (mp->dioramaGen != s_dioramaGen) gfx_opengl_apply_diorama_uniforms(mp);
    gfx_opengl_diorama_room(mp, gevrRoomDl);
    {
        float envMargin = GEVR_ENVDEPTH_MARGIN;
        const int envPortal = gevrEnvDepthPortalRule(s_portalMode, &envMargin);
        gevr_env_apply(mp, s_eyeHand < 0 ? envPortal : 0, envMargin);   // the house's room depth (a slice's rooms: none)
    }
    if (!kept || made != s_meshGpuMade || s_meshLazyVao != g->vao) glBindVertexArray(g->vao);
    if (!kept) gevr_mesh_clip(true);
    if (!kept || s_meshLazyCull != p->cull) gevr_mesh_cull(p->cull);
    gevr_scope_keep_mesh(g->vao, (GLint)first, (GLsizei)count, p);
    if (!gevr_eye_draw_deferred()) {   // else the replay draws it in its XR frame
        s_drawElements = true;
        s_issueGunDecal = gevrGunDl;
        gevr_issue_draw((GLint)first, (GLsizei)count, gevr_band_decal(), gevrRoomDl && s_isDecal, 0.0f, false);
        s_drawElements = false;
    }
    if (s_eyeRec) {
        s_eyeMeshes.push_back({ g->vao, *p });
        s_eyeKeepMesh = (uint32_t)s_eyeMeshes.size();
        s_envWorldDraw = s_eyeHand < 0 && gevrEnvDepthPortalRule(s_portalMode, NULL);
        gevr_eye_keep((GLint)first, (GLsizei)count, false);
        s_envWorldDraw = false;
        s_eyeKeepMesh = 0;
    }
    // left bound for the next run: gevr_mesh_settle() puts fast3d's back
    s_meshLazyBase = base;
    s_meshLazyVao = g->vao;
    s_meshLazyCull = p->cull;
    return true;
}

typedef void (APIENTRY* DEBUGPROC)(GLenum source,
                                   GLenum type,
                                   GLuint id,
                                   GLenum severity,
                                   GLsizei length,
                                   const GLchar* message,
                                   const void* userParam);

static void APIENTRY gl_debug(GLenum source, GLenum type, GLuint id, GLenum severity, GLsizei length, const GLchar* msg, const void* p) {
    sysLogPrintf(LOG_WARNING, "GL: (%05x) %s", id, msg);
}

static void gfx_opengl_enable_debug(void) {
    if (GLAD_GL_KHR_debug) {
        glEnable(GL_DEBUG_OUTPUT);
    }
    if (glDebugMessageControl != NULL) {
        // enable everything except some specific spam messages
        const GLuint disable[] = {
                0x20061, /* "Framebuffer detailed info" */
                0x20071  /* "Buffer detailed info" */
        };
        glDebugMessageControl(GL_DONT_CARE, GL_DONT_CARE, GL_DONT_CARE, 0, NULL, GL_TRUE);
        glDebugMessageControl(GL_DEBUG_SOURCE_API, GL_DEBUG_TYPE_OTHER, GL_DONT_CARE, 2, disable, GL_FALSE);
    }
    if (glDebugMessageCallback != NULL) {
        glDebugMessageCallback(gl_debug, NULL);
    }
}

static bool gfx_opengl_supports_framebuffers(void) {
    if (GLVersion.major > 2) {
        // GL3.0+ supports everything we need, but we'll still check it for sanity
        return (glad_glFramebufferRenderbuffer && glad_glBlitFramebuffer && glad_glRenderbufferStorageMultisample);
    }
    if (GLAD_GL_ARB_framebuffer_object) {
        // some implementations might be missing these functions
        return (glad_glBlitFramebuffer && glad_glRenderbufferStorageMultisample);
    }
    if (GLAD_GL_EXT_framebuffer_object && GLAD_GL_EXT_framebuffer_blit && GLAD_GL_EXT_framebuffer_multisample) {
        // sanity check
        return (glad_glFramebufferRenderbuffer && glad_glBlitFramebuffer && glad_glRenderbufferStorageMultisample);
    }
    // nothing supported
    return false;
}

static bool gfx_opengl_supports_shaders(void) {
    if (GLVersion.major > 2) {
        // should support GLSL 1.30 or higher
        return true;
    }

    // check supported GLSL version
    const char* ver = (const char*)glGetString(GL_SHADING_LANGUAGE_VERSION);
    if (ver) {
        int maj = 0, min = 0;
        sscanf(ver, "%d.%d", &maj, &min);
        if (maj > 1 || (maj == 1 && min > 20)) {
            // above 1.20, it should be fine
            return true;
        }
    }

    // check for an extension that adds textureSize
    return GLAD_GL_EXT_gpu_shader4;
}

#if (defined(GEVR_PC) && !defined(GEVR_WEB)) || defined(GEVR_NATIVE_SERVICES)
extern "C" void pcReportSetGpu(const char* text);
#endif

static void gfx_opengl_log_info(void) {
    const char* version = (const char*)glGetString(GL_VERSION);
    const char* vendor = (const char*)glGetString(GL_VENDOR);
    const char* renderer = (const char*)glGetString(GL_RENDERER);
    const char* glsl_version = (const char*)glGetString(GL_SHADING_LANGUAGE_VERSION);
    sysLogPrintf(LOG_NOTE, "GL: version: %s", version ? version : "unknown");
    sysLogPrintf(LOG_NOTE, "GL: vendor: %s", vendor ? vendor : "unknown");
    sysLogPrintf(LOG_NOTE, "GL: renderer: %s", renderer ? renderer : "unknown");
    sysLogPrintf(LOG_NOTE, "GL: GLSL version: %s", glsl_version ? glsl_version : "unknown");
    sysLogPrintf(LOG_NOTE, "GL: ARB_framebuffer_object: %s", gfx_opengl_supports_framebuffers() ? "yes" : "no");
    sysLogPrintf(LOG_NOTE, "GL: ARB_depth_clamp: %s", GLAD_GL_ARB_depth_clamp ? "yes" : "no");
    sysLogPrintf(LOG_NOTE, "GL: ARB_texture_mirror_clamp_to_edge: %s", GLAD_GL_ARB_texture_mirror_clamp_to_edge ? "yes" : "no");
}

static void* gl_load_proc(const char* name) {
    void* ret = SDL_GL_GetProcAddress(name);
    if (ret) {
        return ret;
    }

    // try with postfixes
    static const char* post[] = { "ARB", "EXT" };
    char tmp[256] = { 0 };
    for (size_t i = 0; i < sizeof(post) / sizeof(*post); ++i) {
        snprintf(tmp, sizeof(tmp), "%s%s", name, post[i]);
        ret = SDL_GL_GetProcAddress(tmp);
        if (ret) {
            return ret;
        }
    }

    sysLogPrintf(LOG_ERROR, "GL: could not find function: %s", name);

    return NULL;
}

#ifndef __ANDROID__ // if PC
// VR try to fix camspy bug on AMD graphic card
typedef void (APIENTRY *PFNGLTEXTUREBARRIERPROC)(void);
static PFNGLTEXTUREBARRIERPROC glTextureBarrier_ptr = nullptr;
static bool gl_has_texture_barrier = false;

static void gfx_opengl_init_texture_barrier(void) {
    glTextureBarrier_ptr = (PFNGLTEXTUREBARRIERPROC)SDL_GL_GetProcAddress("glTextureBarrier");
    if (!glTextureBarrier_ptr) {
        glTextureBarrier_ptr = (PFNGLTEXTUREBARRIERPROC)SDL_GL_GetProcAddress("glTextureBarrierNV");
    }
    gl_has_texture_barrier = (glTextureBarrier_ptr != nullptr);

    sysLogPrintf(LOG_NOTE, "GL texture_barrier: %s", gl_has_texture_barrier ? "yes" : "no");
}

static void gl_texture_barrier_safe(void) {
    if (gl_has_texture_barrier && glTextureBarrier_ptr) {
        glTextureBarrier_ptr();
    }

    else {
        glFinish();
    }
}
#endif
//---

static void gfx_opengl_init_extensions(void) {
    // patch some extension values and pointers
#ifdef GEVR
    /*
     * PORT: glad only looks for GL_EXT_depth_clamp in its GLES2 loader, and we
     * load GLES through the desktop one, so the Quest (which has it) always fell
     * back to the z *= 0.3 hack below and lost ~3x depth precision - bullet holes
     * and wall decals cropped and fought their walls at a slant. Ask the driver.
     */
    if (gl_es && !GLAD_GL_EXT_depth_clamp && glGetStringi && GLVersion.major >= 3) {
        GLint n = 0;
        glGetIntegerv(GL_NUM_EXTENSIONS, &n);
        for (GLint i = 0; i < n; i++) {
            const char *ext = (const char *)glGetStringi(GL_EXTENSIONS, i);
            if (ext && strcmp(ext, "GL_EXT_depth_clamp") == 0) {
                GLAD_GL_EXT_depth_clamp = 1;
                break;
            }
        }
    }
#endif
    if (!GLAD_GL_ARB_depth_clamp) {
        if (GLAD_GL_EXT_depth_clamp || GLAD_GL_NV_depth_clamp) {
            GLAD_GL_ARB_depth_clamp = 1;
        }
        else if (!gl_es && GLVersion.major >= 3) {
            // GL3.2+ should have depth_clamp as part of the spec, but some devices don't report it for some reason
            GLAD_GL_ARB_depth_clamp = (GLVersion.major > 3 || (GLVersion.major == 3 && GLVersion.minor >= 2));
        }
    }

    if (!GLAD_GL_ARB_texture_mirror_clamp_to_edge) {
        GLAD_GL_ARB_texture_mirror_clamp_to_edge = GLAD_GL_EXT_texture_mirror_clamp_to_edge;
    }

    if (GLVersion.major < 3 && !GLAD_GL_ARB_framebuffer_object) {
        if (GLAD_GL_EXT_framebuffer_object && GLAD_GL_EXT_framebuffer_blit && GLAD_GL_EXT_framebuffer_multisample) {
            // because of the way glad works we'll have to copy the pointers over
            glad_glGenFramebuffers = glad_glGenFramebuffersEXT;
            glad_glGenRenderbuffers = glad_glGenRenderbuffersEXT;
            glad_glDeleteFramebuffers = glad_glDeleteFramebuffersEXT;
            glad_glDeleteRenderbuffers = glad_glDeleteRenderbuffersEXT;
            glad_glBindFramebuffer = glad_glBindFramebufferEXT;
            glad_glBindRenderbuffer = glad_glBindRenderbufferEXT;
            glad_glFramebufferRenderbuffer = glad_glFramebufferRenderbufferEXT;
            glad_glFramebufferTexture2D = glad_glFramebufferTexture2DEXT;
            glad_glRenderbufferStorage = glad_glRenderbufferStorageEXT;
            glad_glRenderbufferStorageMultisample = glad_glRenderbufferStorageMultisampleEXT;
            glad_glBlitFramebuffer = glad_glBlitFramebufferEXT;
        }
    }


}


static void gfx_opengl_init(void) {
    gevr_mesh_settle();
    if (!gladLoadGLLoader(gl_load_proc) || glGetString == NULL || glEnable == NULL) {
        sysFatalError("Could not load OpenGL.\nReported SDL error: %s", SDL_GetError());
    }
    // glad's desktop loader stops at GL 4.1, and the screen target (vr_screen.cpp)
    // allocates with glTexStorage3D (GL 4.2, GLES 3.0): fetched from the driver.
    // Every build: on the Quest glad never loads it either, and without it
    // gfx_opengl_init_multiview turned multiview off and OpenXR could not start.
    if (!glad_glTexStorage3D) {
        glad_glTexStorage3D = (PFNGLTEXSTORAGE3DPROC)SDL_GL_GetProcAddress("glTexStorage3D");
    }
    // The same for GLES 3.0's uniform blocks and instancing, which glad files
    // under GL 3.1: ANGLE says "OpenGL ES 3.0", so the Apple builds had none,
    // and SpaceWarp's skinned motion programs called a null
    // glUniformBlockBinding on Vision Pro.
#define GEVR_GL_FILL(name, type) \
    if (!glad_##name) glad_##name = (type)SDL_GL_GetProcAddress(#name)
    GEVR_GL_FILL(glGetUniformBlockIndex, PFNGLGETUNIFORMBLOCKINDEXPROC);
    GEVR_GL_FILL(glUniformBlockBinding, PFNGLUNIFORMBLOCKBINDINGPROC);
    GEVR_GL_FILL(glGetActiveUniformBlockiv, PFNGLGETACTIVEUNIFORMBLOCKIVPROC);
    GEVR_GL_FILL(glBindBufferBase, PFNGLBINDBUFFERBASEPROC);
    GEVR_GL_FILL(glBindBufferRange, PFNGLBINDBUFFERRANGEPROC);
    GEVR_GL_FILL(glGetIntegeri_v, PFNGLGETINTEGERI_VPROC);
    GEVR_GL_FILL(glCopyBufferSubData, PFNGLCOPYBUFFERSUBDATAPROC);
    GEVR_GL_FILL(glDrawArraysInstanced, PFNGLDRAWARRAYSINSTANCEDPROC);
    GEVR_GL_FILL(glDrawElementsInstanced, PFNGLDRAWELEMENTSINSTANCEDPROC);
    GEVR_GL_FILL(glVertexAttribDivisor, PFNGLVERTEXATTRIBDIVISORPROC);
    GEVR_GL_FILL(glTexImage3D, PFNGLTEXIMAGE3DPROC);
    GEVR_GL_FILL(glUniform2uiv, PFNGLUNIFORM2UIVPROC);
#undef GEVR_GL_FILL

    // check if we're using ES or core, which have more limited feature sets
    int val = 0;
#if defined(GEVR_IOS) || defined(GEVR_WEB)
    val = SDL_GL_CONTEXT_PROFILE_ES;   // ANGLE's ES 3.0 context (iOS) or WebGL2 (Emscripten)
#else
    SDL_GL_GetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, &val);
#endif
    gl_core_profile = (val == SDL_GL_CONTEXT_PROFILE_CORE);
    gl_es = (val == SDL_GL_CONTEXT_PROFILE_ES);

    gfx_opengl_init_extensions();
    // GoldenEye: static meshes made in an older context are gone with it
    s_glGeneration++;
    s_skinPaletteBuffer = 0; // the previous context owns the old name
    s_skinPaletteUploaded = false;
    s_meshDrawUniforms.clear();
    s_meshClipDistance = false;
    if (!gl_es && GLVersion.major >= 3) {
        s_meshClipDistance = true;
    } else if (gl_es && glGetStringi && GLVersion.major >= 3) {
        GLint n = 0;
        glGetIntegerv(GL_NUM_EXTENSIONS, &n);
        for (GLint i = 0; i < n && !s_meshClipDistance; i++) {
            const char *ext = (const char *)glGetStringi(GL_EXTENSIONS, i);
            s_meshClipDistance = ext && strcmp(ext, "GL_EXT_clip_cull_distance") == 0;
        }
    }
    sysLogPrintf(LOG_NOTE, "GL: depth clamp: %s (EXT %d, NV %d, es %d)", GLAD_GL_ARB_depth_clamp ? "yes" : "no (z *= 0.3 hack)",
                 GLAD_GL_EXT_depth_clamp, GLAD_GL_NV_depth_clamp, gl_es ? 1 : 0);

#ifndef ANDROID // if PC
    gfx_opengl_init_texture_barrier(); // VR AMD fix
#endif

    if (sysArgCheck("--debug-gl")) {
        gfx_opengl_enable_debug();
    }
    // The renderer and its driver, every run: a crash report carries the run's log,
    // and a driver's own crash (reports #55, in NVIDIA's OpenGL driver) needs them
    gfx_opengl_log_info();
#if (defined(GEVR_PC) && !defined(GEVR_WEB)) || defined(GEVR_NATIVE_SERVICES)
    {
        const char* renderer = (const char*)glGetString(GL_RENDERER);
        const char* version = (const char*)glGetString(GL_VERSION);
        char gpu[256];
        snprintf(gpu, sizeof(gpu), "%s, GL %s", renderer ? renderer : "unknown", version ? version : "unknown");
        pcReportSetGpu(gpu);   // the report's device line (port/pc/pc_reports.cpp)
    }
#endif

    if (GLVersion.major < 2 || (GLVersion.major == 2 && GLVersion.minor < 1)) {
        const char* ver = (const char*)glGetString(GL_VERSION);
        sysFatalError("Could not load OpenGL 2.1.\nReported version: %d.%d (%s)",
                      GLVersion.major, GLVersion.minor, ver ? ver : "unknown");
    }

    if (!gfx_opengl_supports_shaders()) {
        sysLogPrintf(LOG_WARNING, "GL: GLSL 1.30 may be unsupported");
        // maybe replace this with sysFatalError, although the GLSL compiler will cause that later anyway
    }

    if (!gfx_framebuffers_enabled) {
        sysLogPrintf(LOG_WARNING, "GL: framebuffer effects disabled by user");
    }
    else if (!gfx_opengl_supports_framebuffers()) {
        sysLogPrintf(LOG_WARNING, "GL: GL_ARB_framebuffer_object unsupported, framebuffer effects disabled");
        gfx_framebuffers_enabled = false;
    }

    if ((GLVersion.major < 4 || GLVersion.minor < 4) && !GLAD_GL_ARB_texture_mirror_clamp_to_edge) {
        // GL_MIRROR_CLAMP_TO_EDGE unsupported
        gl_mirror_clamp = GL_MIRRORED_REPEAT;
    }

    // determine GLSL version
    if (gl_es) {
        // ES has its own numbering scheme, but it should support 300 even on 3.1 and 3.2
        gl_glsl_version = 300;
        snprintf(gl_glsl_version_str, sizeof(gl_glsl_version_str), "%d es", gl_glsl_version);
    }
    else if (!gl_core_profile) {
        // in compatibility profile we can just request the lowest possible version
#if defined(ANDROID) || defined(GEVR_GLES) // VR, and iOS's GLES
        gl_glsl_version = 130;
#else
        gl_glsl_version = 330;
#endif
        snprintf(gl_glsl_version_str, sizeof(gl_glsl_version_str), "%d", gl_glsl_version);
    }
    else {
        // otherwise we have to pick a specific version
        if (GLVersion.major == 3 && GLVersion.minor == 2) {
            // 3.2 core is the earliest core version and it follows the old numbering scheme
            gl_glsl_version = 150;
        }
        else {
            // 3.3 and above follow the new numbering scheme
            gl_glsl_version = GLVersion.major * 100 + GLVersion.minor * 10;
        }
        snprintf(gl_glsl_version_str, sizeof(gl_glsl_version_str), "%d core", gl_glsl_version);
    }

    // VR (and the flat PC game, which draws through the Quest's screen target: gfx_pc.cpp gfx_run)
    gfx_opengl_init_multiview();
#if (defined(GEVR_PCVR) || defined(GEVR_PC)) && !defined(GEVR_WEB)
    {
        // PC VR: log the first errors the driver reports, with its own message
        // (GEVR_GL_DEBUG=1 asks for a debug context, which reports them all)
        typedef void (APIENTRY *DebugCallbackProc)(GLDEBUGPROC, const void *);
        DebugCallbackProc debugCallback = (DebugCallbackProc)SDL_GL_GetProcAddress("glDebugMessageCallback");
        if (!debugCallback) {   // GLES (ANGLE on iOS): KHR_debug's name
            debugCallback = (DebugCallbackProc)SDL_GL_GetProcAddress("glDebugMessageCallbackKHR");
        }
        if (debugCallback) {
            glEnable(0x92E0 /* GL_DEBUG_OUTPUT */);
            // Errors only: the driver formats no other message. Synchronous only
            // for a debug run (GEVR_GL_DEBUG=1: the call is on the stack for the
            // trap); always on, it cost NVIDIA its threaded optimisation.
            typedef void (APIENTRY *DebugControlProc)(GLenum, GLenum, GLenum, GLsizei, const GLuint *, GLboolean);
            DebugControlProc debugControl = (DebugControlProc)SDL_GL_GetProcAddress("glDebugMessageControl");
            if (!debugControl) debugControl = (DebugControlProc)SDL_GL_GetProcAddress("glDebugMessageControlKHR");
            if (debugControl && !getenv("GEVR_GL_DEBUG")) {
                debugControl(GL_DONT_CARE, GL_DONT_CARE, GL_DONT_CARE, 0, nullptr, GL_FALSE);
                debugControl(GL_DONT_CARE, 0x824C /* GL_DEBUG_TYPE_ERROR */, GL_DONT_CARE, 0, nullptr, GL_TRUE);
            }
            if (getenv("GEVR_GL_DEBUG")) glEnable(0x8242 /* GL_DEBUG_OUTPUT_SYNCHRONOUS */);
            debugCallback([](GLenum source, GLenum type, GLuint id, GLenum severity, GLsizei length,
                             const GLchar *message, const void *) {
                static int logged;
                if (type != 0x824C /* GL_DEBUG_TYPE_ERROR */ || logged >= 40) return;
                logged++;
                sysLogPrintf(LOG_WARNING, "GL error %u: %.*s", id, (int)length, message);
                gevr_gl_error_trap();
            }, nullptr);
        }
    }
#endif

    glGenBuffers(1, &opengl_vbo);
    glBindBuffer(GL_ARRAY_BUFFER, opengl_vbo);
    {
        typedef void (*PFN_BufferStorageEXT)(GLenum, GLsizeiptr, const void *, GLbitfield);
        PFN_BufferStorageEXT bufferStorage = (PFN_BufferStorageEXT)SDL_GL_GetProcAddress("glBufferStorageEXT");
        bool ringOk = gl_es;
#ifdef GEVR_WEB
        // WebGL2 does not expose GL_EXT_buffer_storage / glMapBufferRange: use the glBufferData path.
        ringOk = false;
        bufferStorage = NULL;
#else
        if (gl_es) {
            // GLES: the entry point can resolve without the extension (ANGLE on
            // Metal under Klepton), and then storage and map only set errors.
            GLint numExts = 0;
            glGetIntegerv(GL_NUM_EXTENSIONS, &numExts);
            ringOk = false;
            for (GLint i = 0; i < numExts && !ringOk; i++) {
                const char* e = (const char*)glGetStringi(GL_EXTENSIONS, i);
                ringOk = e && strcmp(e, "GL_EXT_buffer_storage") == 0;
            }
        } else {
            // Desktop GL (PC): the same ring through ARB_buffer_storage. Without
            // it the eye pass can't be kept, and the XR frames between game
            // frames (90 Hz over 60) showed the last image again: judder
            // against the head and hands (issue #53's, on PC VR).
            const char* e = (const char*)glGetString(GL_EXTENSIONS);
            ringOk = e && strstr(e, "GL_ARB_buffer_storage") != NULL;
            bufferStorage = ringOk ? (PFN_BufferStorageEXT)SDL_GL_GetProcAddress("glBufferStorage") : NULL;
        }
        // tests: the staged ring the web and ANGLE builds draw with, on a PC
        // (tools/gevr_interp_capture.py --staged)
        if (getenv("GEVR_GL_STAGED") != NULL) ringOk = false;
#endif
        const GLbitfield flags = GL_MAP_WRITE_BIT | 0x0040 /* PERSISTENT */ | 0x0080 /* COHERENT */;
        const GLsizeiptr segment = (GLsizeiptr)(!gl_es ? 48 : 16) << 20;
        if (ringOk && bufferStorage != NULL && glMapBufferRange != NULL && glFenceSync != NULL) {
            while (glGetError() != GL_NO_ERROR) {}
            bufferStorage(GL_ARRAY_BUFFER, segment * GEVR_PM_SEGMENTS, NULL, flags);
            if (glGetError() == GL_NO_ERROR) {
                s_pmPtr = (uint8_t *)glMapBufferRange(GL_ARRAY_BUFFER, 0, segment * GEVR_PM_SEGMENTS, flags);
                if (glGetError() != GL_NO_ERROR) s_pmPtr = NULL;
            }
            if (s_pmPtr) {
                s_pmSegSize = segment;
            } else {
                // Immutable storage may exist without a mapping: start over with
                // a plain buffer for the glBufferData path.
                glBindBuffer(GL_ARRAY_BUFFER, 0);
                glDeleteBuffers(1, &opengl_vbo);
                glGenBuffers(1, &opengl_vbo);
                glBindBuffer(GL_ARRAY_BUFFER, opengl_vbo);
            }
        }
        // No mapped ring (Vision Pro, iPhone and Apple TV on ANGLE, WebGL2, a
        // driver without buffer storage): the staged ring (see s_stageRing), so
        // frames between game ticks can still be drawn (docs/high-refresh.md).
        // The Vision Pro's always; the others' only while they are wanted.
        if (!s_pmPtr) {
#ifdef GEVR_VISIONOS
            s_pmPtr = (uint8_t *)malloc((size_t)segment * GEVR_PM_SEGMENTS);
            s_stageRing = s_stageAlways = s_pmPtr != NULL;
            if (s_stageRing) s_pmSegSize = segment;
#else
            s_stageSegment = segment;
#endif
        }
        if (s_stageSegment) {
            sysLogPrintf(LOG_NOTE, "GL: persistent vertex buffer off (glBufferData per draw); "
                         "staged (3 x %d MB in memory) while frames between ticks are wanted",
                         (int)(s_stageSegment >> 20));
        } else if (s_stageRing) {
            sysLogPrintf(LOG_NOTE, "GL: persistent vertex buffer staged (3 x %d MB in memory, a segment a replay)",
                         (int)(s_pmSegSize >> 20));
        } else if (s_pmPtr) {
            sysLogPrintf(LOG_NOTE, "GL: persistent vertex buffer on (3 x %d MB)", (int)(s_pmSegSize >> 20));
        } else {
            sysLogPrintf(LOG_NOTE, "GL: persistent vertex buffer off (glBufferData per draw)");
        }
    }

    if (gl_core_profile || gl_es) {
        // warn the user that odd behavior can occur
        sysLogPrintf(LOG_WARNING, "GL: using core profile or ES, watch out for errors");
    }
    if (gl_core_profile || gl_es
#ifdef GEVR_FLAT
        || (GLVersion.major >= 3 && glGenVertexArrays != NULL)
#endif
    ) {
        // core/ES and static meshes need a VAO for fast3d's vertex ring
        glGenVertexArrays(1, &opengl_vao);
        glBindVertexArray(opengl_vao);
    }
    sysLogPrintf(LOG_NOTE, "GL: static meshes %s", !gevr_mesh_supported() ? "off"
                 : s_meshClipDistance ? "on (far reject: clip distance)" : "on (far reject: no depth clamp)");

    if (GLAD_GL_ARB_depth_clamp) {
        glEnable(GL_DEPTH_CLAMP);
        /*
         * PORT: depth clamp pins anything past the squashed far plane to the
         * far depth, which equalled the cleared depth, so the opaque GL_LESS
         * test threw it away. The N64's clamped far z sits just in front of
         * its cleared z buffer and draws; end the range a step short of 1.0 so
         * it does here too. glad's desktop loader leaves glDepthRangef null on
         * GLES (calling it crashed at start), so ask the driver.
         */
        typedef void (*PFN_DepthRangef)(GLfloat, GLfloat);
        PFN_DepthRangef depthRangef = (PFN_DepthRangef)SDL_GL_GetProcAddress("glDepthRangef");
        if (depthRangef) {
            depthRangef(0.0f, 1.0f - 1.0f / 65536.0f);
        }
    }
    glDepthFunc(GL_LEQUAL);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

#ifndef ANDROID // if PC
    mirror_apply_size(mirror_enabled); // VR
#endif
    framebuffers.resize(1); // for the default screen buffer

}


static void gfx_opengl_on_resize(void) {
    gevr_mesh_settle();
}

static void gevr_vol_prewarm(void);

static void gfx_opengl_start_frame(void) {
    gevr_mesh_settle();
    if (opengl_vao) glBindVertexArray(opengl_vao);
    frame_count++;
    gevr_decal_switch_poll();
    gevr_zdebug_poll();
    gevr_vol_prewarm();
    s_portalMode = GEVR_PORTAL_OFF;   // a list cut short inside a breach slice does not carry on

    gVrMenuLWasClearedThisFrame = false;
    gVrMenuLCaptureDepth = 0;

    gVrMenuHWasClearedThisFrame = false;
    gVrMenuHCaptureDepth = 0;

    gVrMenuPWasClearedThisFrame = false;
    gVrMenuPCaptureDepth = 0;

}

static void gfx_opengl_end_frame(void) {
    gevr_mesh_settle();
    glFlush();

}

static void gfx_opengl_finish_render(void) {
    gevr_mesh_settle();

}

static int gfx_opengl_create_framebuffer() {
    gevr_mesh_settle();
    size_t i = framebuffers.size();
    framebuffers.resize(i + 1);

    GLuint clrbuf;
    glGenTextures(1, &clrbuf);
    glBindTexture(GL_TEXTURE_2D, clrbuf);

    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);


    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glBindTexture(GL_TEXTURE_2D, 0);
    framebuffers[i].clrbuf = clrbuf;

    if (!gfx_framebuffers_enabled) {
        return i;
    }

    GLuint clrbuf_msaa;
    glGenRenderbuffers(1, &clrbuf_msaa);
    framebuffers[i].clrbuf_msaa = clrbuf_msaa;

    GLuint rbo;
    glGenRenderbuffers(1, &rbo);
    glBindRenderbuffer(GL_RENDERBUFFER, rbo);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, 1, 1);
    glBindRenderbuffer(GL_RENDERBUFFER, 0);
    framebuffers[i].rbo = rbo;

    GLuint fbo;
    glGenFramebuffers(1, &fbo);
    framebuffers[i].fbo = fbo;

    return i;
}

#ifndef GL_MAX_SAMPLES
#define GL_MAX_SAMPLES 0x8D57
#endif
// A flat game's Anti-aliasing (video.c Video.MSAA, up to 16 in the config) held to the
// GPU's most: more samples than it takes leave the framebuffer incomplete, the game black
static uint32_t gevr_fb_samples(uint32_t msaa_level) {
    static GLint s_maxSamples = -1;
    if (msaa_level <= 1) return msaa_level;
    if (s_maxSamples < 0) {
        s_maxSamples = 4;
        glGetIntegerv(GL_MAX_SAMPLES, &s_maxSamples);
        if (glGetError() != GL_NO_ERROR || s_maxSamples < 1) s_maxSamples = 1;
    }
    return msaa_level > (uint32_t)s_maxSamples ? (uint32_t)s_maxSamples : msaa_level;
}

static void gfx_opengl_update_framebuffer_parameters(int fb_id, uint32_t width, uint32_t height, uint32_t msaa_level,
                                                     bool opengl_invert_y, bool render_target, bool has_depth_buffer,
                                                     bool can_extract_depth) {
    gevr_mesh_settle();
    msaa_level = gevr_fb_samples(msaa_level);

    if (fb_id < 0 || fb_id >= (int)framebuffers.size()) {
        return;
    }


    Framebuffer& fb = framebuffers[fb_id];
    // Multiview FBO 0 is managed by vr_openxr.cpp, just update the size
    if (fb_id == 0 && !framebuffers.empty() && framebuffers[0].is_multiview) {
        framebuffers[0].width = width;
        framebuffers[0].height = height;
        return;
    }

    width = max(width, 1U);
    height = max(height, 1U);

    if (gfx_framebuffers_enabled) {
        glBindFramebuffer(GL_FRAMEBUFFER, fb.fbo);

        if (fb_id != 0) {
            if (fb.width != width || fb.height != height || fb.msaa_level != msaa_level) {
                if (msaa_level <= 1) {
                    glBindTexture(GL_TEXTURE_2D, fb.clrbuf);
                    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);

                    glBindTexture(GL_TEXTURE_2D, 0);
                    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, fb.clrbuf, 0);
                }
                else {
                    glBindRenderbuffer(GL_RENDERBUFFER, fb.clrbuf_msaa);
                    glRenderbufferStorageMultisample(GL_RENDERBUFFER, msaa_level, GL_RGBA8, width, height);
                    glBindRenderbuffer(GL_RENDERBUFFER, 0);
                    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, fb.clrbuf_msaa);
                }
            }

            if (has_depth_buffer &&
                (fb.width != width || fb.height != height || fb.msaa_level != msaa_level || !fb.has_depth_buffer)) {
                glBindRenderbuffer(GL_RENDERBUFFER, fb.rbo);
                if (msaa_level <= 1) {
                    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, width, height);
                }
                else {
                    glRenderbufferStorageMultisample(GL_RENDERBUFFER, msaa_level, GL_DEPTH24_STENCIL8, width, height);
                }
                glBindRenderbuffer(GL_RENDERBUFFER, 0);
            }

            if (!fb.has_depth_buffer && has_depth_buffer) {
                glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, fb.rbo);
            }
            else if (fb.has_depth_buffer && !has_depth_buffer) {
                glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, 0);
            }
        }
    }
    else {
        has_depth_buffer = false;
    }

    fb.width = width;
    fb.height = height;
    fb.has_depth_buffer = has_depth_buffer;
    fb.msaa_level = msaa_level;
    fb.invert_y = opengl_invert_y;
}

bool gfx_opengl_start_draw_to_framebuffer(int fbid, float noisescale) {
    gevr_mesh_settle();
    if (gfx_framebuffers_enabled && fbid < (int)framebuffers.size()) {
        Framebuffer& fb = framebuffers[fbid];

        if (noisescale != 0.0f) {
            current_noise_scale = 1.0f / noisescale;
        }

        // The early tick's eye pass keeps its draws for the replay: the eye
        // framebuffer still holds the image the compositor was handed.
        glBindFramebuffer(GL_FRAMEBUFFER, fbid == 0 && s_eyeRecordOnly ? 0 : fb.fbo);
        current_framebuffer = fbid;

        //        LOGI("GL start_draw_to_fb: fbid=%d w=%u h=%u is_mv=%d",
        //                     fbid, fb.width, fb.height, fb.is_multiview);

        return true;
    }
    return false;
}



// ============================================================================
// VR Layers HUD/MENU LEFT Hand
// ============================================================================

static int gVrMenuFb = -1;
static int gVrMenuFbPrevious = -1;
extern "C" int  vr_get_internal_render_width(void);
extern "C" int  vr_get_internal_render_height(void);
static GLint gVrMenuPrevViewport[4] = {0, 0, 0, 0 };
static GLint gVrMenuCaptureViewport[4] = {0, 0, 0, 0 };
extern void gfx_flush(void);

static void gfx_opengl_vr_menu_fb_init(void) {
    int w = vr_get_internal_render_width();
    int h = vr_get_internal_render_height();

    if (gVrMenuFb < 0) {
        gVrMenuFb = gfx_opengl_create_framebuffer();
    }

    // Recreate/resize if the VR resolution has changed (e.g. on the first frame)
    gfx_opengl_update_framebuffer_parameters(
            gVrMenuFb,
            (uint32_t)w, (uint32_t)h,
            /*msaa_level=*/1,
            /*opengl_invert_y=*/false,
            /*render_target=*/true,
            /*has_depth_buffer=*/true,
            /*can_extract_depth=*/true
    );
}

bool gfx_vr_menu_L_dirty_and_clear(void) {
    gevr_mesh_settle();
    // GoldenEye: kept until the next game frame, see gfx_vr_menu_H_dirty_and_clear.
    return hud_L_was_drawn;
}

void gfx_vr_hud_capture_begin_L(void)
{
    gevr_mesh_settle();
    GevrProfileSection profile(GEVR_TIME_CAPTURE);
    gfx_flush();
    gfx_opengl_vr_menu_fb_init();

    if (gVrMenuLCaptureDepth++ > 0) {
        return;
    }
    gevr_capture_state_save(0);
    gfx_opengl_menu_capture_push();

    glGetIntegerv(GL_VIEWPORT, gVrMenuPrevViewport);
    gVrMenuFbPrevious = (int)current_framebuffer;

    gfx_opengl_start_draw_to_framebuffer(gVrMenuFb, 0.0f);

    int w = vr_get_internal_render_width();
    int h = vr_get_internal_render_height();

    glViewport(0, 0, w, h);
    glDisable(GL_SCISSOR_TEST);

    if (!gVrMenuLWasClearedThisFrame) {
        // GoldenEye: depth too - the stereo watch's pages must not test
        // against whatever an earlier frame left in this buffer.
        GLboolean depthMask = GL_TRUE;
        glGetBooleanv(GL_DEPTH_WRITEMASK, &depthMask);
        glDepthMask(GL_TRUE);
        glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glDepthMask(depthMask);
        gVrMenuLWasClearedThisFrame = true;
    }

    glEnable(GL_SCISSOR_TEST);
    glScissor(0, 0, w, h);

    gVrMenuCaptureViewport[0] = 0;
    gVrMenuCaptureViewport[1] = 0;
    gVrMenuCaptureViewport[2] = w;
    gVrMenuCaptureViewport[3] = h;
}


void gfx_vr_hud_capture_end_L(void)
{
    gevr_mesh_settle();
    GevrProfileSection profile(GEVR_TIME_CAPTURE);

    gfx_flush();

    if (gVrMenuLCaptureDepth <= 0) {
        gVrMenuLCaptureDepth = 0;
        return;
    }

    if (--gVrMenuLCaptureDepth > 0) {
        return;
    }

    gfx_opengl_menu_capture_pop();
    hud_L_was_drawn = true;


    if (gVrMenuFbPrevious >= 0) {
        gfx_opengl_start_draw_to_framebuffer(gVrMenuFbPrevious, 0.0f);
    }

    gVrMenuFbPrevious = -1;

    glViewport(
            gVrMenuPrevViewport[0],
            gVrMenuPrevViewport[1],
            gVrMenuPrevViewport[2],
            gVrMenuPrevViewport[3]);

    glScissor(
            gVrMenuPrevViewport[0],
            gVrMenuPrevViewport[1],
            gVrMenuPrevViewport[2],
            gVrMenuPrevViewport[3]);
    gevr_eye_capture_restored(gVrMenuPrevViewport, s_captureStates[0].scissor);   // issue #53
    gevr_capture_state_restore(0);
}

GLuint gfx_opengl_get_vr_menu_texture(void) {
    if (gVrMenuFb < 0) return 0;
    return framebuffers[gVrMenuFb].clrbuf;
}
//---


// ============================================================================
// VR - Second menu/HUD quad: RIGHT hand
// ============================================================================
static int  gVrMenuRFb          = -1;
static int  gVrMenuRFbPrevious  = -1;
static GLint gVrMenuRPrevViewport[4]    = {0, 0, 0, 0};
static GLint gVrMenuRCaptureViewport[4] = {0, 0, 0, 0};


static void gfx_opengl_vr_menu_R_fb_init(void)
{
    int w = vr_get_internal_render_width();
    int h = vr_get_internal_render_height();
    if (gVrMenuRFb < 0)
        gVrMenuRFb = gfx_opengl_create_framebuffer();
    gfx_opengl_update_framebuffer_parameters(
            gVrMenuRFb, (uint32_t)w, (uint32_t)h,
            /*msaalevel*/1, /*inverty*/false,
            /*rendertarget*/true, /*hasdepth*/true, /*canextractdepth*/true);
}

void gfx_vr_hud_capture_begin_R(void)
{
    gevr_mesh_settle();
    GevrProfileSection profile(GEVR_TIME_CAPTURE);
    gfx_flush();
    gfx_opengl_vr_menu_R_fb_init();
    gevr_capture_state_save(1);
    gfx_opengl_menu_capture_push();

    glGetIntegerv(GL_VIEWPORT, gVrMenuRPrevViewport);
    gVrMenuRFbPrevious = (int)current_framebuffer;
    gfx_opengl_start_draw_to_framebuffer(gVrMenuRFb, 0.0f);
    int w = vr_get_internal_render_width();
    int h = vr_get_internal_render_height();
    glViewport(0, 0, w, h);
    glDisable(GL_SCISSOR_TEST);
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_SCISSOR_TEST);
    glScissor(0, 0, w, h);
    gVrMenuRCaptureViewport[0] = 0;
    gVrMenuRCaptureViewport[1] = 0;
    gVrMenuRCaptureViewport[2] = w;
    gVrMenuRCaptureViewport[3] = h;
}

// Alpha bounds are measured through a fenced pixel-pack ring. Poll every
// capture, including frames that do not request a new measurement.
extern "C" bool gfx_vr_menu_R_bbox(float out[4])
{
    return gfx_vr_hud_bounds_box(out);
}

extern "C" bool gfx_vr_menu_R_bbox_side(int side, float out[4])
{
    return gfx_vr_hud_bounds_side(side, out);
}

extern "C" s32 gevrAimModeOn(void);
static void gevr_measure_R_capture(void)
{
    GevrCpuSection timing(GEVR_TIME_HUD_READBACK);
    gfx_vr_hud_bounds_update(framebuffers[gVrMenuRFb].fbo,
        vr_get_internal_render_width(), vr_get_internal_render_height(), gevrAimModeOn());
}

void gfx_vr_hud_capture_end_R(void)
{
    gevr_mesh_settle();
    GevrProfileSection profile(GEVR_TIME_CAPTURE);
    hud_R_was_drawn = true;
    gfx_flush();
    gevr_measure_R_capture();
    gfx_opengl_menu_capture_pop();

    if (gVrMenuRFbPrevious >= 0)
        gfx_opengl_start_draw_to_framebuffer(gVrMenuRFbPrevious, 0.0f);
    gVrMenuRFbPrevious = -1;
    glViewport(gVrMenuRPrevViewport[0], gVrMenuRPrevViewport[1],
               gVrMenuRPrevViewport[2], gVrMenuRPrevViewport[3]);
    glScissor (gVrMenuRPrevViewport[0], gVrMenuRPrevViewport[1],
               gVrMenuRPrevViewport[2], gVrMenuRPrevViewport[3]);
    gevr_eye_capture_restored(gVrMenuRPrevViewport, s_captureStates[1].scissor);   // issue #53


    gevr_capture_state_restore(1);
}

GLuint gfx_opengl_get_vr_menu_texture_R(void)
{
    if (gVrMenuRFb < 0) return 0;
    return framebuffers[gVrMenuRFb].clrbuf;
}

bool gfx_vr_menu_R_dirty_and_clear(void) {
    gevr_mesh_settle();
    // GoldenEye: kept until the next game frame, see gfx_vr_menu_H_dirty_and_clear.
    bool v = hud_R_was_drawn;
    return v;
}

// ============================================================================
// --- VR - Third menu/HUD quad HEAD-LOCKED
// ============================================================================
static int gVrMenuHFb = -1;
static int gVrMenuHFbPrevious = -1;
static GLint gVrMenuHPrevViewport[4] = {0,0,0,0};
static GLint gVrMenuHCaptureViewport[4] = {0,0,0,0};


static void gfx_opengl_vr_menu_H_fb_init(void) {
    int w = vr_get_internal_render_width();
    int h = vr_get_internal_render_height();
    if (gVrMenuHFb <= 0)
        gVrMenuHFb = gfx_opengl_create_framebuffer();
    gfx_opengl_update_framebuffer_parameters(
            gVrMenuHFb, (uint32_t)w, (uint32_t)h,
            /*msaalevel=*/1, /*inverty=*/false,
            /*rendertarget=*/true, /*hasdepth=*/true, /*canextractdepth=*/true);
}

void gfx_vr_hud_capture_begin_H(void)
{
    gevr_mesh_settle();
    GevrProfileSection profile(GEVR_TIME_CAPTURE);
    gfx_flush();
    gfx_opengl_vr_menu_H_fb_init();

    if (gVrMenuHCaptureDepth++ > 0) {
        return;
    }
    gevr_capture_state_save(2);
    gfx_opengl_menu_capture_push();

    glGetIntegerv(GL_VIEWPORT, gVrMenuHPrevViewport);
    // Every independent capture starts with the same ordinary HUD transform.
    VrIsTitleLegal = true;
    s_uniCacheValid = false;
    gVrMenuHFbPrevious = (int)current_framebuffer;

    gfx_opengl_start_draw_to_framebuffer(gVrMenuHFb, 0.0f);

    int w = vr_get_internal_render_width();
    int h = vr_get_internal_render_height();

    glViewport(0, 0, w, h);
    glDisable(GL_SCISSOR_TEST);

    if (!gVrMenuHWasClearedThisFrame) {
        glClearColor(0.f, 0.f, 0.f, 0.f);
        glClear(GL_COLOR_BUFFER_BIT);
        gVrMenuHWasClearedThisFrame = true;
    }

    glEnable(GL_SCISSOR_TEST);
    glScissor(0, 0, w, h);

    gVrMenuHCaptureViewport[0] = 0;
    gVrMenuHCaptureViewport[1] = 0;
    gVrMenuHCaptureViewport[2] = w;
    gVrMenuHCaptureViewport[3] = h;
}


void gfx_vr_hud_capture_end_H(void)
{
    gevr_mesh_settle();
    GevrProfileSection profile(GEVR_TIME_CAPTURE);
    gfx_flush();

    if (gVrMenuHCaptureDepth <= 0) {
        gVrMenuHCaptureDepth = 0;
        return;
    }

    if (--gVrMenuHCaptureDepth > 0) {
        return;
    }

    gfx_opengl_menu_capture_pop();
    hud_H_was_drawn = true;

    if (gVrMenuHFbPrevious >= 0) {
        gfx_opengl_start_draw_to_framebuffer(gVrMenuHFbPrevious, 0.0f);
    }

    gVrMenuHFbPrevious = -1;

    glViewport(
            gVrMenuHPrevViewport[0],
            gVrMenuHPrevViewport[1],
            gVrMenuHPrevViewport[2],
            gVrMenuHPrevViewport[3]);

    glScissor(
            gVrMenuHPrevViewport[0],
            gVrMenuHPrevViewport[1],
            gVrMenuHPrevViewport[2],
            gVrMenuHPrevViewport[3]);
    gevr_eye_capture_restored(gVrMenuHPrevViewport, s_captureStates[2].scissor);   // issue #53
    gevr_capture_state_restore(2);
}

bool gfx_vr_menu_H_dirty_and_clear(void) {
    gevr_mesh_settle();
    // GoldenEye: the game draws at 60 Hz and the display runs at 72+, so a
    // captured HUD must stay up through the XR frames between game frames or
    // it flickers; gfx_vr_hud_H_new_frame (gfx_run) drops it instead.
    return hud_H_was_drawn;
}

// A new game frame is being drawn: whether it shows the head-locked HUD is
// decided by whether it captures one.
void gfx_vr_hud_H_new_frame(void) {
    gevr_mesh_settle();
    hud_H_was_drawn = false;
    hud_P_was_drawn = false;
    hud_R_was_drawn = false;
    hud_L_was_drawn = false;
    s_scopeDrawn[0] = s_scopeDrawn[1] = false;   // the scopes' images, likewise (issue #40)
}

GLuint gfx_opengl_get_vr_menu_texture_H(void) {
    if (gVrMenuHFb <= 0) return 0;
    return framebuffers[gVrMenuHFb].clrbuf;
}

// ============================================================================
// --- VR - the weapon panel (issue #10), a copy of the head-locked capture
// ============================================================================
static int gVrMenuPFb = -1;
static int gVrMenuPFbPrevious = -1;
static GLint gVrMenuPPrevViewport[4] = {0,0,0,0};

void gfx_vr_hud_capture_begin_P(void)
{
    gevr_mesh_settle();
    GevrProfileSection profile(GEVR_TIME_CAPTURE);
    gfx_flush();
    {
        int w = vr_get_internal_render_width();
        int h = vr_get_internal_render_height();
        if (gVrMenuPFb <= 0)
            gVrMenuPFb = gfx_opengl_create_framebuffer();
        gfx_opengl_update_framebuffer_parameters(
                gVrMenuPFb, (uint32_t)w, (uint32_t)h,
                /*msaalevel=*/1, /*inverty=*/false,
                /*rendertarget=*/true, /*hasdepth=*/true, /*canextractdepth=*/true);
    }

    if (gVrMenuPCaptureDepth++ > 0) {
        return;
    }
    gevr_capture_state_save(3);
    gfx_opengl_menu_capture_push();

    glGetIntegerv(GL_VIEWPORT, gVrMenuPPrevViewport);
    gVrMenuPFbPrevious = (int)current_framebuffer;

    gfx_opengl_start_draw_to_framebuffer(gVrMenuPFb, 0.0f);

    int w = vr_get_internal_render_width();
    int h = vr_get_internal_render_height();

    glViewport(0, 0, w, h);
    glDisable(GL_SCISSOR_TEST);

    if (!gVrMenuPWasClearedThisFrame) {
        glClearColor(0.f, 0.f, 0.f, 0.f);
        glDepthMask(GL_TRUE);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);   /* the item model is depth-tested */
        glDepthMask(current_depth_mask ? GL_TRUE : GL_FALSE);
        gVrMenuPWasClearedThisFrame = true;
    }

    glEnable(GL_SCISSOR_TEST);
    glScissor(0, 0, w, h);
}

void gfx_vr_hud_capture_end_P(void)
{
    gevr_mesh_settle();
    GevrProfileSection profile(GEVR_TIME_CAPTURE);
    gfx_flush();

    if (gVrMenuPCaptureDepth <= 0) {
        gVrMenuPCaptureDepth = 0;
        return;
    }

    if (--gVrMenuPCaptureDepth > 0) {
        return;
    }

    gfx_opengl_menu_capture_pop();
    hud_P_was_drawn = true;

    if (gVrMenuPFbPrevious >= 0) {
        gfx_opengl_start_draw_to_framebuffer(gVrMenuPFbPrevious, 0.0f);
    }
    gVrMenuPFbPrevious = -1;

    glViewport(gVrMenuPPrevViewport[0], gVrMenuPPrevViewport[1], gVrMenuPPrevViewport[2], gVrMenuPPrevViewport[3]);
    glScissor(gVrMenuPPrevViewport[0], gVrMenuPPrevViewport[1], gVrMenuPPrevViewport[2], gVrMenuPPrevViewport[3]);
    gevr_eye_capture_restored(gVrMenuPPrevViewport, s_captureStates[3].scissor);   // issue #53
    gevr_capture_state_restore(3);
}

bool gfx_vr_menu_P_dirty_and_clear(void) {
    gevr_mesh_settle();
    return hud_P_was_drawn;   /* dropped by gfx_vr_hud_H_new_frame, as the head-locked HUD */
}

GLuint gfx_opengl_get_vr_menu_texture_P(void) {
    if (gVrMenuPFb <= 0) return 0;
    return framebuffers[gVrMenuPFb].clrbuf;
}
//---






void gfx_opengl_clear_framebuffer(bool clear_color, bool clear_depth) {
    gevr_mesh_settle();
    if (clear_depth && !clear_color && s_eyeRec && !gForceFlatShaderForMenu &&
        (!gVrFlatPass || s_flatRec) && (!s_flatRec || current_framebuffer == 0)) {
        s_eyeClearDepth = true;
    }
    if (gevr_eye_draw_deferred()) {
        return;   // the eye image is not this pass's yet; the replay runs kept depth clears
    }
    /* The scissor test goes back as it was found: a depth clear in mid-list
     * (G_CLEAR_DEPTH_EXT, a viewmodel on its own depth) that left it on
     * scissored the flat game's later frames to the viewport, and the sky
     * fill showed in a strip down each side of the screen (issue #238). */
    const GLboolean scissorWasOn = glIsEnabled(GL_SCISSOR_TEST);
    glDisable(GL_SCISSOR_TEST);

    GLbitfield mask = 0;
    if (clear_color) {
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        mask |= GL_COLOR_BUFFER_BIT;
    }
    if (clear_depth) {
        glDepthMask(GL_TRUE);
        glStencilMask(0xff);
        mask |= GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT;   // stencil: the decal test
    }
    glClear(mask);
    if (clear_depth) {
        glDepthMask(current_depth_mask ? GL_TRUE : GL_FALSE);
    }

    if (scissorWasOn) glEnable(GL_SCISSOR_TEST);
}

void gfx_opengl_resolve_msaa_color_buffer(int fb_id_target, int fb_id_source) {
    gevr_mesh_settle();
    if (!gfx_framebuffers_enabled) {
        return;
    }

    Framebuffer& fb_dst = framebuffers[fb_id_target];
    Framebuffer& fb_src = framebuffers[fb_id_source];
    glDisable(GL_SCISSOR_TEST);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fb_dst.fbo);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, fb_src.fbo);
    glBlitFramebuffer(0, 0, fb_src.width, fb_src.height, 0, 0, fb_dst.width, fb_dst.height, GL_COLOR_BUFFER_BIT,
                      GL_NEAREST);
    glBindFramebuffer(GL_FRAMEBUFFER, current_framebuffer);
    glEnable(GL_SCISSOR_TEST);
}


void* gfx_opengl_get_framebuffer_texture_id(int fbid) {
    const Framebuffer& fb = framebuffers[fbid];

    void* tex = nullptr;
    if (fb.is_multiview) {
        tex = (void*)(uintptr_t)vr_get_current_multiview_swapchain_tex();
    }
    else {
        tex = (void*)(uintptr_t)fb.clrbuf;
    }

    return tex;
}



void gfx_opengl_select_texture_fb(int fb_id) {
    gevr_mesh_settle();
    //    LOGI( "GL select_texture_fb: fbid=%d clrbuf=%u is_mv=%d",
    //                 fb_id, framebuffers[fb_id].clrbuf, framebuffers[fb_id].is_multiview);
    // glDisable(GL_DEPTH_TEST);
    glActiveTexture(GL_TEXTURE0 + 0);
    glBindTexture(GL_TEXTURE_2D, framebuffers[fb_id].clrbuf);
    s_boundTex[0] = framebuffers[fb_id].clrbuf;
    s_activeTexUnit = 0;

    current_textures_linear_filter[0] = true;
}



void gfx_opengl_copy_framebuffer(int fb_dst, int fb_src, int left, int top, bool flip_y, bool use_back) {
    gevr_mesh_settle();
    if (!gfx_framebuffers_enabled || fb_dst >= (int)framebuffers.size() || fb_src >= (int)framebuffers.size()) {
        return;
    }

    Framebuffer& src = framebuffers[fb_src];
    Framebuffer& dst = framebuffers[fb_dst];

//    LOGI("Framebuffer src %d", fb_src);
//    LOGI("Framebuffer dst %d", fb_dst);

    int srcX0, srcY0, srcX1, srcY1;
    int dstX0, dstY0, dstX1, dstY1;

    dstX0 = dstY0 = 0;
    dstX1 = dst.width;
    dstY1 = dst.height;

    if (left >= 0 && top >= 0) {
        // unscaled rectangle copy
        srcX0 = left;
        srcY0 = top;
        srcX1 = left + dst.width;
        srcY1 = top + dst.height;
    }
    else {
        // scaled full copy
        srcX0 = 0;
        srcY0 = 0;
        srcX1 = src.width;
        srcY1 = src.height;
    }



    // For PC Oculus Meta runtime
    // Special menu case (fb_dst == 25): direct blit from layer 0 of the swapchain
    if ( is_meta_runtime && fb_dst == 25) {
        copy_fbo_menu = true;
        GLuint texArray = vr_get_current_multiview_swapchain_tex();

        // Temporary FBO pointing to layer 0 of the swapchain
        GLuint tmpFbo = 0;
        glGenFramebuffers(1, &tmpFbo);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, tmpFbo);
        glFramebufferTextureLayer(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, texArray, 0, 0);

        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, dst.fbo);
        glDisable(GL_SCISSOR_TEST);

        // Blit with scaling (swapchain 1832x1920 → FBO 25 698x524)
        glBlitFramebuffer(
                0, framebuffers[0].height, framebuffers[0].width, 0,  // inverted src Y
                0, 0, dst.width, dst.height,
                GL_COLOR_BUFFER_BIT, GL_LINEAR
        );

        glEnable(GL_SCISSOR_TEST);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glDeleteFramebuffers(1, &tmpFbo);
        return;
    }


    // Fix for background menu, camspy, cloaking effect on enemies or bots (G5 building / challenges)
    if (fb_dst != 4 && framebuffers[0].is_multiview) { // fb_dst 4 = cutescene

        mv_blit_init();

        // Minimal GL state backup
        GLint prevFbo = 0, prevProg = 0;
        GLint viewport[4];
        GLboolean prevDepthTest = GL_FALSE;
        GLboolean prevDepthMask = GL_FALSE;
        GLboolean prevBlend = GL_FALSE;

        glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo);
        glGetIntegerv(GL_CURRENT_PROGRAM, &prevProg);
        glGetIntegerv(GL_VIEWPORT, viewport);
        glGetBooleanv(GL_DEPTH_TEST, &prevDepthTest);
        glGetBooleanv(GL_DEPTH_WRITEMASK, &prevDepthMask);
        glGetBooleanv(GL_BLEND, &prevBlend);


        // Calculation of normalized UVs corresponding to the source rectangle
        float u0, v0, u1, v1;

        if (left >= 0 && top >= 0) {
            // Sub-rectangle (invisible cloak, FB 5-19 effects)
            u0 = (float)srcX0 / (float)src.width;
            v0 = (float)srcY0 / (float)src.height;
            u1 = (float)srcX1 / (float)src.width;
            v1 = (float)srcY1 / (float)src.height;
        }
        else {
            // Full-screen copy (camera, menus, etc.) → full UV
            u0 = 0.0f;
            v0 = 0.0f;
            u1 = 1.0f;
            v1 = 1.0f;
        }


        // We leave the flip_y handling to the shader (as before), so no swapping of v0/v1 here
        // The shader will use uRect and uFlipY together.

        glBindFramebuffer(GL_FRAMEBUFFER, dst.fbo);
        glViewport(0, 0, dst.width, dst.height);

        glDisable(GL_SCISSOR_TEST);

        // IMPORTANT: copy the color without taking the destination FBO depth into account
        glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        glDisable(GL_BLEND);

        glUseProgram(mv_blit_prog);

        GLuint texArray = vr_get_current_multiview_swapchain_tex();
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D_ARRAY, texArray);


#ifndef __ANDROID__ // if PC
        // Fix AMD
        gfx_flush();
        gl_texture_barrier_safe(); // force visibility of the previous write
#endif

        glUniform1i(mv_blit_uTexLoc, 0);
        glUniform1i(mv_blit_uFlipYLoc, flip_y ? 1 : 0);

        // NEW: source rectangle in UV
        glUniform4f(mv_blit_uRectLoc, u0, v0, u1, v1);

        glBindVertexArray(opengl_vao);
        glDrawArrays(GL_TRIANGLES, 0, 3);

        // Restore GL state
        glBindVertexArray(0);
        glUseProgram(prevProg);
        glBindFramebuffer(GL_FRAMEBUFFER, prevFbo);
        glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);

        if (prevDepthTest) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST);
        glDepthMask(prevDepthMask);
        if (prevBlend) glEnable(GL_BLEND); else glDisable(GL_BLEND);
        glEnable(GL_SCISSOR_TEST);


        return;
    }

    // Unchanged non-multiview path (classic glBlitFramebuffer)
    glDisable(GL_SCISSOR_TEST);

    glBindFramebuffer(GL_READ_FRAMEBUFFER, src.fbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, dst.fbo);

    if (flip_y) {
        std::swap(dstY0, dstY1);
    }

    if (fb_src == 0) {
        if (framebuffers[0].is_multiview) {
            glReadBuffer(GL_COLOR_ATTACHMENT0);
        }
        else {
            glReadBuffer(use_back && !gl_es ? GL_BACK : GL_FRONT);
        }
    }
    else {
        glReadBuffer(GL_COLOR_ATTACHMENT0);
    }

    glBlitFramebuffer(
            srcX0, srcY0, srcX1, srcY1,
            dstX0, dstY0, dstX1, dstY1,
            GL_COLOR_BUFFER_BIT, GL_NEAREST
    );

    glBindFramebuffer(GL_FRAMEBUFFER, framebuffers[current_framebuffer].fbo);
    glReadBuffer(GL_BACK);
    glEnable(GL_SCISSOR_TEST);
}




void gfx_opengl_set_texture_filter(FilteringMode mode) {
    gevr_mesh_settle();
    current_filter_mode = mode;
}

FilteringMode gfx_opengl_get_texture_filter(void) {
    return current_filter_mode;
}




static void gfx_opengl_init_mirror_shader() {
#if !defined(ANDROID) && !defined(GEVR_VISIONOS) // if PC (Vision Pro has no mirror window)
    if (s_mirror_prog) return;

    auto compile = [](GLenum type, const char* src) -> GLuint {
        GLuint s = glCreateShader(type);
        glShaderSource(s, 1, &src, nullptr);
        glCompileShader(s);
        return s;
    };

    GLuint vs = compile(GL_VERTEX_SHADER,   mv_blit_vs_src);
    GLuint fs = compile(GL_FRAGMENT_SHADER, mv_blit_fs_src);
    s_mirror_prog = glCreateProgram();
    glAttachShader(s_mirror_prog, vs);
    glAttachShader(s_mirror_prog, fs);
    glLinkProgram(s_mirror_prog);
    glDeleteShader(vs);
    glDeleteShader(fs);

    s_mirror_uloc_tex   = glGetUniformLocation(s_mirror_prog, "uTex");
    s_mirror_uloc_layer = glGetUniformLocation(s_mirror_prog, "uLayer");
    s_mirror_uloc_rect  = glGetUniformLocation(s_mirror_prog, "uRect");
    s_mirror_uloc_sbs = glGetUniformLocation(s_mirror_prog, "uSbs");

    // Empty VAO required for the fullscreen triangle trick
    glGenVertexArrays(1, &s_mirror_vao);
#endif
}


static void gfx_opengl_mirror_to_desktop(
        uint32_t src_w, uint32_t src_h,   // VR resolution
        uint32_t dst_w, uint32_t dst_h)   // real size of mirror_wnd
{
    gevr_mesh_settle();
#if !defined(ANDROID) && !defined(GEVR_VISIONOS) // if PC (Vision Pro has no mirror window)

    if (!gfx_sdl_is_mirror_enabled()) return;

    extern SDL_Window*   mirror_wnd;
    extern SDL_GLContext mirror_ctx;
    extern SDL_Window*   wnd;
    extern SDL_GLContext ctx;
#ifdef GEVR_PCVR
    // The screen up (the launcher, the folders, cutscenes, the pause panel): its
    // picture at its own shape, the eye images behind it being black (user, 2026-11-10)
    {
        int sw = 0, sh = 0;
        const GLuint screen_tex = vr_mirror_screen_tex(&sw, &sh);
        if (screen_tex && mirror_wnd && mirror_ctx && sw > 0 && sh > 0) {
            SDL_GL_MakeCurrent(mirror_wnd, mirror_ctx);
            static GLuint read_fbo = 0;   // the mirror context's own: framebuffers are not shared
            if (!read_fbo) glGenFramebuffers(1, &read_fbo);
            glDisable(GL_FRAMEBUFFER_SRGB);
            glDisable(GL_SCISSOR_TEST);
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glViewport(0, 0, (GLsizei)dst_w, (GLsizei)dst_h);
            glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT);
            // letterboxed
            int x0 = 0, y0 = 0, x1 = (int)dst_w, y1 = (int)dst_h;
            if ((float)sw / (float)sh > (float)dst_w / (float)dst_h) {
                const int h = (int)((float)dst_w * (float)sh / (float)sw + 0.5f);
                y0 = ((int)dst_h - h) / 2;
                y1 = y0 + h;
            } else {
                const int w = (int)((float)dst_h * (float)sw / (float)sh + 0.5f);
                x0 = ((int)dst_w - w) / 2;
                x1 = x0 + w;
            }
            glBindFramebuffer(GL_READ_FRAMEBUFFER, read_fbo);
            glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, screen_tex, 0);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
            glBlitFramebuffer(0, 0, sw, sh, x0, y0, x1, y1, GL_COLOR_BUFFER_BIT, GL_LINEAR);
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glFlush();
            SDL_GL_MakeCurrent(wnd, ctx);
            return;
        }
    }
#endif

    GLuint eye_array_tex = vr_get_current_multiview_swapchain_tex();
    if (!eye_array_tex) return;
    if (!mirror_wnd || !mirror_ctx) return;

    gfx_opengl_init_mirror_shader();

    // Letterbox calculation: rendering area in UV coordinates [0..1]
    float src_ratio = (float)src_w / (float)src_h;
    float dst_ratio = (float)dst_w / (float)dst_h;
    float rect_x = 0.0f, rect_y = 0.0f, rect_w = 1.0f, rect_h = 1.0f;


    // ── Switch to mirror_wnd ──
    SDL_GL_MakeCurrent(mirror_wnd, mirror_ctx);

    // Disable auto sRGB conversion on the desktop backbuffer
    glDisable(GL_FRAMEBUFFER_SRGB);

    glViewport(0, 0, (GLsizei)dst_w, (GLsizei)dst_h);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    glUseProgram(s_mirror_prog);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, eye_array_tex);
    glUniform1i(s_mirror_uloc_tex,   0);

    bool sbs = gfx_sdl_is_mirror_sbs();
    glUniform1i(s_mirror_uloc_sbs, gfx_sdl_is_mirror_sbs() ? 1 : 0);

    if (sbs) {
        glUniform4f(s_mirror_uloc_rect, 0.0f, 0.0f, 1.0f, 1.0f);
    } else {
        glUniform4f(s_mirror_uloc_rect, rect_x, rect_y, rect_x + rect_w, rect_y + rect_h);
    }
    glUniform1i(s_mirror_uloc_layer, gfx_sdl_get_mirror_eye());

    glBindVertexArray(s_mirror_vao);
    glDrawArrays(GL_TRIANGLES, 0, 3);  // fullscreen triangle

    // --- NEW BLOCK 2: HUD DISPLAY ---
    // ── Switch to mirror_wnd ──
    SDL_GL_MakeCurrent(mirror_wnd, mirror_ctx);

    glDisable(GL_FRAMEBUFFER_SRGB);
    glViewport(0, 0, (GLsizei)dst_w, (GLsizei)dst_h);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    glUseProgram(s_mirror_prog);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, eye_array_tex);
    glUniform1i(s_mirror_uloc_tex, 0);
    // ... (uniforms sbs/layer/rect unchanged) ...

    glBindVertexArray(s_mirror_vao);
    glDrawArrays(GL_TRIANGLES, 0, 3); // fullscreen triangle

// --- XR Layers: quad menu panel, same as in the headset ---
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);

    if (sbs) {
        // Left half = left eye, right half = right eye
        int halfW = dst_w / 2;

        VrMirrorMenuEntry entriesL[3];
        int nL = vrGetMenuMirrorMVPList(0, entriesL);
        for (int i = 0; i < nL; i++) {
            GLuint tex = 0;
            switch (entriesL[i].source) {
                case VR_MIRROR_MENU_L: tex = gfx_opengl_get_vr_menu_texture();   break;
                case VR_MIRROR_MENU_R: tex = gfx_opengl_get_vr_menu_texture_R(); break;
                case VR_MIRROR_MENU_H: tex = gfx_opengl_get_vr_menu_texture_H(); break;
            }
            gfx_opengl_draw_mirror_menu_overlay(tex, entriesL[i].mvp, 0, 0, halfW, dst_h);
        }

        VrMirrorMenuEntry entriesR[3];
        int nR = vrGetMenuMirrorMVPList(1, entriesR);
        for (int i = 0; i < nR; i++) {
            GLuint tex = 0;
            switch (entriesR[i].source) {
                case VR_MIRROR_MENU_L: tex = gfx_opengl_get_vr_menu_texture();   break;
                case VR_MIRROR_MENU_R: tex = gfx_opengl_get_vr_menu_texture_R(); break;
                case VR_MIRROR_MENU_H: tex = gfx_opengl_get_vr_menu_texture_H(); break;
            }
            gfx_opengl_draw_mirror_menu_overlay(tex, entriesR[i].mvp, halfW, 0, dst_w - halfW, dst_h);
        }

        // Restore the full-screen viewport for the rest
        glViewport(0, 0, dst_w, dst_h);
    } else {
        int mirrorEye = gfx_sdl_get_mirror_eye();
        VrMirrorMenuEntry entries[3];
        int n = vrGetMenuMirrorMVPList(mirrorEye, entries);
        for (int i = 0; i < n; i++) {
            GLuint tex = 0;
            switch (entries[i].source) {
                case VR_MIRROR_MENU_L: tex = gfx_opengl_get_vr_menu_texture();   break;
                case VR_MIRROR_MENU_R: tex = gfx_opengl_get_vr_menu_texture_R(); break;
                case VR_MIRROR_MENU_H: tex = gfx_opengl_get_vr_menu_texture_H(); break;
            }
            gfx_opengl_draw_mirror_menu_overlay(tex, entries[i].mvp, 0, 0, dst_w, dst_h);
        }
    }

// Cleanup
glBindVertexArray(0);
glBindTexture(GL_TEXTURE_2D, 0);
glUseProgram(0);
glDisable(GL_BLEND);
glFlush();

SDL_GL_MakeCurrent(wnd, ctx);
#endif
}


struct GfxRenderingAPI gfx_opengl_api = {
        gfx_opengl_get_name,
        gfx_opengl_get_max_texture_size,
        gfx_opengl_get_clip_parameters,
        gfx_opengl_unload_shader,
        gfx_opengl_load_shader,
        gfx_opengl_create_and_load_new_shader,
        gfx_opengl_lookup_shader,
        gfx_opengl_shader_get_info,
        gfx_opengl_clear_shaders,
        gfx_opengl_new_texture,
        gfx_opengl_select_texture,
        gfx_opengl_upload_texture,
        gfx_opengl_set_sampler_parameters,
        gfx_opengl_set_depth_mode,
        gfx_opengl_set_depth_range,
        gfx_opengl_set_viewport,
        gfx_opengl_set_scissor,
        gfx_opengl_set_use_alpha,
        gfx_opengl_draw_triangles,
        gfx_opengl_init,
        gfx_opengl_on_resize,
        gfx_opengl_start_frame,
        gfx_opengl_end_frame,
        gfx_opengl_finish_render,
        gfx_opengl_create_framebuffer,
        gfx_opengl_update_framebuffer_parameters,
        gfx_opengl_start_draw_to_framebuffer,
        gfx_opengl_copy_framebuffer,
        gfx_opengl_clear_framebuffer,
        gfx_opengl_resolve_msaa_color_buffer,
        gfx_opengl_get_framebuffer_texture_id,
        gfx_opengl_select_texture_fb,
        gfx_opengl_delete_texture,
        gfx_opengl_set_texture_filter,
        gfx_opengl_get_texture_filter,
        gfx_opengl_set_eye_offsets,
        gfx_opengl_is_multiview,
        gfx_opengl_mirror_to_desktop,
        gfx_opengl_upload_texture_hd,
        gfx_opengl_draw_mesh,
        gfx_opengl_delete_mesh,
        gfx_opengl_scope_sees_mesh
};

// ============================================================================
// GoldenEye comfort vignette: a dark ring over both eyes while moving in stereo,
// the common VR remedy for vection sickness. Drawn last into the bound
// multiview eye FBO with its own tiny program; strength 0..1.
//
// The ring is laid out by viewing angle, not by screen position: Quest's eye
// images are off-centre (asymmetric FOV), so a ring around each image's centre
// sits in a different direction for each eye and the two never fuse (seen as a
// doubled ring). Each eye gets where "straight ahead" lands in its image - the
// same shift the game shader applies (s_eye_offsets asym_x/asym_y, from the
// eye projection's [8]/[9]) - and its NDC-per-tangent scale ([0]/[5]), so the
// fragment works in tangent space and both eyes draw one ring at infinity.
// ============================================================================
static GLuint s_vignetteProg = 0, s_vignetteVao = 0;
static GLint s_vignetteStrengthLoc = -1, s_vignetteEyeLoc = -1, s_vignetteBlinkLoc = -1;
float* vr_get_eye_proj_mtx(int eye);   // vr_openxr.cpp

// blink 0..1 darkens the whole view: the teleport's blink (src/game/gevr_teleport.c),
// black for the frame the body moves. It needs no vignette setting.
void gfx_opengl_draw_vignette(float strength, float blink)
{
    gevr_mesh_settle();
    if ((strength <= 0.001f && blink <= 0.001f) || !use_multiview) {
        return;
    }

    if (s_vignetteProg == 0) {
        const char* vs =
            "#version 300 es\n"
            "#extension GL_OVR_multiview2 : require\n"
            "layout(num_views = 2) in;\n"
            "uniform vec4 uEye[2];\n"   // xy: NDC of straight ahead, zw: NDC per unit tangent
            "out vec2 vTan;\n"
            "void main() {\n"
            "    vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));\n"
            "    vec2 ndc = p * 2.0 - 1.0;\n"
            "    vec4 e = uEye[gl_ViewID_OVR];\n"
            "    vTan = (ndc - e.xy) / e.zw;\n"
            "    gl_Position = vec4(ndc, 0.0, 1.0);\n"
            "}\n";
        const char* fs =
            "#version 300 es\n"
            "precision mediump float;\n"
            "in vec2 vTan;\n"
            "uniform float uStrength;\n"
            "uniform float uBlink;\n"
            "out vec4 outColor;\n"
            "void main() {\n"
            // radius as an angle from straight ahead: 48 deg clear at the
            // lowest strength down to 18 deg at full, fading over 22 deg
            "    float ang = atan(length(vTan));\n"
            "    float inner = mix(0.84, 0.31, uStrength);\n"
            "    float a = smoothstep(inner, inner + 0.38, ang);\n"
            "    outColor = vec4(0.0, 0.0, 0.0, max(a * min(1.0, uStrength * 1.5), uBlink));\n"
            "}\n";
        GLuint v = glCreateShader(GL_VERTEX_SHADER);
        glShaderSource(v, 1, &vs, nullptr);
        glCompileShader(v);
        GLuint f = glCreateShader(GL_FRAGMENT_SHADER);
        glShaderSource(f, 1, &fs, nullptr);
        glCompileShader(f);
        s_vignetteProg = glCreateProgram();
        glAttachShader(s_vignetteProg, v);
        glAttachShader(s_vignetteProg, f);
        glLinkProgram(s_vignetteProg);
        glDeleteShader(v);
        glDeleteShader(f);
        GLint ok = 0;
        glGetProgramiv(s_vignetteProg, GL_LINK_STATUS, &ok);
        if (!ok) {
            char log[512] = {0};
            glGetProgramInfoLog(s_vignetteProg, sizeof(log) - 1, nullptr, log);
            vr_log("vignette: program failed: %s", log);
            glDeleteProgram(s_vignetteProg);
            s_vignetteProg = 0xffffffffu;   // do not retry every frame
            return;
        }
        s_vignetteStrengthLoc = glGetUniformLocation(s_vignetteProg, "uStrength");
        s_vignetteBlinkLoc = glGetUniformLocation(s_vignetteProg, "uBlink");
        s_vignetteEyeLoc = glGetUniformLocation(s_vignetteProg, "uEye");
        glGenVertexArrays(1, &s_vignetteVao);
    }
    if (s_vignetteProg == 0xffffffffu) {
        return;
    }

    GLint prevProg = 0, prevVao = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &prevProg);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &prevVao);
    GLboolean blend = glIsEnabled(GL_BLEND), depth = glIsEnabled(GL_DEPTH_TEST), scissor = glIsEnabled(GL_SCISSOR_TEST);
    GLboolean depthMask = GL_TRUE;
    glGetBooleanv(GL_DEPTH_WRITEMASK, &depthMask);
    GLint vp[4];
    glGetIntegerv(GL_VIEWPORT, vp);

    glViewport(0, 0, vr_get_internal_render_width(), vr_get_internal_render_height());
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_SCISSOR_TEST);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    glUseProgram(s_vignetteProg);
    glUniform1f(s_vignetteStrengthLoc, strength);
    glUniform1f(s_vignetteBlinkLoc, blink < 0.0f ? 0.0f : blink > 1.0f ? 1.0f : blink);
    float eyes[8];
    for (int i = 0; i < 2; i++) {
        const float *p = vr_get_eye_proj_mtx(i);
        eyes[i * 4 + 0] = -s_eye_offsets[i * 4 + 1];
        eyes[i * 4 + 1] = -s_eye_offsets[i * 4 + 3];
        eyes[i * 4 + 2] = (p[0] > 0.01f) ? p[0] : 1.0f;
        eyes[i * 4 + 3] = (p[5] > 0.01f) ? p[5] : 1.0f;
    }
    glUniform4fv(s_vignetteEyeLoc, 2, eyes);
    glBindVertexArray(s_vignetteVao);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    glBindVertexArray((GLuint)prevVao);
    glUseProgram((GLuint)prevProg);
    glViewport(vp[0], vp[1], vp[2], vp[3]);
    glDepthMask(depthMask);
    if (depth) glEnable(GL_DEPTH_TEST);
    if (scissor) glEnable(GL_SCISSOR_TEST);
    if (!blend) glDisable(GL_BLEND);
}

// ============================================================================
// Analytical 3D Volumetric Smoke & Explosions (issue #249)
// ============================================================================
// One instanced pass per explosion or smoke prop, drawn in exact transparency
// order (0x5664xxxx tag from explosion.c) and replayed seamlessly by both
// gfx_vr_eye_replay (72-120 Hz VR / 144-180 Hz flat) and gfx_vr_scope_render.
//
// Each puff renders a unit subdivision-1 icosphere bounding shell; the fragment
// shader intersects the per-eye view ray analytically with the exact world-
// anchored sphere and samples a tiny precomputed 32^3 RGBA8 3D noise volume
// (1-3 taps depending on platform & projected size). Zero MSAA depth resolves
// (stays tile-local on Quest Adreno).
// ============================================================================
struct GevrVolGpuInstance {
    float posRad[4];   // xyz = center in game-camera view space, w = radius
    float color[4];    // rgb = tint, a = opacity/intensity
    float params[4];   // life, swirl, seed, worldY
    float flags[4];    // isFire, isSmallFx, isInside, detailTier
};

static uint32_t s_volGeneration = 0;
static bool s_volBuilt = false;
static bool s_volFailed = false;
static bool s_volMultiview = false;
static GLuint s_volProg = 0;
static GLuint s_volVao = 0;
static GLuint s_volSphereVbo = 0;
static GLuint s_volSphereIbo = 0;
static GLuint s_volInstVbo = 0;
static GLuint s_volNoiseTex = 0;
static GLint s_volDeltaLoc = -1;
static GLint s_volProjLoc = -1;
static GLint s_volEyeBaseLoc = -1;
static GLint s_volApplyStereoLoc = -1;
static GLint s_volDepthSquashLoc = -1;
static GLint s_volEyeOffLLoc = -1;
static GLint s_volEyeOffRLoc = -1;
static GLint s_volNoiseLoc = -1;
static GLint s_volViewToWorldLoc = -1;
static GLint s_volTimeLoc = -1;

static GLuint gevr_vol_compile_shader(GLenum type, const char* src, const char* label)
{
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024] = {0};
        glGetShaderInfoLog(s, sizeof(log) - 1, nullptr, log);
        vr_log("volumetric: %s shader failed: %s", label, log);
        glDeleteShader(s);
        return 0;
    }
    return s;
}

static bool gevr_vol_ensure_resources(void)
{
    if (s_volBuilt && s_volGeneration == s_glGeneration && s_volMultiview == use_multiview) {
        return !s_volFailed;
    }
    s_volBuilt = true;
    s_volFailed = true;
    s_volGeneration = s_glGeneration;
    s_volMultiview = use_multiview;
    s_volProg = s_volVao = s_volSphereVbo = s_volSphereIbo = s_volInstVbo = s_volNoiseTex = 0;

    if (!glTexImage3D || !glDrawElementsInstanced || !glVertexAttribDivisor) {
        vr_log("volumetric: missing GLES3/GL3.3 instancing or 3D texture entry points");
        return false;
    }

    std::string vs = std::string("#version ") + gl_glsl_version_str + "\n";
    if (use_multiview) {
        vs += "#extension GL_OVR_multiview2 : require\n"
              "layout(num_views = 2) in;\n";
    }
    vs +=
        "layout(location = 0) in vec3 aUnitPos;\n"
        "layout(location = 1) in vec4 aInstPosRad;\n"
        "layout(location = 2) in vec4 aInstColor;\n"
        "layout(location = 3) in vec4 aInstParams;\n"
        "layout(location = 4) in vec4 aInstFlags;\n"
        "uniform mat4 uDelta;\n"
        "uniform mat4 uProj;\n"
        "uniform vec3 uEyeBase;\n"
        "uniform int uApplyStereo;\n"
        "uniform int uDepthSquash;\n"
        "uniform vec4 uEyeOffsetLeft;\n"
        "uniform vec4 uEyeOffsetRight;\n"
        "out vec3 vRayVec;\n"
        "flat out vec3 vCenterRel;\n"
        "flat out float vRadius;\n"
        "flat out vec4 vColor;\n"
        "flat out vec4 vParams;\n"
        "flat out vec4 vFlags;\n"
        "flat out vec3 vSwirlInvR;\n"
        "void main() {\n"
        "    float r = aInstPosRad.w;\n"
        "    vec3 cView = (uDelta * vec4(aInstPosRad.xyz, 1.0)).xyz;\n"
        "    vec3 pView = (uDelta * vec4(aInstPosRad.xyz + aUnitPos * (r * 1.08), 1.0)).xyz;\n"
        "    vec4 clip = uProj * vec4(pView, 1.0);\n"
        "    vec3 eyePos = uEyeBase;\n";
    if (use_multiview) {
        vs +=
            "    if (uApplyStereo != 0) {\n"
            "        vec4 off = (gl_ViewID_OVR == 0u) ? uEyeOffsetLeft : uEyeOffsetRight;\n"
            "        clip.x -= off.x + off.y * clip.w;\n"
            "        clip.y -= off.w * clip.w;\n"
            "        float p00 = uProj[0][0];\n"
            "        if (abs(p00) > 0.0001) {\n"
            "            eyePos.x += off.x / p00;\n"
            "        }\n"
            "    }\n";
    }
    vs +=
        "    if (uDepthSquash != 0) {\n"
        "        clip.z *= 0.3;\n"
        "    }\n"
        "    gl_Position = clip;\n"
        "    vRayVec = pView - eyePos;\n"
        "    vCenterRel = cView - eyePos;\n"
        "    vRadius = r;\n"
        "    vColor = aInstColor;\n"
        "    vParams = aInstParams;\n"
        "    vFlags = aInstFlags;\n"
        "    vSwirlInvR = vec3(cos(aInstParams.y), sin(aInstParams.y), 1.0 / max(r, 0.0001));\n"
        "}\n";

    std::string fs = std::string("#version ") + gl_glsl_version_str + "\n";
    if (gl_es) {
        /* FP16 (mediump) doubles ALU throughput & cuts register pressure in half on
         * Adreno 740 (Quest 3); only ray-sphere intersection stays highp. Keep
         * sampler3D at mediump (lowp quantizes 3D UVs into horizontal bands on Adreno). */
        fs += "precision mediump float;\n"
              "precision mediump sampler3D;\n";
    }
    const char* hp = gl_es ? "highp " : "";
    fs +=
        "uniform sampler3D uNoiseTex;\n"
        "uniform mat3 uViewToWorld;\n";
    fs += std::string("uniform ") + hp + "float uTime;\n";
    fs += std::string("in ") + hp + "vec3 vRayVec;\n";
    fs += std::string("flat in ") + hp + "vec3 vCenterRel;\n";
    fs += std::string("flat in ") + hp + "float vRadius;\n";
    fs +=
        "flat in vec4 vColor;\n"
        "flat in vec4 vParams;\n"
        "flat in vec4 vFlags;\n"
        "flat in vec3 vSwirlInvR;\n"
        "out vec4 outColor;\n"
        "vec4 samplePuffNoise(vec3 uvw, float cs, float sn, float seed, float riseFrac, float isFire) {\n"
        "    vec3 rp = vec3(uvw.x * cs - uvw.z * sn, uvw.y, uvw.x * sn + uvw.z * cs);\n"
        "    float freq = (isFire > 0.5) ? 0.58 : 0.52;\n"
        "    vec3 off = fract(vec3(seed * 3.71, seed * 1.93 - riseFrac, seed * 2.57));\n"
        "    vec3 tc = rp * freq + off;\n"
        "    return texture(uNoiseTex, tc);\n"
        "}\n"
        "void main() {\n";
    fs += std::string("    ") + hp + "vec3 rd = normalize(vRayVec);\n";
    fs += std::string("    ") + hp + "float b = dot(vCenterRel, rd);\n";
    fs += std::string("    ") + hp + "vec3 perp = vCenterRel - rd * b;\n";
    fs += std::string("    ") + hp + "float r2 = vRadius * vRadius;\n";
    fs += std::string("    ") + hp + "float d2 = dot(perp, perp);\n";
    fs +=
        "    if (d2 >= r2) discard;\n";
    fs += std::string("    ") + hp + "float h = sqrt(max(r2 - d2, 0.0));\n";
    fs += std::string("    ") + hp + "float tEnter = max(b - h, 0.15);\n";
    fs += std::string("    ") + hp + "float tExit = b + h;\n";
    fs +=
        "    if (tExit <= tEnter) discard;\n"
        "    float invR = vSwirlInvR.z;\n"
        "    float chord = clamp(float(tExit - tEnter) * (0.5 * invR), 0.0, 1.0);\n"
        "    float life = vParams.x;\n"
        "    float seed = vParams.z;\n"
        "    float isFire = vFlags.x;\n"
        "    float isSmall = vFlags.y;\n"
        "    float isInside = vFlags.z;\n"
        "    float tier = vFlags.w;\n"
        "    float cs = vSwirlInvR.x;\n"
        "    float sn = vSwirlInvR.y;\n";
    fs += std::string("    ") + hp + "float riseRate = (isFire > 0.5) ? 0.42 : 0.15;\n";
    fs += std::string("    float riseFrac = float(fract(uTime * riseRate));\n");
    fs +=
        "    float avgDens = 0.0;\n"
        "    float coreFactor = 0.5;\n"
        "    float litY = 0.5;\n"
        "    if (tier < 0.5) {\n"
        "        /* Fast single-tap analytical chord-midpoint evaluation (Quest/Mobile default). */\n";
    fs += std::string("        ") + hp + "float tMid = 0.5 * (tEnter + tExit);\n";
    fs += std::string("        vec3 localView = vec3(rd * tMid - vCenterRel);\n");
    fs +=
        "        vec3 uvw = (uViewToWorld * localView) * invR;\n"
        "        float radial = max(0.0, 1.0 - dot(uvw, uvw));\n"
        "        if (radial <= 0.002) discard;\n"
        "        vec4 n = samplePuffNoise(uvw, cs, sn, seed, riseFrac, isFire);\n"
        "        if (isFire > 0.5) {\n"
        "            float billow = mix(n.r, n.g, 0.55);\n"
        "            float turb = mix(billow, n.b, 0.42);\n"
        "            avgDens = smoothstep(0.18, 0.84, turb * (0.36 + 0.96 * radial)) * (0.22 + 0.78 * radial * radial);\n"
        "            coreFactor = clamp(0.28 + 0.78 * radial + (n.b - 0.48) * 0.65 + (n.g - 0.5) * 0.35, 0.0, 1.2);\n"
        "        } else {\n"
        "            float billow = mix(n.r, n.g, 0.66);\n"
        "            float detail = mix(billow, n.b, 0.26);\n"
        "            avgDens = smoothstep(0.20, 0.80, detail * (0.40 + 1.00 * radial)) * (0.22 + 0.78 * radial);\n"
        "            litY = clamp(uvw.y * 0.5 + 0.5 + (n.g - 0.5) * 0.36, 0.0, 1.0);\n"
        "        }\n"
        "    } else {\n"
        "        /* Multi-tap ray integration (PC / high tier). */\n"
        "        float densSum = 0.0;\n"
        "        float heatSum = 0.0;\n"
        "        float litYSum = 0.0;\n"
        "        float wSum = 0.0001;\n"
        "        int taps = (tier < 1.5) ? 2 : 3;\n"
        "        for (int i = 0; i < 3; i++) {\n"
        "            if (i >= taps) break;\n"
        "            float frac = (taps == 2) ? (i == 0 ? 0.30 : 0.72) : (0.20 + 0.30 * float(i));\n";
    fs += std::string("            ") + hp + "float t = mix(tEnter, tExit, frac);\n";
    fs += std::string("            vec3 localView = vec3(rd * t - vCenterRel);\n");
    fs +=
        "            vec3 uvw = (uViewToWorld * localView) * invR;\n"
        "            float radial = max(0.0, 1.0 - dot(uvw, uvw));\n"
        "            if (radial <= 0.001) continue;\n"
        "            vec4 n = samplePuffNoise(uvw, cs, sn, seed, riseFrac, isFire);\n"
        "            float d;\n"
        "            if (isFire > 0.5) {\n"
        "                float billow = mix(n.r, n.g, 0.55);\n"
        "                float turb = mix(billow, n.b, 0.42);\n"
        "                d = smoothstep(0.18, 0.84, turb * (0.36 + 0.96 * radial)) * (0.22 + 0.78 * radial * radial);\n"
        "                heatSum += d * clamp(0.28 + 0.78 * radial + (n.b - 0.48) * 0.65 + (n.g - 0.5) * 0.35, 0.0, 1.2);\n"
        "            } else {\n"
        "                float billow = mix(n.r, n.g, 0.66);\n"
        "                float detail = mix(billow, n.b, 0.26);\n"
        "                d = smoothstep(0.20, 0.80, detail * (0.40 + 1.00 * radial)) * (0.22 + 0.78 * radial);\n"
        "                litYSum += d * clamp(uvw.y * 0.5 + 0.5 + (n.g - 0.5) * 0.36, 0.0, 1.0);\n"
        "            }\n"
        "            densSum += d;\n"
        "            wSum += d;\n"
        "        }\n"
        "        avgDens = densSum / float(taps);\n"
        "        coreFactor = heatSum / wSum;\n"
        "        litY = clamp(litYSum / wSum, 0.0, 1.0);\n"
        "    }\n"
        "    if (avgDens <= 0.002) discard;\n"
        "    float insideScale = (isInside > 0.5) ? (0.62 * smoothstep(0.04, 0.35, chord)) : 1.0;\n"
        "    if (isFire > 0.5) {\n"
        "        float cool = life * 0.94;\n"
        "        float temp = clamp((1.0 - cool) * (0.36 + 0.68 * coreFactor) + (avgDens - 0.42) * 0.34, 0.0, 1.0);\n"
        "        vec3 colSoot   = vec3(0.10, 0.08, 0.07);\n"
        "        vec3 colRed    = vec3(0.72, 0.14, 0.02);\n"
        "        vec3 colOrange = vec3(1.00, 0.46, 0.05);\n"
        "        vec3 colYellow = vec3(1.00, 0.84, 0.22);\n"
        "        vec3 colWhite  = vec3(1.00, 0.98, 0.82);\n"
        "        vec3 col = mix(colSoot, colRed, smoothstep(0.14, 0.34, temp));\n"
        "        col = mix(col, colOrange, smoothstep(0.32, 0.56, temp));\n"
        "        col = mix(col, colYellow, smoothstep(0.54, 0.78, temp));\n"
        "        col = mix(col, colWhite, smoothstep(0.80, 0.98, temp));\n"
        "        float boost = 1.0 + 0.22 * smoothstep(0.74, 0.98, temp);\n"
        "        float optical = avgDens * chord * ((isSmall > 0.5) ? 4.2 : 3.2);\n"
        "        float alpha = clamp((1.0 - exp2(-optical * 1.4427)) * vColor.a * insideScale, 0.0, 1.0);\n"
        "        if (alpha <= 0.004) discard;\n"
        "        float absorb = mix(0.72, 0.96, smoothstep(0.08, 0.72, life));\n"
        "        outColor = vec4(col * boost * alpha, alpha * absorb);\n"
        "    } else {\n"
        "        float shade = mix(0.32, 1.08, smoothstep(0.06, 0.94, litY));\n"
        "        shade *= mix(0.68, 1.08, 1.0 - clamp(avgDens * 0.85, 0.0, 1.0));\n"
        "        vec3 col = vColor.rgb * shade;\n"
        "        float optical = avgDens * chord * ((isSmall > 0.5) ? 3.8 : 4.2);\n"
        "        float alpha = clamp((1.0 - exp2(-optical * 1.4427)) * vColor.a * insideScale, 0.0, 0.96);\n"
        "        if (alpha <= 0.004) discard;\n"
        "        outColor = vec4(col * alpha, alpha);\n"
        "    }\n"
        "}\n";

    GLuint v = gevr_vol_compile_shader(GL_VERTEX_SHADER, vs.c_str(), "vertex");
    GLuint f = gevr_vol_compile_shader(GL_FRAGMENT_SHADER, fs.c_str(), "fragment");
    if (!v || !f) {
        if (v) glDeleteShader(v);
        if (f) glDeleteShader(f);
        return false;
    }
    GLuint prg = glCreateProgram();
    glAttachShader(prg, v);
    glAttachShader(prg, f);
    glLinkProgram(prg);
    glDeleteShader(v);
    glDeleteShader(f);
    GLint ok = 0;
    glGetProgramiv(prg, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[1024] = {0};
        glGetProgramInfoLog(prg, sizeof(log) - 1, nullptr, log);
        vr_log("volumetric: program link failed: %s", log);
        glDeleteProgram(prg);
        return false;
    }

    s_volProg = prg;
    s_volDeltaLoc       = glGetUniformLocation(prg, "uDelta");
    s_volProjLoc        = glGetUniformLocation(prg, "uProj");
    s_volEyeBaseLoc     = glGetUniformLocation(prg, "uEyeBase");
    s_volApplyStereoLoc = glGetUniformLocation(prg, "uApplyStereo");
    s_volDepthSquashLoc = glGetUniformLocation(prg, "uDepthSquash");
    s_volEyeOffLLoc     = glGetUniformLocation(prg, "uEyeOffsetLeft");
    s_volEyeOffRLoc     = glGetUniformLocation(prg, "uEyeOffsetRight");
    s_volNoiseLoc       = glGetUniformLocation(prg, "uNoiseTex");
    s_volViewToWorldLoc = glGetUniformLocation(prg, "uViewToWorld");
    s_volTimeLoc        = glGetUniformLocation(prg, "uTime");

    GLint prevVao = 0, prevBuf = 0, prevActiveTex = GL_TEXTURE0;
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &prevVao);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &prevBuf);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &prevActiveTex);

    float verts[GEVR_VOL_ICO_VERTS * 3];
    uint16_t indices[GEVR_VOL_ICO_INDICES];
    uint32_t vcount = 0, icount = 0;
    gevrVolumetricBuildIcosphere(verts, &vcount, indices, &icount);

    glGenVertexArrays(1, &s_volVao);
    glGenBuffers(1, &s_volSphereVbo);
    glGenBuffers(1, &s_volSphereIbo);
    glGenBuffers(1, &s_volInstVbo);

    glBindVertexArray(s_volVao);
    glBindBuffer(GL_ARRAY_BUFFER, s_volSphereVbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(vcount * 3 * sizeof(float)), verts, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (const void*)0);
    glVertexAttribDivisor(0, 0);

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, s_volSphereIbo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(icount * sizeof(uint16_t)), indices, GL_STATIC_DRAW);

    glBindBuffer(GL_ARRAY_BUFFER, s_volInstVbo);
    glBufferData(GL_ARRAY_BUFFER, 64 * sizeof(GevrVolGpuInstance), nullptr, GL_STREAM_DRAW);
    for (GLuint loc = 1; loc <= 4; loc++) {
        glEnableVertexAttribArray(loc);
        glVertexAttribDivisor(loc, 1);
    }

    /* Precompute seamless 32^3 RGBA8 3D noise volume once per GL context (~128 KB). */
    const int nsz = GEVR_VOL_NOISE_SIZE;
    std::vector<uint8_t> noise((size_t)nsz * (size_t)nsz * (size_t)nsz * 4u);
    gevrVolumetricBuildNoise3D(noise.data(), nsz);

    glActiveTexture(GL_TEXTURE0 + 2);
    glGenTextures(1, &s_volNoiseTex);
    glBindTexture(GL_TEXTURE_3D, s_volNoiseTex);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_R, GL_REPEAT);
    glTexImage3D(GL_TEXTURE_3D, 0, GL_RGBA8, nsz, nsz, nsz, 0, GL_RGBA, GL_UNSIGNED_BYTE, noise.data());
    glBindTexture(GL_TEXTURE_3D, 0);

    glActiveTexture((GLenum)prevActiveTex);
    glBindVertexArray((GLuint)prevVao);
    glBindBuffer(GL_ARRAY_BUFFER, (GLuint)prevBuf);

    s_volFailed = false;
    return true;
}

static void gevr_vol_prewarm(void)
{
    if (!s_volBuilt || s_volGeneration != s_glGeneration || s_volMultiview != use_multiview) {
        gevr_vol_ensure_resources();
        if (opengl_vao) glBindVertexArray(opengl_vao);
    }
}

static void gevr_vol_bind_instance_offset(size_t firstInstance)
{
    const size_t base = firstInstance * sizeof(GevrVolGpuInstance);
    const GLsizei stride = (GLsizei)sizeof(GevrVolGpuInstance);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, stride, (const void*)(base + offsetof(GevrVolGpuInstance, posRad)));
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, stride, (const void*)(base + offsetof(GevrVolGpuInstance, color)));
    glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, stride, (const void*)(base + offsetof(GevrVolGpuInstance, params)));
    glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, stride, (const void*)(base + offsetof(GevrVolGpuInstance, flags)));
}

static void gevr_vol_draw_recorded(const GevrVolRecordedBatch* batch, const float delta[16],
                                   const float proj[16], bool applyStereo, bool depthSquash,
                                   const float* eyeBase, bool flipProjY, bool flipCullY)
{
    if (!batch || batch->puffs.empty() || !gevr_vol_ensure_resources()) {
        return;
    }

    static std::vector<GevrVolGpuInstance> gpuInst;
    static std::vector<GevrVolGpuInstance> insideInst;
    const size_t n = batch->puffs.size();
    gpuInst.clear();
    insideInst.clear();
    gpuInst.reserve(n);
    const float zNearEst = std::max(0.5f, std::min(20.0f, fabsf(proj[14]) * 0.5f));
    const float insidePad = zNearEst * 1.25f + 1.5f;
    const float ex = eyeBase ? eyeBase[0] : 0.0f;
    const float ey = eyeBase ? eyeBase[1] : 0.0f;
    const float ez = eyeBase ? eyeBase[2] : 0.0f;
    for (size_t i = 0; i < n; i++) {
        const GevrVolumetricPuff& p = batch->puffs[i];
        /* Evaluate inside-camera against the current (possibly reprojected) eye pose
         * so leaning into or out of a smoke cloud at 72-120 Hz never pops or clips. */
        const float cx = delta[0] * p.viewPos[0] + delta[4] * p.viewPos[1] + delta[8]  * p.viewPos[2] + delta[12] - ex;
        const float cy = delta[1] * p.viewPos[0] + delta[5] * p.viewPos[1] + delta[9]  * p.viewPos[2] + delta[13] - ey;
        const float cz = delta[2] * p.viewPos[0] + delta[6] * p.viewPos[1] + delta[10] * p.viewPos[2] + delta[14] - ez;
        const float dist = sqrtf(cx * cx + cy * cy + cz * cz);
        const bool isInside = dist <= p.radius * 1.12f + insidePad;

        GevrVolGpuInstance g;
        g.posRad[0] = p.viewPos[0];
        g.posRad[1] = p.viewPos[1];
        g.posRad[2] = p.viewPos[2];
        g.posRad[3] = p.radius;
        g.color[0] = p.color[0];
        g.color[1] = p.color[1];
        g.color[2] = p.color[2];
        g.color[3] = p.color[3];
        g.params[0] = p.life;
        g.params[1] = p.swirl;
        g.params[2] = p.seed;
        g.params[3] = p.worldY;
        g.flags[0] = (float)p.kind;
        g.flags[1] = (float)p.smallFx;
        g.flags[2] = isInside ? 1.0f : 0.0f;
        g.flags[3] = (float)p.detailTier;
        if (isInside) {
            insideInst.push_back(g);
        } else {
            gpuInst.push_back(g);
        }
    }
    const size_t outsideCount = gpuInst.size();
    const size_t insideCount = insideInst.size();
    if (insideCount > 0) {
        gpuInst.insert(gpuInst.end(), insideInst.begin(), insideInst.end());
    }

    /* Transform game-view->world rotation by transpose(mat3(delta)) so 3D noise
     * stays anchored to world axes across head-pose replay frames as well. */
    float v2w[9];
    const float* A = batch->meta.viewToWorld;
    for (int c = 0; c < 3; c++) {
        for (int r = 0; r < 3; r++) {
            v2w[c * 3 + r] = A[0 * 3 + r] * delta[0 * 4 + c]
                           + A[1 * 3 + r] * delta[1 * 4 + c]
                           + A[2 * 3 + r] * delta[2 * 4 + c];
        }
    }

    float projCopy[16];
    memcpy(projCopy, proj, sizeof(projCopy));
    if (flipProjY) {
        for (int c = 0; c < 4; c++) {
            projCopy[c * 4 + 1] = -projCopy[c * 4 + 1];
        }
    }

    /* Save all GL state we touch so Fast3D and replay passes see zero side effects. */
    GLint prevProg = 0, prevVao = 0, prevBuf = 0, prevActiveTex = GL_TEXTURE0;
    GLint prevDepthFunc = GL_LEQUAL, prevCullMode = GL_BACK;
    GLint prevBlendSrcRgb = GL_ONE, prevBlendDstRgb = GL_ZERO;
    GLint prevBlendSrcA = GL_ONE, prevBlendDstA = GL_ZERO;
    GLboolean prevDepthMask = GL_TRUE;
    glGetIntegerv(GL_CURRENT_PROGRAM, &prevProg);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &prevVao);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &prevBuf);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &prevActiveTex);
    glGetIntegerv(GL_DEPTH_FUNC, &prevDepthFunc);
    glGetIntegerv(GL_CULL_FACE_MODE, &prevCullMode);
    glGetIntegerv(GL_BLEND_SRC_RGB, &prevBlendSrcRgb);
    glGetIntegerv(GL_BLEND_DST_RGB, &prevBlendDstRgb);
    glGetIntegerv(GL_BLEND_SRC_ALPHA, &prevBlendSrcA);
    glGetIntegerv(GL_BLEND_DST_ALPHA, &prevBlendDstA);
    glGetBooleanv(GL_DEPTH_WRITEMASK, &prevDepthMask);
    const GLboolean prevBlend = glIsEnabled(GL_BLEND);
    const GLboolean prevDepth = glIsEnabled(GL_DEPTH_TEST);
    const GLboolean prevCull = glIsEnabled(GL_CULL_FACE);
    const GLboolean prevOffset = glIsEnabled(GL_POLYGON_OFFSET_FILL);

    glUseProgram(s_volProg);
    glUniformMatrix4fv(s_volDeltaLoc, 1, GL_FALSE, delta);
    glUniformMatrix4fv(s_volProjLoc, 1, GL_FALSE, projCopy);
    if (eyeBase) {
        glUniform3f(s_volEyeBaseLoc, eyeBase[0], eyeBase[1], eyeBase[2]);
    } else {
        glUniform3f(s_volEyeBaseLoc, 0.0f, 0.0f, 0.0f);
    }
    glUniform1i(s_volApplyStereoLoc, applyStereo ? 1 : 0);
    glUniform1i(s_volDepthSquashLoc, depthSquash ? 1 : 0);
    if (s_volEyeOffLLoc >= 0) glUniform4fv(s_volEyeOffLLoc, 1, &s_eye_offsets[0]);
    if (s_volEyeOffRLoc >= 0) glUniform4fv(s_volEyeOffRLoc, 1, &s_eye_offsets[4]);
    glUniformMatrix3fv(s_volViewToWorldLoc, 1, GL_FALSE, v2w);
    glUniform1f(s_volTimeLoc, batch->meta.timeSec);
    glUniform1i(s_volNoiseLoc, 2);

    glActiveTexture(GL_TEXTURE0 + 2);
    glBindTexture(GL_TEXTURE_3D, s_volNoiseTex);

    glBindVertexArray(s_volVao);
    glBindBuffer(GL_ARRAY_BUFFER, s_volInstVbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(n * sizeof(GevrVolGpuInstance)), gpuInst.data(), GL_STREAM_DRAW);

    glDisable(GL_POLYGON_OFFSET_FILL);
    glEnable(GL_BLEND);
    /* Premultiplied alpha: unifies glowing fireballs and light-absorbing smoke in one pass. */
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glEnable(GL_CULL_FACE);

    if (outsideCount > 0) {
        gevr_vol_bind_instance_offset(0);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LEQUAL);
        glCullFace(flipCullY ? GL_FRONT : GL_BACK);
        glDrawElementsInstanced(GL_TRIANGLES, (GLsizei)GEVR_VOL_ICO_INDICES, GL_UNSIGNED_SHORT,
                                (const void*)0, (GLsizei)outsideCount);
    }

    if (insideCount > 0) {
        gevr_vol_bind_instance_offset(outsideCount);
        glDisable(GL_DEPTH_TEST);
        glCullFace(flipCullY ? GL_BACK : GL_FRONT);
        glDrawElementsInstanced(GL_TRIANGLES, (GLsizei)GEVR_VOL_ICO_INDICES, GL_UNSIGNED_SHORT,
                                (const void*)0, (GLsizei)insideCount);
    }

    glBindTexture(GL_TEXTURE_3D, 0);
    glActiveTexture((GLenum)prevActiveTex);
    glBindVertexArray((GLuint)prevVao);
    glBindBuffer(GL_ARRAY_BUFFER, (GLuint)prevBuf);
    glUseProgram((GLuint)prevProg);
    glDepthMask(prevDepthMask);
    glDepthFunc((GLenum)prevDepthFunc);
    glCullFace((GLenum)prevCullMode);
    if (prevDepth) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST);
    if (prevCull) glEnable(GL_CULL_FACE); else glDisable(GL_CULL_FACE);
    if (prevOffset) glEnable(GL_POLYGON_OFFSET_FILL); else glDisable(GL_POLYGON_OFFSET_FILL);
    if (prevBlend) glEnable(GL_BLEND); else glDisable(GL_BLEND);
    glBlendFuncSeparate((GLenum)prevBlendSrcRgb, (GLenum)prevBlendDstRgb,
                        (GLenum)prevBlendSrcA, (GLenum)prevBlendDstA);
}

void gfx_opengl_draw_volumetric(int batchId)
{
    gevr_mesh_settle();
#if defined(ANDROID) || defined(GEVR_MOBILE) || defined(GEVR_IOS)
    const int mobileTier = 1;
#else
    const int mobileTier = 0;
#endif
    gevrVolumetricPrepareDraw(mobileTier);

    const GevrVolumetricBatch* batch = gevrVolumetricGetBatch(batchId);
    uint32_t count = 0;
    const GevrVolumetricPuff* puffs = gevrVolumetricGetBatchPuffs(batch, &count);
    if (!batch || !puffs || count == 0) {
        return;
    }

    GevrVolRecordedBatch rec;
    rec.meta = *batch;
    rec.puffs.assign(puffs, puffs + count);

    if (s_eyeRec && !gForceFlatShaderForMenu && !(gVrFlatPass && !s_flatRec) &&
        !(s_flatRec && current_framebuffer != 0)) {
        s_eyeVolBatches.push_back(rec);
        GevrEyeDraw d = {};
        d.isMenu = vr_dl_is_pause_or_menu;
        d.hand = -1;
        memcpy(d.viewport, s_curViewport, sizeof(d.viewport));
        memcpy(d.scissor, s_curScissor, sizeof(d.scissor));
        d.volumetric = (uint32_t)s_eyeVolBatches.size();
        d.clearDepthBefore = s_eyeClearDepth;
        d.view = (uint8_t)gevr_cur_view();
        s_eyeClearDepth = false;
        s_eyeDraws.push_back(d);
    }

    if (s_scopeRec && !gForceFlatShaderForMenu && !vr_dl_is_pause_or_menu) {
        const uint8_t mask = (s_scopeTaken[0] ? 1 : 0) | (s_scopeTaken[1] ? 2 : 0);
        if (mask) {
            s_scopeVolBatches.push_back(rec);
            GevrScopeDraw sd = {};
            sd.mask = mask;
            sd.volumetric = (uint32_t)s_scopeVolBatches.size();
            s_scopeDraws.push_back(sd);
        }
    }

    if (gevr_eye_draw_deferred()) {
        return;
    }

    static const float kId[16] = { 1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1 };
    const float* delta = !s_eyePresent ? kId : s_viewMode ? s_viewMove[gevr_cur_view()] : s_eyePresentDelta;
    const bool applyStereo = use_multiview && !gVrFlatPass && !gForceFlatShaderForMenu && !vr_dl_is_pause_or_menu;
    const bool invertY = framebuffers[current_framebuffer].invert_y;
    gevr_vol_draw_recorded(&rec, delta, batch->proj, applyStereo, true, NULL, invertY, invertY);
}
