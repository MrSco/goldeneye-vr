/*
 * Mixed Reality (MR) mode for GoldenEye VR (port/vr/vr_mr.cpp).
 *
 * Two stereo spatial view modes, with optional room passthrough (black void
 * when Passthrough is off or unavailable on the headset):
 *   1. Window (GEVR_MR_WINDOW): a grab-placeable, resizable stereo portal in
 *      your space. Lean or step your head through the frame to enter full 360 VR,
 *      with the back of the frame remaining behind you as a doorway back out.
 *      Respects your active 1st/3rd person view.
 *   2. Diorama (GEVR_MR_DIORAMA): shrinks the area around Bond into a tabletop
 *      miniature floating in front of you, clipped to a bounded cutaway box with
 *      an indoor ceiling slice and camera sightline cutaway so you can look
 *      cleanly at Bond from any angle.
 *
 * Platform strategy:
 *   Window and Diorama render purely via alpha-blended stereo eye swapchains
 *   (alpha 0 = passthrough room when VrScreenPassthrough is on, else black void;
 *   alpha 1 = game world). Passthrough backends are isolated behind vr_mr_backend()
 *   so Meta Quest (XR_FB_passthrough), OpenXR ALPHA_BLEND headsets, and Vision Pro
 *   all work through the same renderer.
 */
#ifndef GEVR_VR_MR_H
#define GEVR_VR_MR_H

#ifdef __cplusplus
extern "C" {
#endif

typedef enum GevrMrMode {
    GEVR_MR_OFF      = 0,
    GEVR_MR_WINDOW   = 1,
    GEVR_MR_DIORAMA  = 2,
    GEVR_MR_COUNT    = 3
} GevrMrMode;

typedef enum GevrMrBackend {
    GEVR_MR_BACKEND_NONE           = 0,
    GEVR_MR_BACKEND_FB_PASSTHROUGH = 1, /* Meta Quest (XR_FB_passthrough) */
    GEVR_MR_BACKEND_ALPHA_BLEND    = 2, /* OpenXR XR_ENVIRONMENT_BLEND_MODE_ALPHA_BLEND */
    GEVR_MR_BACKEND_VISIONOS       = 3  /* Apple Vision Pro mixed immersion */
} GevrMrBackend;

/* Stencil bit allocation in the multiview GL_DEPTH24_STENCIL8 attachment:
 *   bit 0 (0x01): Fast3D decal band (gfx_opengl.cpp gevr_band_decal)
 *   bit 1 (0x02): MR Window portal mask (vr_mr.cpp) */
#define GEVR_STENCIL_DECAL_BIT  0x01u
#define GEVR_STENCIL_PORTAL_BIT 0x02u

/* Clamped ranges for persisted MR settings */
#define VR_MR_WINDOW_DIST_MIN     0.50f
#define VR_MR_WINDOW_DIST_MAX     3.50f
#define VR_MR_WINDOW_WIDTH_MIN    0.50f
#define VR_MR_WINDOW_WIDTH_MAX    2.80f
#define VR_MR_WINDOW_HEIGHT_MAX   0.85f
#define VR_MR_DIORAMA_SCALE_MIN   10.0f
#define VR_MR_DIORAMA_SCALE_MAX  180.0f
#define VR_MR_DIORAMA_RADIUS_MIN  0.25f
#define VR_MR_DIORAMA_RADIUS_MAX  2.50f
#define VR_MR_DIORAMA_ROOF_MIN    1.80f
#define VR_MR_DIORAMA_ROOF_MAX   12.00f

/* Persisted settings (defined in vr_mr.cpp, stubbed in flat_headset.c) */
extern int   VrMixedReality;        /* GevrMrMode: 0 Off, 1 Window, 2 Diorama */
extern float VrMrWindowDist;        /* Window placement distance from head, metres */
extern float VrMrWindowWidth;       /* Window physical width, metres */
extern float VrMrWindowHeight;      /* Window vertical offset from eye level, metres */
extern float VrMrDioramaScale;      /* World metres per real metre (e.g. 30 = 1:30 miniature) */
extern float VrMrDioramaRadius;     /* Tabletop cutaway half-width in real metres */
extern int   VrMrDioramaRoofCut;    /* 0 = Off, 1 = Dollhouse (all ceilings), 2 = View cutaway only */
extern float VrMrDioramaRoofHeight; /* Dollhouse ceiling slice height above Bond's floor, game metres */
extern int   VrMrSpectatorOverview; /* 1 = Full-Arena Overview (default), 0 = Follow Player */
extern int   VrMrSpectatorCleanHud; /* 1 = Hide spectator labels/HUD clutter for clean recording */
extern int   VrMrDioramaAimLine;    /* 1 = a faint line from Bond along his aim to where his shot lands */
extern int   VrMrWindowThirdPerson; /* the Window's view: 0 = first person (Stereo VR through the portal), 1 = third person */

/* Capability & backend state */
void vr_mr_set_alpha_blend_supported(int supported);
void vr_mr_set_multiplayer(int isMp);
void vr_mr_set_read_only(int readOnly);
int  vr_mr_is_read_only(void);
int  vr_mr_backend(void);
int  vr_mr_supported(void);
const char *vr_mr_blocked_reason(void);

/* Active mode queries (safe to call from C game code and C++ renderer) */
int  vr_mr_mode(void);
int  vr_mr_active(void);
int  vr_mr_wants_passthrough(void);
int  vr_mr_needs_transparent_eye(void);
int  vr_mr_skip_sky(void);
int  vr_mr_window_active(void);
int  vr_mr_window_inside(void);
int  vr_mr_diorama_active(void);
int  vr_mr_suppress_head_walk(void);
int  vr_mr_wants_third_person(void);
int  vr_mr_stencil_mask_active(void);   /* the Window's portal test is on (placed, head outside) */
/* The Window's portal test for the renderer (gfx_opengl.cpp gfx_opengl_set_mr_window): game
 * camera space (unitsPerM to the metre) to the Window's frame in metres (column-major), the
 * two eyes there, its half width, half height, curve radius (0 flat) and pop-out limit, and
 * its feather, pop-out fade and side margin. 0 when the Window has no portal this frame. */
int  vr_mr_window_shader(float unitsPerM, float mat[16], float eyes[6], float rect[4], float fx[4]);
/* Cutscenes in the Window play in 3D through it (bondview2.c gevrStereoFrame): wanted while the
 * Window is the play mode and placed; the cutscene's camera (world units, unitsPerM to the metre)
 * moved by your head's place and turn relative to where you stood when it was placed. */
int  vr_mr_window_cutscene_wanted(void);
int  vr_mr_window_cutscene_camera(float pos[3], float look[3], float up[3], float unitsPerM);
/* The Window is a fixed portal in play too (owner, 2026-11-30: first person felt like Stereo
 * VR with a vignette): the game's camera (Bond's eye, or the third-person camera) stands at
 * the spot in front of the window and the head only moves and turns the view from there,
 * as vr_mr_window_cutscene_camera; the stick turns Bond. */
int  vr_mr_window_portal(void);
/* The Diorama's aim line (bondview2.c, each frame): play-space ends, or off */
void vr_mr_set_aim_line(int on, const float from[3], const float to[3]);
/* Flat screens (menus, folders, the watch, a cutscene's picture) on the Window (vr_openxr.cpp):
 * its centre, yaw, width (an arc's length when curved), height and curve radius (0 flat). */
int  vr_mr_window_screen(float pos[3], float *yaw, float *width, float *height, float *curveR);
/* The screen's Screen size / Screen distance rows (and its stick) while the screen is on the
 * Window: the Window's width (the angle fov degrees at dist) and distance. */
void vr_mr_window_resize(float dist, float fovDeg);
/* For each eye, its clip space (from vp0 / vp1, play space) to the Window's frame: the
 * renderer takes a screen-space draw (the background fill, the HUD) as seen at infinity
 * along that pixel's line of sight. 0 when the Window has no portal. */
int  vr_mr_window_screen_mats(const float vp0[16], const float vp1[16], float out[32]);
#define VR_MR_WINDOW_POP_OUT_M   1.00f   /* owner, 2026-11-30: things come about a metre out of it */
#define VR_MR_WINDOW_POP_FADE_M  0.20f
#define VR_MR_WINDOW_SIDE_M      0.35f   /* and this far past its sides */

/* Placement, grabbing and recenter */
void vr_mr_recenter(void);
void vr_mr_grab(int active, float stickX, float stickY, float dt);
void vr_mr_grab_roof_height(float stickY, float dt);
int  vr_mr_cycle_roof_cut(void);
float vr_mr_diorama_view_scale(void);
int  vr_mr_is_grabbing(void);

/* Diorama camera, room bounds, and GPU cutaway clip matrix */
void vr_mr_diorama_set_stage_bounds(float minX, float maxX, float minZ, float maxZ);
void vr_mr_diorama_set_focus(const float bondPos[3], float floorY, int isIndoor, float worldYawDeg);
int  vr_mr_diorama_camera(float camPos[3], float camLook[3], float camUp[3], float *worldScaleOut);
int  vr_mr_diorama_bounds(float minWorld[3], float maxWorld[3]);
int  vr_mr_clip_matrix(const float camPos[3], const float camLook[3], const float camUp[3],
                       float visScale, float outMat[16]);
int  vr_mr_diorama_occlusion(const float camPos[3], const float bondPos[3],
                             float outCam[4], float outBond[4]);
int  vr_mr_diorama_viewer_yaw(float *yawDegOut);
void vr_mr_diorama_orbit(float deltaRad);
void vr_mr_diorama_set_spectator_overview(int active);
int  vr_mr_diorama_spectator_overview(void);
void vr_mr_diorama_spectator_input(float leftX, float leftY, float rightX, float rightY, float dt);

/* Per-XR-frame head update & GL pass hooks (called from vr_openxr.cpp) */
void vr_mr_update_head(const float leftPos[3], const float leftQuat[4],
                       const float rightPos[3], const float rightQuat[4]);
void vr_mr_set_camera_head_pose(const float pos[3], const float quat[4]);
void vr_mr_begin_eye_pass(const float vp0[16], const float vp1[16]);
void vr_mr_end_eye_pass(const float vp0[16], const float vp1[16]);
void vr_mr_gl_shutdown(void);

/* ============================================================================
 * Room-Space Scene Surfaces (Meta Quest Space Setup / XR_FB_scene)
 * ============================================================================ */
void  vr_mr_scene_clear(void);
void  vr_mr_scene_set_floor_y(float floorY);
void  vr_mr_scene_add_platform(float cx, float topY, float cz,
                               float halfX, float halfZ, float yawRad,
                               float height, int isFloor);
void  vr_mr_scene_add_wall(float x0, float z0, float x1, float z1,
                           float minY, float maxY);
int   vr_mr_scene_platform_count(void);
int   vr_mr_scene_wall_count(void);
unsigned int vr_mr_scene_version(void);
int   vr_mr_scene_export_mesh(float unitsPerPlayM,
                              float *outVerts, int maxVerts,
                              int *outIndices, int maxTris,
                              int *outVertCount, int *outTriCount);
float vr_mr_scene_support_y(float x, float z, float footY, float maxStepUp);
void  vr_mr_scene_resolve_walls(float pos[3], float radius, float maxStepUp);

/* ============================================================================
 * Plucked Room-Space Characters (Bond + Enemies running & fighting in room)
 * ============================================================================ */
#define VR_MR_ROOM_MAX_ACTORS    8
#define VR_MR_ROOM_ACTOR_HELD    0
#define VR_MR_ROOM_ACTOR_FALLING 1
#define VR_MR_ROOM_ACTOR_GROUND  2
#define VR_MR_ROOM_ACTOR_DEAD    3

#define VR_MR_GUARD_ACT_IDLE        0
#define VR_MR_GUARD_ACT_RUN         1
#define VR_MR_GUARD_ACT_FIRE_STAND  2
#define VR_MR_GUARD_ACT_FIRE_CROUCH 3
#define VR_MR_GUARD_ACT_ROLL_LEFT   4
#define VR_MR_GUARD_ACT_ROLL_RIGHT  5
#define VR_MR_GUARD_ACT_RELOAD      6

typedef struct GevrMrRoomActor {
    int   active;
    int   isBond;
    int   entityId;     /* 0 = Bond, >0 = guard slot index + 1 */
    int   state;        /* VR_MR_ROOM_ACTOR_* */
    int   heldHand;     /* 0 left, 1 right, -1 none */
    float pos[3];       /* feet position in OpenXR play space, metres */
    float vel[3];       /* velocity, m/s */
    float yaw;          /* facing radians: fwd = (-sin(yaw), 0, +cos(yaw)) */
    float heightM;      /* real height in metres (default 0.30 m) */
    float hp;           /* 0..100 */
    float moveSpeed;    /* 0..1 normalized walk/run speed */
    float moveFwd;      /* -1..+1 forward velocity relative to facing */
    float moveSide;     /* -1..+1 rightward strafe velocity relative to facing */
    float shotDir[3];   /* unit direction of last incoming bullet in play space */
    float woundPos[3];  /* 3D wound position in play space of last incoming bullet */
    float hitBondDir[3];/* unit direction of guard bullet that hit Bond */
    float hitFlash;     /* unused (kept for struct compat) */
    float fireCooldown; /* seconds until next shot */
    float fireAnim;     /* >0 while holding extended-arm aiming/shooting animation */
    float deadTimer;    /* seconds since dying */
    float aiTimer;      /* AI strafe/retarget timer */
    float strafeDir;    /* -1 or +1 */
    int   guardAction;  /* VR_MR_GUARD_ACT_* */
    int   lastHitPart;  /* GoldenEye HIT_* body part of last hit (e.g. HIT_HEAD=8, HIT_CHEST=15) */
    int   hatShotOff;   /* 1 once this guard's hat has been shot off */
    int   firing;       /* 1 on frame actor fires */
    int   justDamaged;  /* 1 on frame actor took a hit */
    int   justDied;     /* 1 on frame actor died */
    int   justLostHat;  /* 1 on frame guard's hat was shot off */
    int   justReloaded; /* 1 on frame guard started reloading */
    int   justHitBond;  /* 1 on frame guard bullet actually struck Bond */
} GevrMrRoomActor;

void vr_mr_room_clear(void);
unsigned int vr_mr_room_clear_count(void);
void vr_mr_reset_scene(void);
void vr_mr_pluck_begin_frame(void);
void vr_mr_pluck_add_candidate(int entityId, int isBond,
                               const float worldPos[3], const float viewPos[3],
                               float visScale);
void vr_mr_pluck_set_aim(float aimX, float aimY);
void vr_mr_pluck_input(int leftGrip, int rightGrip,
                       float moveX, float moveY, float turnX, int fireBtn,
                       float dt);
void vr_mr_room_bond_fire_shot(float damage);
void vr_mr_room_kill_bond(void);
void vr_mr_room_set_guard_weapon(int slot, int isAuto, float shotIntervalSec,
                                 int burstMin, int burstMax, float burstPauseSec,
                                 int magSize);
int  vr_mr_room_actor_count(void);
int  vr_mr_room_bond_active(void);
int  vr_mr_room_is_plucked(int entityId);
int  vr_mr_room_get_actor(int slot, GevrMrRoomActor *out);
void vr_mr_room_set_muzzle(int slot, const float muzzlePlay[3]);
int  vr_mr_room_actor_view_mtx(int slot, float outMtx[16]);
int  vr_mr_room_space_to_view_mtx(float unitsPerPlayM, float outMtx[16]);
int  vr_mr_view_to_play(const float viewPos[3], float outPlay[3]);
int  vr_mr_world_to_play(const float worldPos[3], float outPlay[3]);
int  vr_mr_pluck_take_haptic(int hand, float *ampOut, float *durOut);
int  vr_mr_pluck_grip_busy(void);
int  vr_mr_offhand_state(float *scaleOut, int *grippingOut);

#ifdef __cplusplus
}
#endif

#endif /* GEVR_VR_MR_H */
