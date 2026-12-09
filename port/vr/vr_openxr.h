#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <openxr/openxr.h>
#include <SDL.h>

#ifdef ANDROID
#include <openxr/openxr_platform.h>
#include <android/log.h>
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO,  "GoldenEye-VR", __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "GoldenEye-VR", __VA_ARGS__)
#else
#define LOGI(...) vr_log(__VA_ARGS__)
#define LOGE(...) vr_log(__VA_ARGS__)
#endif


#ifdef __cplusplus
#ifdef ANDROID
// Global Variable Android (vr_android_jni.cpp)
extern jobject g_activity;        // ApplicationContext
extern ANativeWindow* g_window;   // Surface native
extern JavaVM* g_vm;              // Java VM
#endif

struct VRState {
    XrInstance instance;
    XrSystemId systemId;
    XrSession session;
    XrSpace playSpace;
    XrSpace viewSpace;
    XrSwapchain swapchains[2];
    bool sessionRunning;
};

extern VRState g_vrState;

int shaders_build_xr_view(
        float px, float py, float pz,
        float qx, float qy, float qz, float qw,
        float outV[16]);

int shaders_build_xr_projection(
        float tanLeft, float tanRight,
        float tanUp,   float tanDown,
        float znear,   float zfar,
        float outP[16]);


#endif


extern XrVector3f gHeadPos;
extern XrQuaternionf vr_HMD_rot_Q;
extern XrQuaternionf gRawHeadQ;
extern XrQuaternionf vr_recenter_rot_Q;
extern float XrAspect;

extern float gCtrlPos[2][3];
extern float gCtrlQuat[2][4];
extern float gCtrlQuatRaw[2][4];

// Gesture frame. Everything above is head-relative and carries the engine's
// mirrored basis; these are located against playSpace in raw OpenXR axes, with
// no mirror, no 90deg gun offset, no smoothing and no recoil. Swing gestures
// need one self-consistent basis, which is what this pair is for.
extern float vr_ctrl_quat_play[2][4];     // {w,x,y,z}
extern float vr_ctrl_velocity_play[2][3]; // m/s
extern float vr_head_velocity_play[3];    // m/s

// A plausible standing head (HMD) height in centimetres, used only until real
// tracking arrives. Everything that cares about the player's actual height uses
// the VrPlayerHeight setting.
#define VR_NOMINAL_HEAD_HEIGHT_CM 160.0f

// Head height above the physical floor, in centimetres. Under a floor-relative
// reference space this is exactly what the runtime reports; under LOCAL it is
// the reported Y plus a one-shot calibration offset.
extern float gVrHeadHeightCm;
extern bool gVrFloorRelativeSpace;

extern bool vr_init_done;
extern float vr_world_scale;

extern uint32_t VrRecommendedW;
extern uint32_t VrRecommendedH;

#ifdef __cplusplus
extern "C" {
#endif
// Final dimensions for a requested Quest scale, including the active device limits.
bool vr_get_render_dimensions_for_scale(float scale, int32_t *width, int32_t *height);
// Current XR eye midpoint in play space, for rebasing a lost controller pose.
int gevrVrFrameHeadPose(XrPosef *out);
// Returns total available rates; copies up to capacity whole-Hz choices from this session.
int vr_get_supported_refresh_rates(int *rates, int capacity);
#ifdef __cplusplus
}
#endif


typedef enum {
    VR_EYEHEIGHT_STAND = 0,
    VR_EYEHEIGHT_DUCK,
    VR_EYEHEIGHT_SQUAT
} VrEyeheightMode;


#define VR_MENU_HUD_CAPTURE_BEGIN_L 0x56530000
#define VR_MENU_HUD_CAPTURE_END_L   0x56530001
#define VR_WEP_HUD_CAPTURE_BEGIN_L 0x56550000
#define VR_WEP_HUD_CAPTURE_END_L   0x56550001
extern void gfx_vr_hud_capture_begin_L(void);
extern void gfx_vr_hud_capture_end_L(void);

#define VR_WEP_HUD_CAPTURE_BEGIN_R 0x56560000
#define VR_WEP_HUD_CAPTURE_END_R   0x56560001
extern void gfx_vr_hud_capture_begin_R(void);
extern void gfx_vr_hud_capture_end_R(void);

#define VR_HUD_CAPTURE_BEGIN_H 0x56570000
#define VR_HUD_CAPTURE_END_H 0x56570001
// GoldenEye (issue #42): the head-locked HUD's draws between these keep their
// full size. Every other flat HUD draw is shrunk to two thirds round the
// panel's centre (the vertex shader's "legal" branch, w = 1.5), which put the
// countdown timer, drawn at the foot of the game's screen, near the middle of
// the view among the messages (user). Full size, it sits at the panel's foot.
#define VR_HUD_FULL_SIZE_BEGIN 0x56590000
#define VR_HUD_FULL_SIZE_END   0x56590001

// GoldenEye (issue #10): the weapon panel held above the weapon hand
// (bondview2.c gevrDrawWeaponPanel), its own layer like the head-locked HUD.
#define VR_WEAPON_PANEL_CAPTURE_BEGIN 0x565C0000
#define VR_WEAPON_PANEL_CAPTURE_END   0x565C0001
extern void gfx_vr_hud_capture_begin_P(void);
extern void gfx_vr_hud_capture_end_P(void);

// GoldenEye: between these, fast3d swaps front and back for face culling. The
// stereo left arm is the fist viewmodel drawn through a mirrored matrix, and
// the fist's own display lists turn on back-face culling, which the mirror
// turns into front-face culling (the arm showed only its inside faces).
#define VR_CULL_MIRROR_BEGIN 0x56580000
#define VR_CULL_MIRROR_END   0x56580001
// GoldenEye (#399): the watch in one view of a split screen. Its pages' screen
// rectangles (text, bars) and scissors are laid out for the whole 320x240
// screen; between these, fast3d scales them into the view set last, about its
// centre (bondview2.c bondviewRenderWatch).
#define VR_SCREEN_BOX_BEGIN 0x566A0000
#define VR_SCREEN_BOX_END   0x566A0001
// GoldenEye: a house round's breach slices (gevr_house_slice.c), each kept to its own
// hole with the stencil's portal bit (gfx_opengl.cpp gevr_portal_*). MARK: the hole's quad
// sets the bit where it passes the depth test, drawing no colour or depth; TEST: what
// follows draws only where the bit is set; CLEAR: the quad again, untested, unsets it;
// OFF: back to plain draws. Each draw keeps its mode for the redraws and the scope.
#define VR_HOUSE_PORTAL_OFF   0x566B0000
#define VR_HOUSE_PORTAL_MARK  0x566B0001
#define VR_HOUSE_PORTAL_TEST  0x566B0002
#define VR_HOUSE_PORTAL_CLEAR 0x566B0003
// GoldenEye: between these, fast3d draws both faces (the stereo first-person
// hands, guns and watch arm, as Perfect Dark VR draws its gun models).
#define VR_CULL_OFF_BEGIN 0x565B0000
#define VR_CULL_OFF_END   0x565B0001
// GoldenEye (issue #40): the world's draws between these are kept and drawn
// again from the sniper scope's camera (gfx_opengl.cpp gfx_vr_scope_render).
#define VR_SCOPE_REC_BEGIN 0x565D0000
#define VR_SCOPE_REC_END   0x565D0001
// ... and draws between these go to the scope only, not the eyes (its sight):
// the right hand's scope, or the left's (one per hand, port/include/gevr_scope.h).
#define VR_SCOPE_ONLY_BEGIN   0x565E0000
#define VR_SCOPE_ONLY_END     0x565E0001
#define VR_SCOPE_ONLY_BEGIN_L 0x565E0002
// ... and the eyes' draws between these are not kept for the scopes: a house round's
// see-through walls, the scopes having the house drawn plain (gevr_house_setup.c)
#define VR_SCOPE_SKIP_BEGIN   0x565E0003
#define VR_SCOPE_SKIP_END     0x565E0004
// GoldenEye (issue #72): a room's own display list (bg.c bgRenderRoomPrimary /
// Secondary). Its decals take plain polygon offset, not the stencil band:
// the band left door-shaped holes in a decal wall where the room behind
// showed through (the band is for the game's bullet holes, texSelect).
// (0x565Fxxxx is VR_HAND_DRAW, gunfire.c gevrHandTag, matched by prefix.)
#define VR_ROOM_DL_BEGIN 0x56600000
#define VR_ROOM_DL_END   0x56600001
// GoldenEye: the game's bullet impacts (explosion.c explosionRenderBulletImpactOnProp).
// Only their decals (and a hand-held gun's) take the stencil band: an impact
// quad must not hang over an edge. A model's decals lie on its own surface.
#define VR_IMPACT_DL_BEGIN 0x56610000
#define VR_IMPACT_DL_END   0x56610001
/* the render mode set next is a held model's first list (low byte 1: its later pictures pull
 * a level) or second (2: two levels) (gfx_pc.cpp s_depthPull) */
#define VR_DEPTH_PULL_NEXT 0x56630000
extern void gfx_vr_hud_capture_begin_H(void);
extern void gfx_vr_hud_capture_end_H(void);

#ifdef __cplusplus
extern "C" {
#endif

// Restart the LOCAL-space height calibration (called at level start).
void vr_recalibrate_head_height(void);

#ifdef __cplusplus
}
#endif

