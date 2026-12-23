/*
 * Mixed Reality (MR) mode for GoldenEye VR (port/vr/vr_mr.cpp).
 *
 * A stereo spatial view mode, with optional room passthrough (black void when
 * Passthrough is off or unavailable on the headset):
 *   Diorama (GEVR_MR_DIORAMA): shrinks the area around Bond into a tabletop
 *      miniature floating in front of you, clipped to a bounded cutaway box with
 *      an indoor ceiling slice and camera sightline cutaway so you can look
 *      cleanly at Bond from any angle.
 *
 * The Window (a portal in your room, GEVR_MR_WINDOW) was scrapped on 2026-12-01; its
 * saved value plays as Stereo VR (vr_mr_mode).
 *
 * Platform strategy:
 *   The Diorama renders purely via alpha-blended stereo eye swapchains
 *   (alpha 0 = passthrough room when VrScreenPassthrough is on, else black void;
 *   alpha 1 = game world). Passthrough backends are isolated behind vr_mr_backend()
 *   so Meta Quest (XR_FB_passthrough), OpenXR ALPHA_BLEND headsets, and Vision Pro
 *   all work through the same renderer.
 */
#ifndef GEVR_VR_MR_H
#define GEVR_VR_MR_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum GevrMrMode {
    GEVR_MR_OFF      = 0,
    GEVR_MR_WINDOW   = 1,   /* scrapped 2026-12-01: kept so a saved 2 stays the Diorama */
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
 *   bit 1 (0x02): a house breach's hole, its slice drawn only there (gevr_portal_*) */
#define GEVR_STENCIL_DECAL_BIT  0x01u
#define GEVR_STENCIL_PORTAL_BIT 0x02u

/* Clamped ranges for persisted MR settings */
#define VR_MR_DIORAMA_SCALE_MIN   10.0f
#define VR_MR_DIORAMA_SCALE_MAX  180.0f
#define VR_MR_DIORAMA_RADIUS_MIN  0.25f
#define VR_MR_DIORAMA_RADIUS_MAX  2.50f
#define VR_MR_DIORAMA_ROOF_MIN    1.80f
#define VR_MR_DIORAMA_ROOF_MAX   12.00f
/* the spectator's board, from the table's middle (m, each axis): where a grip may put it (3 m
 * from a head anywhere in a room) and what a saved one loads as, the one limit for both */
#define VR_MR_SPECTATOR_BOARD_MAX 8.00f

/* Persisted settings (defined in vr_mr.cpp, stubbed in flat_headset.c) */
extern int   VrMixedReality;        /* GevrMrMode: 0 Off, 2 Diorama (1, the Window, plays as Off) */
extern float VrMrDioramaScale;      /* World metres per real metre (e.g. 30 = 1:30 miniature) */
extern float VrMrDioramaRadius;     /* Tabletop cutaway half-width in real metres */
extern int   VrMrDioramaRoofCut;    /* 0 = Off, 1 = Dollhouse (all ceilings), 2 = View cutaway only */
extern float VrMrDioramaRoofHeight; /* Dollhouse ceiling slice height above Bond's floor, game metres */
extern int   VrMrSpectatorCleanHud; /* 1 = Hide spectator labels/HUD clutter for clean recording */
extern int   VrMrSpectatorBoardPlaced; /* 1 = the spectator's board stands where it was put (by a grip) */
extern float VrMrSpectatorBoard[3];    /* its top middle from the table's middle, in the table's turn, metres */
extern int   VrMrDioramaAimLine;    /* 1 = a faint line from Bond along his aim to where his shot lands */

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
int  vr_mr_house_round(void);   /* a Your House round on the headset: passthrough, the boundary off */
int  vr_mr_skip_sky(void);
/* a house round cuts guards behind the scanned walls and furniture (gevr_house_occlude.h) */
int  vr_mr_house_holes(void);
int  vr_mr_diorama_active(void);
int  vr_mr_suppress_head_walk(void);
int  vr_mr_wants_third_person(void);
/* The Diorama's aim line (bondview2.c, each frame): play-space ends, or off */
void vr_mr_set_aim_line(int on, const float from[3], const float to[3]);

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
/* where the table shows the level solid, level units, as the renderer clips it: the square about
 * (out[0], out[1]) x, z on the axes right (out[2], out[3]) and back (out[4], out[5]), out[6]
 * half wide, y from out[7] to out[8]; room geometry only up to out[9] (the dollhouse cut) */
int  vr_mr_diorama_solid(float out[10]);
int  vr_mr_clip_matrix(const float camPos[3], const float camLook[3], const float camUp[3],
                       float visScale, float outMat[16]);
int  vr_mr_diorama_occlusion(const float camPos[3], const float bondPos[3],
                             float outCam[4], float outBond[4]);
int  vr_mr_diorama_viewer_yaw(float *yawDegOut);
void vr_mr_diorama_orbit(float deltaRad);
void vr_mr_diorama_set_spectator_overview(int active);
void vr_mr_diorama_set_ceiling(float metresOverFloor);   /* a ceiling low over Bond (0 none): the roofs' cut goes under it */
int  vr_mr_diorama_spectator_overview(void);
void vr_mr_diorama_spectator_input(float leftX, float leftY, float rightX, float rightY, float dt);
/* A spectator's Diorama, whatever the Play mode (docs/spectator.md): in the headset
 * (stereo) or on a flat screen, where a virtual head looks on from vr_mr_flat_view */
void vr_mr_spectator_diorama(int stereo, int flat);
/* a watch begins (1) or ends (0): its own table size, width and roofs, the viewer's kept */
void vr_mr_spectator_session(int on);
void vr_mr_diorama_spectator_pan_to(float worldX, float worldZ);
float vr_mr_diorama_spectator_fit_scale(void);
int  vr_mr_flat_diorama_active(void);   /* a flat screen's: a spectator's or a player's */
/* a player's own on a flat screen (docs/mixed-reality.md, "On a flat screen"): on or off, each frame */
void vr_mr_flat_play(int on);
int  vr_mr_diorama_playing(void);       /* played in: a headset's, or a flat screen's player's */
extern int   VrFlatDiorama;
extern float VrFlatDioramaZoom, VrFlatDioramaTilt;
#define FLAT_DIORAMA_ZOOM_DEFAULT 12.0f
#define FLAT_DIORAMA_TILT_DEFAULT 58.0f
#define FLAT_DIORAMA_TILT_MIN 25.0f
#define FLAT_DIORAMA_TILT_MAX 85.0f
int  vr_mr_head_play(float out[3]);
int  vr_mr_head_play_basis(float fwd[3], float up[3]);   /* ...and which way it looks */
void vr_mr_flat_view(float pitchRad, float distM);
/* a headset spectator's names over the figures, each frame (gevr_spectator.c): cleared,
 * then one a player; the pointed and followed ones with a stats line */
enum { VR_MR_TAG_PLAIN = 0, VR_MR_TAG_POINTED = 1, VR_MR_TAG_FOLLOWED = 2, VR_MR_TAG_OFF_FLOOR = 3, VR_MR_TAG_HELD = 4 };
void vr_mr_spectator_tags_clear(void);
/* health, armour: 0..1 (1 full), each a bar along the foot; health < 0 none */
void vr_mr_spectator_tag_add(const float at[3], const char *name, const char *stats, int style, int team,
                             float health, float armour);
int  vr_mr_spectator_tag_count(void);
/* the standings' board beside the table, each frame: hidden, or a title and its rows */
void vr_mr_spectator_board_hide(void);
void vr_mr_spectator_board_title(const char *title, const char *clock);
/* after the title: the arena's floor ("Floor 1 of 2"; "" one floor), a line under the rows
 * with the stick click that steps it */
void vr_mr_spectator_board_floor(const char *floor);
void vr_mr_spectator_board_row(const char *name, int kills, int losses, int points, int style, int team,
                               float health, float armour);
int  vr_mr_spectator_board_rows(void);
/* the controls of the view, lines under the rows (one HUD for the table) */
void vr_mr_spectator_board_tips(const char *text);
int  vr_mr_spectator_board_tip_count(void);
const char *vr_mr_spectator_board_tip(int i);
/* a hand's pointer on the board (1, the point and how far along); a grip on it holds it on
 * the pointer and it stays where let go (hand -1 or grip 0 lets go); the hand holding it */
int  vr_mr_spectator_board_hit(const float from[3], const float dir[3], float at[3], float *t);
int  vr_mr_spectator_board_hold(int hand, const float from[3], const float dir[3], int grip);
int  vr_mr_spectator_board_held(void);
/* the roofs' view: 0 off, 1 Dollhouse, 2 View (the watch's own while watching) */
int  vr_mr_diorama_roof_cut(void);
/* a headset in a player's eyes: no Diorama of the viewer's own */
void vr_mr_spectator_eyes(int on);
/* the table's middle in the world, where the arena's sounds are heard from (0: none) */
int  vr_mr_diorama_focus(float out[3]);
/* the table's size: the watch's own, or while watching the spectator's (vr_mr_spectator_session) */
float *vr_mr_diorama_scale_ref(void);
float *vr_mr_diorama_radius_ref(void);
/* A spectator's variation on the one pluck (vr_mr_pluck_input; gevr_spectator.c): what a hand
 * points at (an entity as vr_mr_copy_held's, -1, and where its ring is), the hand that points
 * (vr_mr_pluck_point: this one now, its trigger pulled), a hand holding the board, which neither
 * points nor plucks, and how far along a hand's pointer the board is (metres, 0 not on it): only
 * a figure nearer than that, and right on the pointer, is pointed at */
int  vr_mr_pluck_pointed(int hand, float at[3]);
int  vr_mr_pluck_active_hand(void);
void vr_mr_pluck_point(int hand);
void vr_mr_pluck_hand_busy(int hand, int busy);
void vr_mr_pluck_hand_board(int hand, float metres);
/* The figures out of the table, solo, online and a spectator's alike (vr_mr.cpp). VR_MR_COPY_SLOTS
 * of them: slots 0 and 1 the hands' (held, or standing on that hand's palm), the rest let go
 * (free, or standing where put down). Held or free, a figure is the game's ragdoll in the
 * figures' house (gevr_house_figures.c); standing, the live figure drawn there (chr.c
 * gevrMrCopyHeldRender), or solo on the room's floor a room actor. A slot's entity id (0 this
 * player's Bond, guard slot + 1, VR_MR_COPY_PLAYER + player) or -1; release one slot's (-1
 * all); their panels each tick: begin, then one per slot; a slot's pose (feet, turn), 0 when
 * empty; a standing one's model-to-view matrix */
#define VR_MR_COPY_PLAYER 900
/* online and spectating: the copy a pluck takes, a character of his own on this machine alone
 * (gevr_toys.c), VR_MR_TOY_ENTITY + his number: from there on all of solo's flow is his */
#define VR_MR_TOY_ENTITY  800
/* chr.c, after the hands: the slot's figure is his copy now */
void vr_mr_copy_become(int slot, int entityId);
#define VR_MR_COPY_SLOTS  6
int  vr_mr_copy_held(int slot);
void vr_mr_copy_release(int slot);
int  vr_mr_copy_held_view_mtx(int slot, int *entityId, float outMtx[16]);
int  vr_mr_copy_pose(int slot, float feet[3], float quat[4]);
/* For the game's ragdoll, each tick: a slot's figure is held (his collar at the pinch, play
 * metres), free, standing, or none; his entity, where he stands or was (feet, yaw). Then his
 * body back: feet, head, up, facing and whether it lies still. Palms it may land on: hand's
 * open palm, its middle and normal, 0 when it carries nothing. */
#define VR_MR_FIG_NONE  0
#define VR_MR_FIG_HELD  1
#define VR_MR_FIG_FREE  2
#define VR_MR_FIG_STAND 3
#define VR_MR_FIG_RISE  4   /* getting up where he lay (gevr_ragdoll_rise.c) */
int  vr_mr_figure_state(int slot, int *entityId, float collar[3], float feet[3], float *yaw);
void vr_mr_figure_body(int slot, const float feet[3], const float head[3], const float up[3], float yaw, int still);
/* a let-go figure lying still a while gets up (dt: game time): 1 once he has lain long enough */
int  vr_mr_toy_rested(int slot, float dt);
/* he starts: where he lay sorted out (an open palm, something in the room, the table's level),
 * his spot there from his hips' and his heading taken; the slot he is in now */
int  vr_mr_fig_rise(int slot, const float hips[3], float yaw);
/* he is up, at feet facing yaw: standing on the palm, in the room (his own chr there, or the
 * copy standing) 1; 0 when he goes back where he came from (off the table's level, or nothing
 * under him): fade him, then vr_mr_copy_release */
int  vr_mr_fig_risen(int slot, const float feet[3], float yaw);
/* once after a fresh pluck into the slot (his old body, if any, goes for a new one) */
int  vr_mr_figure_take_fresh(int slot);
int  vr_mr_palm_pose(int hand, float c[3], float n[3]);
void vr_mr_copy_tags_begin(void);
void vr_mr_copy_tag(int slot, const char *name, const char *stats, float health, float armour);
/* a plucked figure's drawn height against a 30 cm Bond's (1), as chr.c measures his posed model:
 * where he is pinched, by the collar, and how long he is as a toy */
void vr_mr_copy_set_tall(int entityId, float ratio);
/* a hand holding a figure, or one standing on its palm */
int  vr_mr_hand_holding(int hand);
/* input.c, each frame: the player is playing (a stick pushed, a trigger held); the hands
 * neither point nor pluck then, nor for a quiet moment after */
void vr_mr_pluck_note_play(int busy);
/* how far ahead of the palm, along the fingers, the drawn hand pinches a figure (metres):
 * where its thumb meets its index (bondview2.c gevrMrRenderWatchArm measures it) */
void vr_mr_set_pinch_reach(float metres);
/* a hand points at a figure now (its ring and ray drawn) */
int  vr_mr_pluck_hovering(void);
/* ...that hand (only the active one points: the last squeezed, or the one moving) */
int  vr_mr_pluck_pointing(int hand);
/* a hand's own laser, each frame (a figure pointed at has the pluck's ring and ray instead):
 * mode 0 off, 1 at nothing or the board, 4 at the arena's floor; from the hand to where it ends (play space) */
void vr_mr_spectator_pointer(int hand, int mode, const float from[3], const float to[3]);

/* Per-XR-frame head update & GL pass hooks (called from vr_openxr.cpp) */
void vr_mr_update_head(const float leftPos[3], const float leftQuat[4],
                       const float rightPos[3], const float rightQuat[4]);
void vr_mr_set_camera_head_pose(const float pos[3], const float quat[4]);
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
/* The scanned room mesh (Quest 3 global mesh), play-space metres, 3 indices a triangle;
 * replaces the boxes for support, walls and the ragdolls' room. NULL clears it. */
void  vr_mr_scene_set_mesh(const float *verts, int numVerts, const uint32_t *indices, int numIndices);
int   vr_mr_scene_mesh_tri_count(void);
/* the highest ground under (x, z) within the step-up: the room (mesh, else boxes), then
 * open level palms (a figure dropped on your hand lands there) */
float vr_mr_scene_support_y(float x, float z, float footY, float maxStepUp);
void  vr_mr_scene_resolve_walls(float pos[3], float radius, float maxStepUp);
/* where the Diorama stands (Bond's floor), and whether a table holds it */
int   vr_mr_diorama_base(float pos[3], int *onTable);
/* the off hand near the base ring: 1 on it (its grip slides the Diorama), 0 from 20 cm;
 * the ring shows only then */
float vr_mr_base_ring_nearness(void);

/* ============================================================================
 * Room actors, solo: Bond and guards put down on the real room's floor, each playing on as
 * himself with the game's own AI (gevr_house_figures.c, docs/house-mixed-reality.md step 7).
 * Held, thrown and lying they are figure slots (above); HELD and FALLING are no longer used.
 * ============================================================================ */
#define VR_MR_ROOM_MAX_ACTORS    8
#define VR_MR_HELD_FIGURE_M      0.30f   /* a figure in the hand: solo's plucked ones, a spectator's */
#define VR_MR_ROOM_ACTOR_HELD    0
#define VR_MR_ROOM_ACTOR_FALLING 1
#define VR_MR_ROOM_ACTOR_GROUND  2
#define VR_MR_ROOM_ACTOR_DEAD    3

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
    float hp;           /* 0..100: 0 once his chr has died */
    float deadTimer;    /* seconds since dying */
    int   real;         /* 1: his level chr in the room's house plays him (gevr_house_figures.c);
                           his pose comes from there */
    int   onPalm;       /* 0: a figure on a palm is a figure slot now */
} GevrMrRoomActor;

void vr_mr_room_clear(void);
unsigned int vr_mr_room_clear_count(void);

/* The Diorama's figures on the game's own AI (docs/house-mixed-reality.md, step 7).
 * vr_mr_diorama_chosen: the saved choice (solo, the Diorama), readable while a stage loads
 * (vr_mr_diorama_active is 0 then). A landed figure's pose from its level chr each frame
 * (play-space feet, yaw as GevrMrRoomActor's, dead or not); a slot let go (back on the
 * table); entityId's chr runs its own AI (in the room, on the floor or dead there); a test
 * hook dropping entityId at play, falling or (the PC rig: no hands, no room physics) stood
 * there. */
int  vr_mr_diorama_chosen(void);
void vr_mr_room_set_real_pose(int slot, const float pos[3], float yaw, int dead);
void vr_mr_room_release(int slot);
int  vr_mr_room_actor_live(int entityId);
int  vr_mr_room_test_drop(int entityId, int isBond, const float play[3], int falling);
/* the PC rig's too: a figure let go in the air there, a ragdoll (his slot) */
int  vr_mr_fig_test_let_go(int entityId, const float play[3]);
void vr_mr_reset_scene(void);
void vr_mr_pluck_begin_frame(void);
void vr_mr_pluck_add_candidate(int entityId, int isBond,
                               const float worldPos[3], const float viewPos[3],
                               float visScale);
void vr_mr_pluck_input(int leftGrip, int rightGrip, float dt);
int  vr_mr_room_actor_count(void);
int  vr_mr_room_bond_active(void);
int  vr_mr_room_is_plucked(int entityId);
int  vr_mr_room_get_actor(int slot, GevrMrRoomActor *out);
int  vr_mr_room_actor_view_mtx(int slot, float outMtx[16]);
int  vr_mr_room_space_to_view_mtx(float unitsPerPlayM, float outMtx[16]);
int  vr_mr_view_to_play(const float viewPos[3], float outPlay[3]);
int  vr_mr_world_to_play(const float worldPos[3], float outPlay[3]);
int  vr_mr_pluck_take_haptic(int hand, float *ampOut, float *durOut);
int  vr_mr_pluck_grip_busy(void);
int  vr_mr_offhand_state(float *scaleOut, int *grippingOut);
/* either hand's arm in the Diorama (gunfire.c gevrMrRenderOffHand): 1 drawn, its scale and
 * whether it grips. The off hand (0, the watch arm) inside the game world; a spectator's
 * either hand also while it points or holds a player. Solo's hand 1 holds the gun: none. */
int  vr_mr_hand_state(int hand, float *scaleOut, int *grippingOut);

#ifdef __cplusplus
}
#endif

#endif /* GEVR_VR_MR_H */
