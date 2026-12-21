/*
 * Watching a match (docs/spectator.md, gevr_spectator.h).
 *
 * The spectator's own moves: which view (the Diorama or a player's eyes), whom
 * the Diorama follows, a flat screen's keys, mouse and pad for both, picking a
 * player under the pointer, and the overlay's picture of it all. Where the
 * camera goes is vr_mr.cpp's (the Diorama, also for a flat screen) and
 * net_player_sync.c's (netSpectatorFrame: the spectator rides along the player
 * followed, and on a flat screen takes their view exactly).
 *
 * Owner, 2026-12-01: "we want anyone to be able to easily watch multiplayer
 * games in action and their starting point should be the diorama view"; the
 * spectator moved its camera and showed a crosshair of its own on a right click,
 * "that shouldn't be... it should just be whatever the player they are viewing
 * sees or does".
 */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include <PR/ultratypes.h>
#include "gevr_spectator.h"
#include "input.h"
#include "system.h"
#include "net/net_rules.h"   /* NET_TEAM_*: stdint only */

/* the net's side (net_core.c, net_player_sync.c), declared here so the module stands
 * on its own (port/tests/spectator_native.c compiles it with stand-ins) */
#ifndef GEVR_MAX_PLAYERS
#define GEVR_MAX_PLAYERS 8
#endif
extern bool netIsActive(void);
extern bool netLocalIsPermanentSpectator(void);
extern int gevrLocalWatches(void);          /* a spectator, or out of the round (net_core.c) */
extern int netSpectatorHides(int slot);     /* the other side, from an out player's Diorama */
extern const char *gevrSlotOutText(void);   /* bondview2.c: why this player is out, or NULL */
extern bool netSlotOccupied(int slot);
extern bool netSlotIsSpectator(int slot);
extern const char *netGetSlotName(int slot);
extern int netGetActiveSlotTeam(int slot);
extern int netGetSlotPlatform(int slot);
extern int netGetSlotPing(int slot);
extern int netStageIndexOf(uint8_t level_id);
extern const char *netStageName(int idx);
extern int netSpectatorCanWatch(int slot);
extern int netSpectatorFollowing(void);
extern void netSpectatorFollow(int slot);
extern void netSpectatorStep(int direction);
extern int gevrLocalIsPermanentSpectator(void);
extern int netSlotReady(int slot);
extern int netGetLocalSlot(void);
extern int netHordeActive(void);
extern int netHordeHeldOut(int slot);

/* the game's side */
struct player;
extern struct player *g_CurrentPlayer;
extern s32 g_gevrStereo;
extern s32 bossGetStageNum(void);
extern int gevrNativePauseOpen(void);
extern int gevrSpecPlayerPos(int slot, float eye[3], float *feetY, int *alive);   /* bondview2.c */
extern int gevrSpecPlayerVitals(int slot, float *health, float *armour);          /* bondview2.c */
extern int gevrHouseRoundFloorsWorld(float *y, int max);                          /* gevr_house_level.c */
extern int gevrSpecLocalReady(void);                                                 /* bondview2.c */
extern void gevrPausePlayerStats(int slot, int *points, int *kills, int *losses);    /* mpmenu.c */
extern int gevrPauseMatchClock(char *text, unsigned size);                           /* mpmenu.c */
extern void gevrHudMessagesClear(void);   /* bondview2.c: the HUD's messages left from play */
extern int netLocalSeatOfSlot(int slot);
/* the Diorama (vr_mr.cpp) */
extern void vr_mr_spectator_diorama(int stereo, int flat);
extern void vr_mr_spectator_eyes(int on);
extern int gevrVrReady(void);   /* vr_openxr.cpp, flat_headset.c */
extern void vr_mr_flat_view(float pitchRad, float distM);
extern void vr_mr_diorama_orbit(float deltaRad);
extern void vr_mr_diorama_spectator_input(float leftX, float leftY, float rightX, float rightY, float dt);
extern void vr_mr_diorama_spectator_pan_to(float worldX, float worldZ);
extern float vr_mr_diorama_spectator_fit_scale(void);
extern int vr_mr_diorama_focus(float out[3]);
extern float *vr_mr_diorama_scale_ref(void);    /* the watch's own table size (vr_mr_spectator_session) */
extern float *vr_mr_diorama_radius_ref(void);
extern void vr_mr_spectator_session(int on);
#define SPEC_SCALE (*vr_mr_diorama_scale_ref())
extern int VrMrSpectatorCleanHud;

#define LEVELID_TITLE_STAGE 0x5A   /* LEVELID_TITLE: the menus */

/* the flat view of the table (vr_mr_flat_view): how far down it looks, how far away */
#define SPEC_PITCH        0.86f   /* ~49 degrees down onto the table */
#define SPEC_PITCH_MIN    0.22f
#define SPEC_PITCH_MAX    1.45f
#define SPEC_DIST_ARENA   2.55f   /* metres: the whole table in view */
#define SPEC_DIST_PLAYER  0.80f   /* a player followed: closer */
#define SPEC_FOLLOW_SCALE 0.42f   /* a headset's table, following a player: this much of the whole stage's scale */
#define SPEC_DIST_MIN     0.30f
#define SPEC_DIST_MAX     5.50f
/* the whole arena's sounds: the view's edge is heard as from this far (world units, cm) */
#define SPEC_HEAR_REACH   1200.0f

static int s_was;                 /* spectating last frame */
static int s_view = GEVR_SPEC_DIORAMA;
static int s_arena = 1;           /* the Diorama shows the whole arena (else the player followed) */
static int s_hover = -1;          /* under the pointer */
static float s_pitch = SPEC_PITCH;
static float s_dist = SPEC_DIST_ARENA, s_distGoal = SPEC_DIST_ARENA;
static int s_rightWas, s_rightDrag;   /* a right drag orbits; a right click steps back */
static u64 s_lastUs;
static char s_toast[48];
static u64 s_toastUs;
/* the arena's own framing on a flat screen: where the players have been, until the
 * spectator pans or zooms it themselves (their back key frames it again) */
static int s_userFramed, s_userZoomed;
static int s_boxValid, s_boxStage = -1;
static float s_boxMin[2], s_boxMax[2];
static float s_vrScaleGoal;       /* a headset's table easing in on a player, or back out */
static int s_rightConsumed;       /* the right button's press already did its work: not again on release */
/* the arena's floor: the one most players are on, a new one taken only once it has
 * held two seconds, then eased to (the Diorama's cut follows it) */
static int s_floorValid;
static float s_floor, s_floorCandidate;
static u64 s_floorCandidateUs;
/* The floors the players have stood on this stage, a storey apart, lowest first: the
 * spectator steps the arena's cut through them (gevrSpecFloorNext; owner, 2026-12-02:
 * "the second floors aren't handled well in diorama modes... since we don't have a
 * player in world view it doesn't know what floor we are looking at"). A floor counts
 * once someone has stood within 40 cm of one height for a second and a half, so a
 * stair climbed is not one. Picked, the arena is cut there until framed afresh. */
#define SPEC_FLOORS 8
#define SPEC_STOREY 150.0f    /* world units (cm): two floors closer than this are one */
static float s_floors[SPEC_FLOORS];
static int s_floorCount, s_floorsStage = -1;
static int s_floorsHouse;   /* this stage's house floors noted (a house round) */
static float s_standY[GEVR_MAX_PLAYERS];
static u64 s_standUs[GEVR_MAX_PLAYERS];
static int s_floorPicked;     /* the spectator chose the floor */
static float s_floorPick;

/* the Diorama camera (gevrSpecNoteCamera) */
static int s_camOk;
static float s_cam[3], s_fwd[3], s_right[3], s_upv[3], s_tanY = 0.577f, s_aspect = 1.333f;

/* the overlay's scoreboard rows last frame (gevrSpecSetRowRects) */
static int s_rowCount;
static int s_rowSlot[GEVR_SPEC_ROWS];
static float s_rowRect[GEVR_SPEC_ROWS][4];
/* and its name labels over the heads (gevrSpecSetLabelRects) */
static int s_labelCount;
static int s_labelSlot[GEVR_SPEC_ROWS];
static float s_labelRect[GEVR_SPEC_ROWS][4];

static int specAboveCut(float feetY);

static void specToast(const char *text) {
    snprintf(s_toast, sizeof(s_toast), "%s", text);
    s_toastUs = sysGetMicroseconds();
}

/* this machine's spectator (for good, or late for the round) or its player out of the
 * round (bondview2.c gevrSlotOut: S&D's dead, YOLT's out of lives), in a level (not the
 * menus, not the lobby): the whole of watching (GE32's audit, 2026-12-05) */
static int specLive(void) {
    if (!netIsActive() || !gevrLocalWatches()) return 0;
    if (bossGetStageNum() == LEVELID_TITLE_STAGE) return 0;
    return gevrSpecLocalReady();
}

int gevrSpecActive(void) { return s_was; }
int gevrSpecView(void) { return s_view; }
int gevrSpecArena(void) { return s_arena; }
int gevrSpecDioramaWanted(void) { return specLive() && s_view == GEVR_SPEC_DIORAMA; }
/* a headset, also while it shows a player's eyes on its virtual screen */
static int specHeadset(void) { return g_gevrStereo || gevrVrReady(); }
int gevrSpecWantsPointer(void) { return s_was && !specHeadset(); }
int gevrSpecEyesOnScreen(void) { return specLive() && s_view == GEVR_SPEC_PLAYER; }
/* a flat screen in a player's eyes shows their gun (net_player_sync.c puts it in hand) */
int gevrSpecShowsGun(void) { return s_was && !g_gevrStereo && s_view == GEVR_SPEC_PLAYER; }

/* ---- The moves ---- */

static void specFollowFraming(void) {
    const float fit = vr_mr_diorama_spectator_fit_scale();
    /* in, from however far the arena was: half as far, no further off than SPEC_DIST_PLAYER */
    s_distGoal = s_dist * 0.5f;
    if (s_distGoal > SPEC_DIST_PLAYER) s_distGoal = SPEC_DIST_PLAYER;
    if (s_distGoal < SPEC_DIST_MIN) s_distGoal = SPEC_DIST_MIN;
    if (fit > 0.0f) s_vrScaleGoal = fit * SPEC_FOLLOW_SCALE;
}

static void specArenaFraming(void) {
    const float fit = vr_mr_diorama_spectator_fit_scale();
    s_distGoal = SPEC_DIST_ARENA;
    if (fit > 0.0f) s_vrScaleGoal = fit;
}

void gevrSpecFocus(int slot) {
    if (slot >= 0 && netSpectatorCanWatch(slot)) {
        netSpectatorFollow(slot);
        if (s_arena) specFollowFraming();
        s_arena = 0;
    } else if (slot < 0) {
        if (!s_arena) specArenaFraming();
        s_arena = 1;
    }
}

void gevrSpecJumpIn(int slot) {
    if (slot < 0) slot = netSpectatorFollowing();
    if (slot >= 0 && netSpectatorCanWatch(slot)) netSpectatorFollow(slot);
    s_view = GEVR_SPEC_PLAYER;
    sysLogPrintf(LOG_NOTE, "spectator: into slot %d's eyes", netSpectatorFollowing());
}

void gevrSpecBack(void) {
    if (s_view == GEVR_SPEC_PLAYER) {
        /* back over the table, still following them */
        s_view = GEVR_SPEC_DIORAMA;
        s_arena = 0;
        specFollowFraming();
        sysLogPrintf(LOG_NOTE, "spectator: back to the Diorama");
    } else if (!s_arena) {
        gevrSpecFocus(-1);
    } else {
        /* the arena already: framed again, as it was at the start, its floor the
         * players' again */
        s_userFramed = s_userZoomed = 0;
        s_floorPicked = 0;
        specToast("View reset");
    }
}

void gevrSpecStep(int direction) {
    netSpectatorStep(direction);
    if (s_view == GEVR_SPEC_DIORAMA) {
        if (s_arena) specFollowFraming();
        s_arena = 0;
    }
}

void gevrSpecToggleCleanHud(void) {
    VrMrSpectatorCleanHud = VrMrSpectatorCleanHud ? 0 : 1;
    specToast(VrMrSpectatorCleanHud ? "Clean HUD on" : "Clean HUD off");
}

/* ---- Picking ---- */

void gevrSpecNoteCamera(const float pos[3], const float look[3], const float up[3], float fovyDeg, float aspect) {
    float f[3] = { look[0], look[1], look[2] };
    float lf = sqrtf(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
    if (lf < 1e-6f || fovyDeg < 1.0f || aspect < 0.1f) { s_camOk = 0; return; }
    for (int i = 0; i < 3; i++) f[i] /= lf;
    /* GoldenEye's screen right is look x up (vr_mr.cpp mr_diorama_world_basis) */
    float r[3] = { f[1] * up[2] - f[2] * up[1], f[2] * up[0] - f[0] * up[2], f[0] * up[1] - f[1] * up[0] };
    float lr = sqrtf(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]);
    if (lr < 1e-6f) { s_camOk = 0; return; }
    for (int i = 0; i < 3; i++) r[i] /= lr;
    const float u[3] = { r[1] * f[2] - r[2] * f[1], r[2] * f[0] - r[0] * f[2], r[0] * f[1] - r[1] * f[0] };
    for (int i = 0; i < 3; i++) { s_cam[i] = pos[i]; s_fwd[i] = f[i]; s_right[i] = r[i]; s_upv[i] = u[i]; }
    s_tanY = tanf(fovyDeg * 0.5f * 3.14159265f / 180.0f);
    s_aspect = aspect;
    s_camOk = 1;
}

/*
 * The game's sounds while watching at the Diorama (src/game/gevr_sndpath.c; owner,
 * 2026-12-02: the arena was heard from whichever player it last followed, so fights
 * in view across the map were quiet). Returns:
 *   2  the whole arena: heard from the table's middle (pos), by straight lines (the
 *      roofs are cut away), every distance times scale so the view's edge sounds
 *      SPEC_HEAR_REACH away; turned with the camera or the head (fwd, up);
 *   1  following a player: from where they stand (the spectator's body is there,
 *      net_player_sync.c), turned with the camera or the head;
 *   0  their eyes, or not watching: the player's own hearing.
 */
int gevrSpecListener(float pos[3], float fwd[3], float up[3], float *scale) {
    if (!s_was || s_view != GEVR_SPEC_DIORAMA || !s_camOk) return 0;
    for (int i = 0; i < 3; i++) { fwd[i] = s_fwd[i]; up[i] = s_upv[i]; }
    float mid[3];
    if (!s_arena || !vr_mr_diorama_focus(mid)) return 1;
    const float d[3] = { s_cam[0] - mid[0], s_cam[1] - mid[1], s_cam[2] - mid[2] };
    /* half the ground in view across the picture's wider side */
    float reach = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) * s_tanY * (s_aspect > 1.0f ? s_aspect : 1.0f);
    if (!(reach > SPEC_HEAR_REACH)) reach = SPEC_HEAR_REACH;
    for (int i = 0; i < 3; i++) pos[i] = mid[i];
    *scale = SPEC_HEAR_REACH / reach;
    return 2;
}

int gevrSpecProject(const float world[3], float *u, float *v) {
    if (!s_camOk) return 0;
    const float d[3] = { world[0] - s_cam[0], world[1] - s_cam[1], world[2] - s_cam[2] };
    const float z = d[0] * s_fwd[0] + d[1] * s_fwd[1] + d[2] * s_fwd[2];
    if (z < 1.0f) return 0;
    const float x = d[0] * s_right[0] + d[1] * s_right[1] + d[2] * s_right[2];
    const float y = d[0] * s_upv[0] + d[1] * s_upv[1] + d[2] * s_upv[2];
    const float nx = x / (z * s_tanY * s_aspect), ny = y / (z * s_tanY);
    *u = 0.5f + 0.5f * nx;
    *v = 0.5f - 0.5f * ny;
    return nx > -1.2f && nx < 1.2f && ny > -1.2f && ny < 1.2f;
}

/* The body under u, v: the stretch from the feet to the head on the picture,
 * widened to a finger's reach (a far-off body is a few pixels across) */
int gevrSpecPick(float pu, float pv) {
    int best = -1;
    float bestD = 1e9f;
    for (int slot = 0; slot < GEVR_MAX_PLAYERS; slot++) {
        float eye[3], feetY;
        int alive;
        if (!netSpectatorCanWatch(slot) || !gevrSpecPlayerPos(slot, eye, &feetY, &alive)) continue;
        float head[3] = { eye[0], eye[1] + 25.0f, eye[2] }, feet[3] = { eye[0], feetY, eye[2] };
        float hu, hv, fu, fv;
        if (!gevrSpecProject(head, &hu, &hv) || !gevrSpecProject(feet, &fu, &fv)) continue;
        /* the picture's units square: u is stretched by the aspect */
        const float ax = (pu - fu) * s_aspect, ay = pv - fv;
        const float bx = (hu - fu) * s_aspect, by = hv - fv;
        const float len2 = bx * bx + by * by;
        float t = len2 > 1e-8f ? (ax * bx + ay * by) / len2 : 0.0f;
        if (t < 0.0f) t = 0.0f;
        if (t > 1.0f) t = 1.0f;
        const float dx = ax - bx * t, dy = ay - by * t;
        const float dist = sqrtf(dx * dx + dy * dy);
        const float reach = 0.035f + 0.35f * sqrtf(len2);   /* a body's own width, or a finger's */
        if (dist < reach && dist < bestD) { bestD = dist; best = slot; }
    }
    return best;
}

/* a scoreboard row or a name label under the pointer (PC rig, 2026-12-02: the pointer
 * on a name over a head picked no one, the body under it was the only target) */
static int specRowAt(float u, float v) {
    for (int i = 0; i < s_rowCount; i++) {
        if (u >= s_rowRect[i][0] && u <= s_rowRect[i][2] && v >= s_rowRect[i][1] && v <= s_rowRect[i][3]) return s_rowSlot[i];
    }
    /* the labels drawn last are on top */
    for (int i = s_labelCount - 1; i >= 0; i--) {
        if (u >= s_labelRect[i][0] && u <= s_labelRect[i][2] && v >= s_labelRect[i][1] && v <= s_labelRect[i][3]) return s_labelSlot[i];
    }
    return -1;
}

void gevrSpecSetRowRects(int count, const int slots[], const float rects[][4]) {
    if (count > GEVR_SPEC_ROWS) count = GEVR_SPEC_ROWS;
    s_rowCount = count < 0 ? 0 : count;
    for (int i = 0; i < s_rowCount; i++) {
        s_rowSlot[i] = slots[i];
        for (int k = 0; k < 4; k++) s_rowRect[i][k] = rects[i][k];
    }
}

void gevrSpecSetLabelRects(int count, const int slots[], const float rects[][4]) {
    if (count > GEVR_SPEC_ROWS) count = GEVR_SPEC_ROWS;
    s_labelCount = count < 0 ? 0 : count;
    for (int i = 0; i < s_labelCount; i++) {
        s_labelSlot[i] = slots[i];
        for (int k = 0; k < 4; k++) s_labelRect[i][k] = rects[i][k];
    }
}

/* ---- A headset's hands over the table ---- */

extern int gevrVrGripPosePlay(int hand, float pos[3], float quat[4]);   /* vr_input.cpp */
extern int vr_mr_world_to_play(const float worldPos[3], float outPlay[3]);
extern int vr_mr_head_play(float out[3]);
extern int vr_mr_diorama_active(void);
extern int trigger_haptic_vibration_c(int hand, float amplitude, float duration);
extern void gevrNotifyModeChange(const char *text);
extern void vr_mr_spectator_pointer(int hand, int mode, const float from[3], const float to[3]);
extern void vr_mr_spectator_tags_clear(void);
extern void vr_mr_spectator_tag_add(const float at[3], const char *name, const char *stats, int style, int team,
                                    float health, float armour);
extern void vr_mr_spectator_board_hide(void);
extern int vr_mr_spectator_board_rows(void);   /* -1: no board up */
extern void vr_mr_spectator_board_title(const char *title, const char *clock);
extern void vr_mr_spectator_board_floor(const char *floor);
extern void vr_mr_spectator_board_tips(const char *text);
extern int vr_mr_diorama_roof_cut(void);   /* the watch's roofs: 0 off, 1 Dollhouse, 2 View */
extern int VrSwapJoysticks, VrLeftHandedMode;   /* vr_input.cpp: the sticks' hands */
extern int vr_mr_spectator_board_hit(const float from[3], const float dir[3], float at[3], float *t);
extern int vr_mr_spectator_board_hold(int hand, const float from[3], const float dir[3], int grip);
extern void vrSettingsSave(void);
extern void vr_mr_spectator_board_row(const char *name, int kills, int losses, int points, int style, int team,
                                      float health, float armour);
extern void vr_mr_spectator_held(int slot, int hand, float dt);
extern void vr_mr_spectator_hands(int ok, int gripL, int gripR, int claimed, float dt);
extern void gevrMrFigurePanels(void);   /* chr.c: the panels of the figures out of the table */
enum { SPEC_TAG_PLAIN = 0, SPEC_TAG_POINTED = 1, SPEC_TAG_FOLLOWED = 2, SPEC_TAG_OFF_FLOOR = 3, SPEC_TAG_HELD = 4 };   /* vr_mr.h VR_MR_TAG_* */

static int s_vrHover[2] = { -1, -1 };   /* the figure each hand points at or touches */
static int s_vrHeld[2] = { -1, -1 };    /* the figure each hand has hold of */
static int s_vrTrigWas[2], s_vrGripWas[2];
static float s_vrHandAt[2][3];          /* each hand's grip, play space, this frame */

int gevrSpecHandHover(int hand) { return hand >= 0 && hand < 2 ? (s_vrHeld[hand] >= 0 ? s_vrHeld[hand] : s_vrHover[hand]) : -1; }

/* where a grip points: its -Y, the gun barrel's and the menu laser's (bondview2.c
 * gevrGripAxes, vr_openxr.cpp vr_screen_hit). Its -Z is the thumb's side: until
 * 2026-12-02 the spectator pointed with -Z, up out of the fist, so no figure on the
 * table was ever pointed at (owner: "the grab and pluck isn't working"). */
void gevrSpecGripPointing(const float q[4], float f[3]) {
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    f[0] = -2.0f * (x * y - w * z);
    f[1] = -(1.0f - 2.0f * (x * x + z * z));
    f[2] = -2.0f * (y * z + w * x);
}

/* a figure on the table, feet to head, in the play space (metres) */
static int specVrFigure(int slot, float feet[3], float head[3]) {
    float eye[3], feetY;
    int alive;
    if (!netSpectatorCanWatch(slot) || !gevrSpecPlayerPos(slot, eye, &feetY, &alive)) return 0;
    const float f[3] = { eye[0], feetY, eye[2] }, h[3] = { eye[0], eye[1] + 25.0f, eye[2] };
    return vr_mr_world_to_play(f, feet) && vr_mr_world_to_play(h, head);
}

/* the point of the segment a..b nearest the ray p + t*f (t >= 0, f unit length):
 * returns how far the ray passes from it, with that point and t */
static float specRaySegment(const float p[3], const float f[3], const float a[3], const float b[3], float on[3], float *tOut) {
    const float ab[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
    const float pa[3] = { a[0] - p[0], a[1] - p[1], a[2] - p[2] };
    const float abab = ab[0] * ab[0] + ab[1] * ab[1] + ab[2] * ab[2];
    const float abf = ab[0] * f[0] + ab[1] * f[1] + ab[2] * f[2];
    const float paf = pa[0] * f[0] + pa[1] * f[1] + pa[2] * f[2];
    const float paab = pa[0] * ab[0] + pa[1] * ab[1] + pa[2] * ab[2];
    const float den = abab - abf * abf;
    float s = den > 1e-9f ? (abf * paf - paab) / den : 0.0f;
    if (s < 0.0f) s = 0.0f;
    if (s > 1.0f) s = 1.0f;
    for (int i = 0; i < 3; i++) on[i] = a[i] + ab[i] * s;
    float t = (on[0] - p[0]) * f[0] + (on[1] - p[1]) * f[1] + (on[2] - p[2]) * f[2];
    if (t < 0.0f) t = 0.0f;
    *tOut = t;
    const float d[3] = { on[0] - p[0] - f[0] * t, on[1] - p[1] - f[1] * t, on[2] - p[2] - f[2] * t };
    return sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
}

#define SPEC_RAY_REACH 3.0f    /* metres: how far the pointer picks */

/* the figure a hand reaches (-1 none) and where its pointer ends on it: one it
 * touches (its feet-to-head line within a few centimetres of the hand), else the one
 * its pointer passes closest to, within a figure's width and a couple of degrees */
static int specVrReach(const float hp[3], const float f[3], float at[3]) {
    int best = -1;
    float bestScore = 1e9f;
    for (int slot = 0; slot < GEVR_MAX_PLAYERS; slot++) {
        float feet[3], head[3], on[3], t;
        if (!specVrFigure(slot, feet, head)) continue;
        {
            /* the hand on it: the figure's line within a few centimetres of the hand */
            const float ab[3] = { head[0] - feet[0], head[1] - feet[1], head[2] - feet[2] };
            const float abab = ab[0] * ab[0] + ab[1] * ab[1] + ab[2] * ab[2];
            float s = abab > 1e-9f ? ((hp[0] - feet[0]) * ab[0] + (hp[1] - feet[1]) * ab[1] + (hp[2] - feet[2]) * ab[2]) / abab : 0.0f;
            if (s < 0.0f) s = 0.0f;
            if (s > 1.0f) s = 1.0f;
            const float near[3] = { feet[0] + ab[0] * s, feet[1] + ab[1] * s, feet[2] + ab[2] * s };
            const float d[3] = { near[0] - hp[0], near[1] - hp[1], near[2] - hp[2] };
            const float touch = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
            if (touch < 0.05f) {
                if (touch < bestScore) { bestScore = touch; best = slot; for (int i = 0; i < 3; i++) at[i] = near[i]; }
                continue;
            }
        }
        const float miss = specRaySegment(hp, f, feet, head, on, &t);
        if (t <= 0.02f || t > SPEC_RAY_REACH) continue;
        const float reach = 0.015f + 0.035f * t;
        if (miss > reach) continue;
        const float score = 0.05f + miss / reach;
        if (score < bestScore) { bestScore = score; best = slot; for (int i = 0; i < 3; i++) at[i] = on[i]; }
    }
    return best;
}

/* the middle of a figure on the table (where a held one's line ends) */
static int specVrChest(int slot, float out[3]) {
    float feet[3], head[3];
    if (!specVrFigure(slot, feet, head)) return 0;
    for (int i = 0; i < 3; i++) out[i] = 0.5f * (feet[i] + head[i]);
    return 1;
}

static float s_vrGrabFrom[2];   /* how far from the head the hand took hold */
static int s_vrBoardHand = -1;  /* the hand holding the board beside the table */

/* where a ray from the hand meets the arena's floor on the table (the floor the cutaway
 * is taken at); else a point SPEC_RAY_IDLE along it. 1 when it met the floor. */
#define SPEC_RAY_IDLE 1.2f
static int specVrFloorHit(const float from[3], const float f[3], float out[3]) {
    float floorY, w[3] = { 0.0f, 0.0f, 0.0f }, p[3];
    for (int i = 0; i < 3; i++) out[i] = from[i] + f[i] * SPEC_RAY_IDLE;
    if (!gevrSpecArenaFloor(&floorY)) return 0;
    /* the table turns only about the vertical: a level in the world is a level over it */
    w[1] = floorY;
    if (!vr_mr_world_to_play(w, p) || f[1] > -0.02f) return 0;
    const float t = (p[1] - from[1]) / f[1];
    if (t <= 0.0f || t > SPEC_RAY_REACH) return 0;
    for (int i = 0; i < 3; i++) out[i] = from[i] + f[i] * t;
    return 1;
}

/* a player's health and armour, 0..1 (1 full), -1 both unknown: their bars on the
 * labels, the boards and the cards (owner, 2026-12-09: "seems like an important stat
 * about their status (armor too)") */
static void specVitals(int slot, float *health, float *armour) {
    float h = -1.0f, a = -1.0f;
    if (gevrSpecPlayerVitals(slot, &h, &a)) {
        h = h < 0.0f ? 0.0f : h > 1.0f ? 1.0f : h;
        a = a < 0.0f ? 0.0f : a > 1.0f ? 1.0f : a;
    } else {
        h = a = -1.0f;
    }
    *health = h;
    *armour = a;
}

/* a player's stats for their tag: kills, deaths, points */
static void specStatsLine(int slot, char *out, int size) {
    int pts = 0, kills = 0, losses = 0;
    gevrPausePlayerStats(slot, &pts, &kills, &losses);
    snprintf(out, size, "%d K  %d D  %d PTS", kills, losses, pts);
}

/* The names over every figure on the table (owner, 2026-12-02: "its nice seeing the
 * player names all the time", as the browser's; until then only the one pointed at was
 * named). The one pointed at or followed is gold with their kills, deaths and points
 * under it ("show some stats like kills when you hover/select a player"). The clean HUD
 * keeps only the one pointed at. */
/* The player plucked, in the hand that holds them, as any pluck holds a figure (vr_mr.cpp's
 * hand slot: the game's ragdoll by the collar, gevr_house_figures.c), their panel the shared
 * one over them (chr.c gevrMrFigurePanels) with every figure out of the table's; let go, put
 * down as any figure is. The one on the table plays on. Pulled to the face, their eyes. */
static void specVrHeld(int ok, float dt) {
    int hand = -1;
    float eye[3], feetY;
    int alive = 0;
    for (int h = 0; h < 2 && hand < 0; h++) if (s_vrHeld[h] >= 0) hand = h;
    if (!ok || hand < 0 || !gevrSpecPlayerPos(s_vrHeld[hand], eye, &feetY, &alive) || !alive)
        vr_mr_spectator_held(-1, -1, dt);
    else
        vr_mr_spectator_held(s_vrHeld[hand], hand, dt);
    gevrMrFigurePanels();
}

static void specVrTags(int ok, float dt) {
    vr_mr_spectator_tags_clear();
    vr_mr_spectator_board_hide();
    specVrHeld(ok, dt);
    if (!ok) return;
    const int pointed = gevrSpecVrPointed();
    /* the standings on their board beside the table (vr_mr.cpp), the browser's
     * scoreboard: every player, best first, kills, deaths and points */
    if (!VrMrSpectatorCleanHud) {
        GevrSpecHud hud;
        gevrSpecHudGet(&hud);
        vr_mr_spectator_board_title(hud.stage, hud.clock);
        /* the floor the arena is cut at, and the key for the next (owner, 2026-12-09: "how
         * do you switch the floor... there doesn't seem to be a way"; the right stick's
         * short click did it, told nowhere in the headset) */
        vr_mr_spectator_board_floor(hud.floor);
        /* and the view's controls under it, the one HUD of the table (owner, 2026-12-10: "the
         * grey with yellow accent should be the standard and the green text hud should be
         * moved into it"); the floor and its click are said once, on the floor's line */
        char tips[512];
        gevrSpecVrTipsText(tips, sizeof(tips));
        vr_mr_spectator_board_tips(tips);
        for (int i = 0; i < hud.rows; i++) {
            const GevrSpecRow *r = &hud.row[i];
            vr_mr_spectator_board_row(r->name, r->kills, r->losses, r->points,
                                      r->slot == pointed ? SPEC_TAG_POINTED : r->followed ? SPEC_TAG_FOLLOWED : SPEC_TAG_PLAIN,
                                      r->team == NET_TEAM_RED ? 0 : r->team == NET_TEAM_BLUE ? 1 : -1,
                                      r->health, r->armour);
        }
    }
    const int followed = s_arena ? -1 : netSpectatorFollowing();
    for (int slot = 0; slot < GEVR_MAX_PLAYERS; slot++) {
        float feet[3], top[3], eye[3], feetY;
        int alive = 0;
        if (!gevrSpecPlayerPos(slot, eye, &feetY, &alive) || !alive || !specVrFigure(slot, feet, top)) continue;
        const int above = specAboveCut(feetY);
        const int style = slot == pointed ? SPEC_TAG_POINTED : slot == followed ? SPEC_TAG_FOLLOWED
                        : above ? SPEC_TAG_OFF_FLOOR : SPEC_TAG_PLAIN;
        if (VrMrSpectatorCleanHud && style != SPEC_TAG_POINTED) continue;
        const char *slotName = netGetSlotName(slot);
        char name[32];
        /* on a floor over the cut: "^" before the name (their body is cut away) */
        snprintf(name, sizeof(name), "%s%s", above ? "^ " : "", slotName ? slotName : "Player");
        char stats[28] = "";
        if (style != SPEC_TAG_PLAIN) specStatsLine(slot, stats, sizeof(stats));
        const int team = netGetActiveSlotTeam(slot);
        float vh, va;   /* every tag: their health and armour bars */
        specVitals(slot, &vh, &va);
        top[1] += 0.02f;
        vr_mr_spectator_tag_add(top, name, stats, style,
                                team == NET_TEAM_RED ? 0 : team == NET_TEAM_BLUE ? 1 : -1, vh, va);
    }
}

static void specVrNote(const char *what, int slot) {
    char note[48];
    const char *name = slot >= 0 ? netGetSlotName(slot) : NULL;
    snprintf(note, sizeof(note), "%s %s", what, name ? name : "player");
    gevrNotifyModeChange(note);
}

/*
 * A headset's spectator at the table (owner, 2026-12-02: "there should be a way to
 * laser point like i can with mouse on web version to click on players... the same
 * pluck mechanic but with a trigger pull to get stats or follow... then grab
 * mechanic to jump to their view"). Each hand points like a mouse: a gold line to the
 * figure it points at (or touches), none at no one. The trigger follows that player
 * (the HUD shows their card); off the players it backs out to the whole arena, and
 * there frames the arena afresh. The grip plucks the figure: pulled toward the face
 * (a hand's length nearer, or up to it) the view goes into that player's eyes.
 */
void gevrSpecVrHands(int trigL, int trigR, int gripL, int gripR) {
    const int trig[2] = { trigL, trigR }, grip[2] = { gripL, gripR };
    static u64 lastUs;
    const u64 now = sysGetMicroseconds();
    float dt = lastUs ? (float)(now - lastUs) * 1e-6f : 1.0f / 60.0f;
    float head[3];
    const int ok = specLive() && s_view == GEVR_SPEC_DIORAMA && vr_mr_diorama_active() && vr_mr_head_play(head);
    lastUs = now;
    if (dt > 0.1f) dt = 0.1f;
    for (int h = 0; h < 2; h++) {
        float hp[3], hq[4], f[3] = { 0.0f, 0.0f, -1.0f }, at[3] = { 0.0f, 0.0f, 0.0f };
        const int hand = ok && gevrVrGripPosePlay(h, hp, hq);
        const int was = s_vrHover[h];
        if (hand) {
            gevrSpecGripPointing(hq, f);
            for (int i = 0; i < 3; i++) s_vrHandAt[h][i] = hp[i];
        }
        s_vrHover[h] = hand ? specVrReach(hp, f, at) : -1;
        /* the board beside the table (owner, 2026-12-10: "you should also be able to grab with
         * a grip and move the hud panel around maybe since it could hinder users view of map at
         * times"): pointed at, it is in front of any figure further along; a grip on it holds
         * it on the pointer (vr_mr.cpp vr_mr_spectator_board_hold) and plucks no one, and
         * while it is held both grips are not the table's (input.c). Let go, it stays. */
        float boardAt[3], boardT = 0.0f;
        int onBoard = hand && s_vrHeld[h] < 0 && vr_mr_spectator_board_hit(hp, f, boardAt, &boardT);
        if (onBoard && s_vrHover[h] >= 0) {
            const float d[3] = { at[0] - hp[0], at[1] - hp[1], at[2] - hp[2] };
            if (sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) < boardT) onBoard = 0;   /* the figure is nearer */
        }
        if (onBoard) s_vrHover[h] = -1;
        {
            const int press = grip[h] && !s_vrGripWas[h] && !(gripL && gripR);
            const int had = s_vrBoardHand == h;
            if (had || (press && onBoard)) {
                const int holds = hand ? vr_mr_spectator_board_hold(h, hp, f, grip[h]) : vr_mr_spectator_board_hold(h, NULL, NULL, 0);
                s_vrBoardHand = holds ? h : -1;
                if (holds && !had) trigger_haptic_vibration_c(h, 0.35f, 0.04f);
                if (had && !holds) vrSettingsSave();   /* where it was let go, kept */
            }
        }
        if (s_vrBoardHand == h) {
            s_vrHover[h] = -1;
            onBoard = vr_mr_spectator_board_hit(hp, f, boardAt, &boardT);
        }
        if (s_vrHover[h] >= 0 && s_vrHover[h] != was && s_vrHeld[h] < 0) trigger_haptic_vibration_c(h, 0.12f, 0.02f);
        if (s_vrBoardHand == h) {
            /* it has the board: no figure, no trigger, its pointer on the board */
        } else if (!hand) {
            s_vrHeld[h] = -1;
        } else if (gripL && gripR && s_vrHeld[0] < 0 && s_vrHeld[1] < 0) {
            /* both grips, no player held: the table itself moves (input.c). A player held stays
             * held, as a player's pluck does (vr_mr_pluck_input: "a figure in each hand is two
             * plucks"), never dropped as a stray toy by the other grip */
        } else if (grip[h] && !s_vrGripWas[h] && s_vrHover[h] >= 0 && s_vrHeld[1 - h] < 0) {   /* one pluck at a time */
            const float d[3] = { hp[0] - head[0], hp[1] - head[1], hp[2] - head[2] };
            s_vrHeld[h] = s_vrHover[h];
            s_vrGrabFrom[h] = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
            trigger_haptic_vibration_c(h, 0.45f, 0.05f);
        } else if (!grip[h]) {
            s_vrHeld[h] = -1;
        }
        if (s_vrHeld[h] >= 0) {
            const float d[3] = { hp[0] - head[0], hp[1] - head[1], hp[2] - head[2] };
            const float dist = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
            if (dist < 0.30f || s_vrGrabFrom[h] - dist > 0.15f) {
                const int slot = s_vrHeld[h];
                s_vrHeld[0] = s_vrHeld[1] = -1;
                s_vrGripWas[h] = grip[h];
                trigger_haptic_vibration_c(h, 0.8f, 0.12f);
                vr_mr_spectator_pointer(0, 0, NULL, NULL);
                vr_mr_spectator_pointer(1, 0, NULL, NULL);
                vr_mr_spectator_tags_clear();
                vr_mr_spectator_held(-1, -1, 0.0f);
                vr_mr_spectator_hands(0, 0, 0, 0, dt);
                gevrSpecJumpIn(slot);
                specVrNote("Watching", slot);
                return;
            }
        }
        if (ok && trig[h] && !s_vrTrigWas[h] && s_vrHeld[h] < 0 && !onBoard && s_vrBoardHand != h) {
            const int pointed = s_vrHover[h];
            if (pointed < 0 && s_arena) {
                /* the arena already: framed afresh, as it was at the start */
                s_userFramed = s_userZoomed = 0;
                s_floorPicked = 0;
                gevrNotifyModeChange("Whole arena");
            } else {
                gevrSpecFocus(pointed);
                if (pointed >= 0) specVrNote("Following", pointed);
                else gevrNotifyModeChange("Whole arena");
            }
            trigger_haptic_vibration_c(h, 0.25f, 0.03f);
        }
        s_vrTrigWas[h] = trig[h];
        s_vrGripWas[h] = grip[h];
        /* the pointer drawn (vr_mr.cpp), from the hand's tip: gold to a figure, from
         * either hand; pointing at no one, a faint laser from the active hand alone (the
         * menu laser's, the controller pressed last) to the arena's floor, a dot where it
         * lands (owner, 2026-12-02: lines out of both hands all the time were too much,
         * but "we need a pointer laser on whatever is the active pointing controller...
         * it was hard to aim at players") */
        {
            const float tip[3] = { hp[0] + f[0] * 0.03f, hp[1] + f[1] * 0.03f, hp[2] + f[2] * 0.03f };
            float end[3];
            int mode = 0;
            if (hand && s_vrHeld[h] >= 0 && specVrChest(s_vrHeld[h], end)) {
                mode = 3;
            } else if (hand && onBoard) {
                mode = 1;   /* the laser to where it meets the board */
                for (int i = 0; i < 3; i++) end[i] = boardAt[i];
            } else if (hand && s_vrHover[h] >= 0) {
                mode = 2;
                for (int i = 0; i < 3; i++) end[i] = at[i];
            } else if (hand && h == gevrVrPointerHand()) {
                mode = specVrFloorHit(tip, f, end) ? 4 : 1;
            }
            if (mode) vr_mr_spectator_pointer(h, mode, tip, end);
            else vr_mr_spectator_pointer(h, 0, NULL, NULL);
        }
    }
    /* what any hand does with a figure (vr_mr.cpp: one on its palm, a toy caught, its speed for
     * a let-go), before the player held is put down or held on (specVrHeld) */
    vr_mr_spectator_hands(ok, gripL, gripR,
                          (s_vrHeld[0] >= 0 || s_vrBoardHand == 0 ? 1 : 0) | (s_vrHeld[1] >= 0 || s_vrBoardHand == 1 ? 2 : 0), dt);
    specVrTags(ok, dt);
}

/* the figure either hand holds or points at (the headset's HUD names it), -1 */
int gevrSpecVrPointed(void) {
    for (int h = 0; h < 2; h++) if (s_vrHeld[h] >= 0) return s_vrHeld[h];
    for (int h = 1; h >= 0; h--) if (s_vrHover[h] >= 0) return s_vrHover[h];
    return -1;
}

/* a headset's sticks at the table moved the view: the arena stays where they put it */
void gevrSpecVrMoved(int panned, int zoomed) {
    if (panned) s_userFramed = 1;
    if (zoomed) s_userZoomed = 1;
}

/* a device's name on the card (NET_PLATFORM_*), "" if none */
const char *gevrSpecPlatformName(int p) {
    switch (p) {
        case 1: return "Quest";
        case 2: return "PC";
        case 3: return "Android";
        case 4: return "iPhone / iPad";
        case 5: return "Server";
        case 6: return "Apple TV";
        case 7: return "Vision Pro";
        case 8: return "Steam Frame";
        case 9: return "Browser";
        default: return "";
    }
}

/* a player's card as lines for a headset's HUD panel (bondview2.c): their place,
 * points, kills and deaths, device and ping, as the flat overlay's card */
int gevrSpecCardText(int slot, char *out, int size) {
    GevrSpecHud hud;
    if (!out || size <= 0) return 0;
    out[0] = '\0';
    gevrSpecHudGet(&hud);
    for (int i = 0; i < hud.rows; i++) {
        const GevrSpecRow *r = &hud.row[i];
        if (r->slot != slot) continue;
        const char *plat = gevrSpecPlatformName(r->platform);
        char dev[40];
        if (r->ping >= 0) snprintf(dev, sizeof(dev), "%s%s%d MS", plat, plat[0] ? "  " : "", r->ping);
        else snprintf(dev, sizeof(dev), "%s", plat);
        char vit[40] = "";
        if (r->health >= 0.0f)
            snprintf(vit, sizeof(vit), "\nHEALTH %d  ARMOR %d", (int)(r->health * 100.0f + 0.5f), (int)(r->armour * 100.0f + 0.5f));
        snprintf(out, size, "#%d OF %d  %d PTS%s\n%d KILLS  %d DEATHS%s%s%s", i + 1, hud.rows, r->points,
                 r->alive ? "" : "  DOWN", r->kills, r->losses, vit, dev[0] ? "\n" : "", dev);
        for (char *c = out; *c; c++) if (*c >= 'a' && *c <= 'z') *c = (char)(*c - 'a' + 'A');   /* the HUD font's capitals */
        return 1;
    }
    return 0;
}

/* A headset's controls at the table, as lines (the board's, vr_mr.cpp; bondview2.c's HUD
 * label while no board is up): the whole arena's, or the player followed's card and
 * theirs. Never the floor or its stick click: the board's floor line says both (owner,
 * 2026-12-10: "redundant r-stick and floor x of x tips"). */
/* both grips at the table (input.c, vr_mr.cpp vr_mr_grab and vr_mr_grab_roof_height): the
 * hands move, raise and twist it, spread or pinch zoom it; with them the sticks size it and
 * cut its roofs, A steps the roofs' view and B resets (owner, 2026-12-10: "the tips in hud
 * don't mention that you can two grip and resize and change height and view types").
 * The table size is hand 1's stick, the roofs hand 0's, each on the hand its click goes with. */
static void specVrGripTips(char *out, int size) {
    const char *sizeStick = (VrSwapJoysticks != 0) == (VrLeftHandedMode != 0) ? "R" : "L";
    const char *roofStick = sizeStick[0] == 'R' ? "L" : "R";
    const int roofs = vr_mr_diorama_roof_cut();
    char roofLine[40] = "";
    if (roofs == 1) snprintf(roofLine, sizeof(roofLine), "  %s-STICK: ROOF HEIGHT\n", roofStick);
    else if (roofs == 2) snprintf(roofLine, sizeof(roofLine), "  %s-STICK: VIEW CUT SIZE\n", roofStick);
    snprintf(out, size, "BOTH GRIPS: MOVE, RAISE, TWIST TO TURN\n  SPREAD/PINCH: ZOOM  %s-STICK: SIZE\n%s  A: ROOFS (%s)  B: RESET",
             sizeStick, roofLine, roofs == 1 ? "DOLLHOUSE" : roofs == 2 ? "VIEW" : "OFF");
}

/* onBoard 0: bondview2.c's HUD label while no board is up: no board to move, and the floor
 * and its click said here, as the board's floor line would (code review 2026-12-10) */
int gevrSpecVrTipsTextFor(char *out, int size, int onBoard) {
    if (!out || size <= 0) return 0;
    out[0] = '\0';
    char grips[200];
    specVrGripTips(grips, sizeof(grips));
    const int following = netSpectatorFollowing();
    const char *followed = netGetSlotName(following);
    if (s_arena || !followed) {
        /* out of the round: why, not the menu's PLAY. Horde switches at once (net_core.c
         * netHordeMaySwitch): its PLAY NOW; one that went to watch in a wave plays again at
         * the wave's end (netHordeHeldOut) */
        const char *outWhy = gevrSlotOutText();
        const int held = netHordeHeldOut(netGetLocalSlot());
        const char *join = outWhy ? outWhy : !gevrLocalIsPermanentSpectator() ? "YOU PLAY NEXT ROUND"   /* late for the round */
            : netSlotReady(netGetLocalSlot()) ? (held ? "BACK AT THE WAVE'S END" : netHordeActive() ? "JOINING IN" : "PLAYING THE NEXT ROUND")
            : held ? "MENU: PLAY AT THE WAVE'S END" : netHordeActive() ? "MENU: PLAY NOW" : "MENU: PLAY NEXT ROUND";
        snprintf(out, size, "THE WHOLE ARENA\nPOINT + TRIGGER: FOLLOW\nPOINT + GRIP, PULL: EYES\nA/B: PLAYERS  X: EYES  Y: HUD\n%s\n"
                 "%s%s", grips, onBoard ? "POINT AT THIS BOARD + GRIP: MOVE IT\n" : "", join);
    } else {
        /* their card, as a flat screen's (owner, 2026-12-02: the trigger "to get stats or follow") */
        char card[160];
        gevrSpecCardText(following, card, sizeof(card));
        snprintf(out, size, "FOLLOWING %s\n%s%sGRIP + PULL, X: EYES\nA/B: PLAYERS  STICK: ARENA\n%s%s",
                 followed, card, card[0] ? "\n" : "", grips, onBoard ? "\nPOINT AT THIS BOARD + GRIP: MOVE IT" : "");
    }
    {
        char floor[24];
        const size_t len = strlen(out);
        if (!onBoard && gevrSpecFloorText(floor, sizeof(floor)) && len + 1 < (size_t)size)
            snprintf(out + len, size - len, "\n%s   %s-STICK CLICK: NEXT", floor,
                     (VrSwapJoysticks != 0) == (VrLeftHandedMode != 0) ? "R" : "L");
    }
    for (char *c = out; *c; c++) if (*c >= 'a' && *c <= 'z') *c = (char)(*c - 'a' + 'A');   /* the HUD font's capitals */
    return 1;
}
int gevrSpecVrTipsText(char *out, int size) { return gevrSpecVrTipsTextFor(out, size, 1); }

/* ---- A flat screen's keys, mouse and pad ---- */

#define SPEC_PRESSED(in, ck) (((in)->pressed >> ((ck) - CK_SPEC_SELECT)) & 1u)

static void specFlatInput(float dt) {
    GevrSpecInput in;
    inputSpecRead(&in);
    const int pad = inputLastDevice() == INPUT_DEVICE_PAD;
    if (gevrNativePauseOpen()) { s_hover = -1; s_rightWas = 0; return; }
    if (SPEC_PRESSED(&in, CK_SPEC_HUD)) gevrSpecToggleCleanHud();

    if (s_view == GEVR_SPEC_DIORAMA) {
        s_hover = -1;
        if (!pad && in.pointer) {
            s_hover = specRowAt(in.u, in.v);
            if (s_hover < 0) s_hover = gevrSpecPick(in.u, in.v);
        }
        /* the right button: dragged, it orbits and tilts; clicked, it steps back (a
         * press that already left a player's eyes is done) */
        if (!in.mouseR) s_rightConsumed = 0;
        if (in.mouseR && s_rightConsumed) {
            s_rightWas = 1;
            s_rightDrag = 1000;
        } else if (in.mouseR) {
            s_rightDrag += (in.mouseDX < 0 ? -in.mouseDX : in.mouseDX) + (in.mouseDY < 0 ? -in.mouseDY : in.mouseDY);
            if (s_rightWas) {
                vr_mr_diorama_orbit((float)in.mouseDX * 0.0065f);
                s_pitch += (float)in.mouseDY * 0.0045f;
            }
        } else if (s_rightWas) {
            if (s_rightDrag < 6) gevrSpecBack();
            s_rightDrag = 0;
        }
        if (!in.mouseR) s_rightDrag = 0;
        s_rightWas = in.mouseR;
        /* the middle button drags the arena about, as the walk keys and left stick do */
        float panX = in.pan[0], panY = in.pan[1];
        if (in.mouseM && (in.mouseDX || in.mouseDY)) {
            panX -= (float)in.mouseDX * 0.12f;
            panY += (float)in.mouseDY * 0.12f;
        }
        if (panX != 0.0f || panY != 0.0f) {
            if (!s_arena) {   /* moving off the player: the arena again, from where they are */
                s_arena = 1;
                s_distGoal = s_dist;
                s_userZoomed = 1;
            }
            s_userFramed = 1;
            vr_mr_diorama_spectator_input(panX, panY, 0.0f, 0.0f, dt);
        }
        if (in.orbit[0] != 0.0f) vr_mr_diorama_orbit(in.orbit[0] * 1.9f * dt);
        if (in.orbit[1] != 0.0f) s_pitch -= in.orbit[1] * 1.2f * dt;
        if (s_pitch < SPEC_PITCH_MIN) s_pitch = SPEC_PITCH_MIN;
        if (s_pitch > SPEC_PITCH_MAX) s_pitch = SPEC_PITCH_MAX;
        if (in.wheel) s_distGoal *= in.wheel > 0 ? 0.85f : 1.0f / 0.85f;
        if (in.zoom != 0.0f) s_distGoal *= expf(-in.zoom * 1.3f * dt);
        if ((in.wheel || in.zoom != 0.0f) && s_arena) s_userZoomed = 1;
        if (s_distGoal < SPEC_DIST_MIN) s_distGoal = SPEC_DIST_MIN;
        if (s_distGoal > SPEC_DIST_MAX) s_distGoal = SPEC_DIST_MAX;

        if (SPEC_PRESSED(&in, CK_SPEC_SELECT)) {
            if (pad) {
                /* a pad has no pointer: the shoulders pick, A watches the one picked */
                if (s_arena) gevrSpecStep(0);
                else gevrSpecJumpIn(-1);
            } else if (s_hover >= 0) {
                if (!s_arena && netSpectatorFollowing() == s_hover) gevrSpecJumpIn(s_hover);
                else gevrSpecFocus(s_hover);
            } else if (in.pointer) {
                gevrSpecFocus(-1);   /* clicked off every player: the arena */
            }
        }
        if (SPEC_PRESSED(&in, CK_SPEC_VIEW)) gevrSpecJumpIn(s_arena && s_hover >= 0 ? s_hover : -1);
        if (SPEC_PRESSED(&in, CK_SPEC_FLOOR)) gevrSpecFloorNext();
        if (SPEC_PRESSED(&in, CK_SPEC_NEXT)) gevrSpecStep(1);
        if (SPEC_PRESSED(&in, CK_SPEC_PREV)) gevrSpecStep(-1);
        if (SPEC_PRESSED(&in, CK_SPEC_BACK)) gevrSpecBack();
    } else {
        s_hover = -1;
        /* in a player's eyes: a click or the next key steps on, a right click or back
         * returns to the table */
        if (SPEC_PRESSED(&in, CK_SPEC_NEXT) || SPEC_PRESSED(&in, CK_SPEC_SELECT)) gevrSpecStep(1);
        if (SPEC_PRESSED(&in, CK_SPEC_PREV)) gevrSpecStep(-1);
        s_rightDrag = 0;
        if (SPEC_PRESSED(&in, CK_SPEC_BACK) || SPEC_PRESSED(&in, CK_SPEC_VIEW) || (in.mouseR && !s_rightWas)) {
            /* the press did its step: its release over the table is not another */
            if (in.mouseR) { s_rightConsumed = 1; s_rightDrag = 1000; }
            gevrSpecBack();
        }
        s_rightWas = in.mouseR;
    }
}

/* ---- Each frame ---- */

/* the floor the Diorama is cut at: the player followed's own (0, the game's), or in
 * the arena the one most players stand on */
int gevrSpecArenaFloor(float *y) {
    if (!s_was || !s_arena) return 0;
    if (s_floorPicked) { *y = s_floorPick; return 1; }
    if (!s_floorValid) return 0;
    *y = s_floor;
    return 1;
}

/* the floor the Diorama is cut at now: the arena's, or the player followed's feet */
static int specCutFloor(float *y) {
    if (gevrSpecArenaFloor(y)) return 1;
    float eye[3];
    int alive;
    const int following = netSpectatorFollowing();
    return !s_arena && following >= 0 && gevrSpecPlayerPos(following, eye, y, &alive);
}

/* which of the floors seen that is (1 the lowest), 0 none near it */
static int specFloorIndex(float y) {
    for (int i = 0; i < s_floorCount; i++) if (fabsf(s_floors[i] - y) < SPEC_STOREY * 0.66f) return i + 1;
    return 0;
}

/* "FLOOR 2 OF 3" for the HUD, "" while one floor is all there is */
int gevrSpecFloorText(char *out, int size) {
    float y;
    if (!out || size <= 0) return 0;
    out[0] = '\0';
    if (s_floorCount < 2 || !specCutFloor(&y)) return 0;
    const int at = specFloorIndex(y);
    if (at <= 0) return 0;
    snprintf(out, size, "FLOOR %d OF %d", at, s_floorCount);
    return 1;
}

static void specNoteFloor(float y) {
    int i;
    for (i = 0; i < s_floorCount; i++) if (fabsf(s_floors[i] - y) < SPEC_STOREY) return;
    if (s_floorCount >= SPEC_FLOORS) return;
    for (i = s_floorCount; i > 0 && s_floors[i - 1] > y; i--) s_floors[i] = s_floors[i - 1];
    s_floors[i] = y;
    s_floorCount++;
}

static void specTrackFloors(void) {
    const int stage = bossGetStageNum();
    const u64 now = sysGetMicroseconds();
    if (stage != s_floorsStage) { s_floorsStage = stage; s_floorCount = 0; s_floorPicked = 0; s_floorsHouse = 0; }
    /* a house round's floors are the scan's, known before anyone stands on them (owner,
     * 2026-12-09: the PC spectator's Diorama of the owner's two-floor house said one floor) */
    if (!s_floorsHouse) {
        float ys[SPEC_FLOORS];
        const int n = gevrHouseRoundFloorsWorld(ys, SPEC_FLOORS);
        for (int i = 0; i < n; i++) specNoteFloor(ys[i]);
        s_floorsHouse = n > 0;
        if (n > 0) sysLogPrintf(LOG_NOTE, "spectator: the house's %d floors, before anyone stands on them", n);
    }
    for (int slot = 0; slot < GEVR_MAX_PLAYERS; slot++) {
        float eye[3], feetY;
        int alive;
        if (!netSpectatorCanWatch(slot) || !gevrSpecPlayerPos(slot, eye, &feetY, &alive) || !alive) { s_standUs[slot] = 0; continue; }
        if (!s_standUs[slot] || fabsf(feetY - s_standY[slot]) > 40.0f) { s_standY[slot] = feetY; s_standUs[slot] = now; continue; }
        if (now - s_standUs[slot] > 1500000ull) specNoteFloor(s_standY[slot]);
    }
}

/* the next floor up from the one cut at, past the top the lowest: the whole arena cut
 * there (a player followed is left for it) */
void gevrSpecFloorNext(void) {
    float base;
    if (!s_was || s_view != GEVR_SPEC_DIORAMA) return;
    char note[32];
    if (s_floorCount < 2) {
        snprintf(note, sizeof(note), "One floor");
    } else {
        if (!specCutFloor(&base)) base = s_floors[0] - SPEC_STOREY;
        /* the one after the floor the HUD names (specFloorIndex: the cut height is the
         * arena's settled one, not a floor's own, and two floors a little over a storey
         * apart put the next inside a margin over it: Bunker II stepped 1, 3, 1) */
        const int at = specFloorIndex(base);
        int next = at > 0 ? at % s_floorCount : 0;
        if (at <= 0)
            for (int i = 0; i < s_floorCount; i++) if (s_floors[i] > base) { next = i; break; }
        s_floorPicked = 1;
        s_floorPick = s_floors[next];
        if (!s_arena) gevrSpecFocus(-1);
        snprintf(note, sizeof(note), "Floor %d of %d", next + 1, s_floorCount);
    }
    /* a headset's board says the floor (its floor line): a toast of it too was the floor said
     * twice (owner, 2026-12-10); with the board off (the clean HUD, or none up) or one floor,
     * the toast */
    if (specHeadset()) {
        if (s_floorCount < 2 || VrMrSpectatorCleanHud || vr_mr_spectator_board_rows() < 0) gevrNotifyModeChange(note);
    } else {
        specToast(note);
    }
}

/* a player standing a storey or more over the floor cut at: their body is cut away
 * with the roofs, so their name says they are above */
static int specAboveCut(float feetY) {
    float cut;
    return specCutFloor(&cut) && feetY > cut + SPEC_STOREY;
}

static void specTrackFloor(float dt) {
    float floors[GEVR_MAX_PLAYERS];
    int n = 0;
    for (int slot = 0; slot < GEVR_MAX_PLAYERS; slot++) {
        float eye[3], feetY;
        int alive;
        if (!netSpectatorCanWatch(slot) || !gevrSpecPlayerPos(slot, eye, &feetY, &alive) || !alive) continue;
        floors[n++] = feetY;
    }
    if (n == 0) return;
    /* the floor with the most players within a storey of it; the lower on a tie */
    float best = floors[0];
    int bestCount = 0;
    for (int i = 0; i < n; i++) {
        int c = 0;
        for (int j = 0; j < n; j++) if (fabsf(floors[j] - floors[i]) < 150.0f) c++;
        if (c > bestCount || (c == bestCount && floors[i] < best)) { best = floors[i]; bestCount = c; }
    }
    const u64 now = sysGetMicroseconds();
    if (!s_floorValid) {
        s_floor = s_floorCandidate = best;
        s_floorCandidateUs = now;
        s_floorValid = 1;
        return;
    }
    if (fabsf(best - s_floorCandidate) > 150.0f) {
        s_floorCandidate = best;
        s_floorCandidateUs = now;
    }
    if (fabsf(s_floorCandidate - s_floor) > 1.0f && now - s_floorCandidateUs > 2000000ull) {
        const float k = 1.0f - expf(-dt * 6.0f);
        s_floor += (s_floorCandidate - s_floor) * k;
    }
}

/* the ground the players have covered this stage (a flat screen's arena framing):
 * grows as they go, never shrinks, at least a few rooms across */
static void specTrackPlayers(void) {
    const int stage = bossGetStageNum();
    if (stage != s_boxStage) { s_boxStage = stage; s_boxValid = 0; }
    for (int slot = 0; slot < GEVR_MAX_PLAYERS; slot++) {
        float eye[3], feetY;
        int alive;
        if (!netSpectatorCanWatch(slot) || !gevrSpecPlayerPos(slot, eye, &feetY, &alive) || !alive) continue;
        if (!s_boxValid) {
            s_boxMin[0] = s_boxMax[0] = eye[0];
            s_boxMin[1] = s_boxMax[1] = eye[2];
            s_boxValid = 1;
            continue;
        }
        if (eye[0] < s_boxMin[0]) s_boxMin[0] = eye[0];
        if (eye[0] > s_boxMax[0]) s_boxMax[0] = eye[0];
        if (eye[2] < s_boxMin[1]) s_boxMin[1] = eye[2];
        if (eye[2] > s_boxMax[1]) s_boxMax[1] = eye[2];
    }
    if (s_boxValid) {
        for (int a = 0; a < 2; a++) {
            const float c = 0.5f * (s_boxMin[a] + s_boxMax[a]);
            if (s_boxMax[a] - s_boxMin[a] < 2400.0f) { s_boxMin[a] = c - 1200.0f; s_boxMax[a] = c + 1200.0f; }
        }
    }
}

/* each player's health and armour as the watch sees them, logged on a change (the
 * tests: test_spectator_vitals.py): percent, health * 1000 + armour, -1 not yet */
static int s_vitLogged[GEVR_MAX_PLAYERS];
static void specLogVitals(int reset) {
    for (int slot = 0; slot < GEVR_MAX_PLAYERS; slot++) {
        float h, a;
        if (reset || !netSlotOccupied(slot) || netSlotIsSpectator(slot)) { s_vitLogged[slot] = -1; continue; }
        specVitals(slot, &h, &a);
        if (h < 0.0f) continue;
        const int hp = (int)(h * 100.0f + 0.5f), ap = (int)(a * 100.0f + 0.5f);
        if (hp * 1000 + ap == s_vitLogged[slot]) continue;
        s_vitLogged[slot] = hp * 1000 + ap;
        sysLogPrintf(LOG_NOTE, "spectator: slot %d health %d armour %d", slot, hp, ap);
    }
}

/* a late joiner waiting for the next round on a flat screen: the next and previous
 * players with the spectator's keys and pad (a headset's A and B: net_player_sync.c) */
extern int gevrSpectating(void);
static void specWaitingInput(void) {
    GevrSpecInput in;
    if (g_gevrStereo || gevrNativePauseOpen() || !netIsActive() || specLive() || !gevrSpectating()) return;
    inputSpecRead(&in);
    if (SPEC_PRESSED(&in, CK_SPEC_NEXT) || SPEC_PRESSED(&in, CK_SPEC_SELECT)) netSpectatorStep(1);
    if (SPEC_PRESSED(&in, CK_SPEC_PREV)) netSpectatorStep(-1);
}

/* the waiting spectator's label (bondview2.c): the device in hand's keys */
void gevrSpecWaitingKeys(char *out, int size) {
    snprintf(out, size, "%s:NEXT  %s:PREV", inputPromptName(CK_SPEC_NEXT), inputPromptName(CK_SPEC_PREV));
    for (char *c = out; *c; c++) if (*c >= 'a' && *c <= 'z') *c = (char)(*c - 'a' + 'A');   /* the HUD font's capitals */
}

void gevrSpecFrame(void) {
    const u64 now = sysGetMicroseconds();
    float dt = s_lastUs ? (float)(now - s_lastUs) * 1e-6f : 1.0f / 60.0f;
    if (dt > 0.1f) dt = 0.1f;
    s_lastUs = now;
    specWaitingInput();
    if (!specLive()) {
        if (s_was) {
            s_was = 0;
            s_hover = -1;
            s_rowCount = 0;
            s_labelCount = 0;
            s_camOk = 0;
            vr_mr_spectator_diorama(0, 0);
            vr_mr_spectator_eyes(0);
            vr_mr_spectator_session(0);
            sysLogPrintf(LOG_NOTE, "spectator: left the match");
        }
        return;
    }
    if (!s_was) {
        /* everyone starts at the Diorama, the whole arena in view */
        s_was = 1;
        s_view = GEVR_SPEC_DIORAMA;
        s_arena = 1;
        s_pitch = SPEC_PITCH;
        s_dist = s_distGoal = SPEC_DIST_ARENA;
        s_hover = -1;
        s_rightWas = s_rightDrag = 0;
        s_userFramed = s_userZoomed = 0;
        s_boxValid = 0;
        s_vrScaleGoal = 0.0f;
        s_floorValid = 0;
        s_floorPicked = 0;
        s_floorCount = 0;
        s_floorsStage = -1;
        s_rightConsumed = 0;
        /* the HUD's messages from play go with it: a pickup line stood over the Diorama for
         * good once a Horde defeat stopped the game's clock (owner, 2026-12-10: "ghost left
         * over ammo collected message"); what the watch posts from now on stays */
        gevrHudMessagesClear();
        specLogVitals(1);
        vr_mr_spectator_session(1);   /* its own table size, roofs and placement */
        const char *out = gevrSlotOutText();
        if (out) {
            /* the reason, a moment on the screen; and who it may watch, and see */
            char text[48], shown[40] = "", hidden[40] = "";
            snprintf(text, sizeof(text), "Out: %s", out);
            for (char *c = text + 6; *c; c++) if (*c >= 'A' && *c <= 'Z') *c = (char)(*c - 'A' + 'a');
            specToast(text);
            for (int slot = 0; slot < GEVR_MAX_PLAYERS; slot++) {
                if (!netSlotOccupied(slot) || netSlotIsSpectator(slot)) continue;
                char *list = netSpectatorHides(slot) ? hidden : shown;
                const size_t n = strlen(list);
                snprintf(list + n, 40 - n, " %d", slot);
            }
            sysLogPrintf(LOG_NOTE, "spectator: out of the round (%s): shows slots%s, hides slots%s", out, shown, hidden[0] ? hidden : " none");
        }
        sysLogPrintf(LOG_NOTE, "spectator: watching, from the Diorama (%s)", g_gevrStereo ? "headset" : "flat screen");
    }
    /* a headset's, also while its virtual screen shows a player's eyes: back at the
     * table it is the stereo table again, not a frame of the flat one */
    const int stereo = specHeadset() != 0;
    if (!stereo) specFlatInput(dt);
    /* the player followed went (left, died): the arena */
    if (!s_arena && netSpectatorFollowing() < 0) gevrSpecFocus(-1);
    const int dio = s_view == GEVR_SPEC_DIORAMA;
    vr_mr_spectator_diorama(dio && stereo, dio && !stereo);
    /* in their eyes: never the viewer's own Diorama (a Quest with it on saw a table at
     * its own size round the player, 2026-12-02) */
    vr_mr_spectator_eyes(!dio);
    /* the Diorama's own overview framing for both (input.c): the table's middle is
     * moved to the player followed, or (a flat screen's arena) to where the players have been */
    specTrackPlayers();
    specTrackFloor(dt);
    specTrackFloors();
    specLogVitals(0);
    if (dio) {
        float eye[3], feetY;
        int alive;
        const int following = netSpectatorFollowing();
        if (!s_arena && following >= 0 && gevrSpecPlayerPos(following, eye, &feetY, &alive)) {
            vr_mr_diorama_spectator_pan_to(eye[0], eye[2]);
        } else if (s_arena && s_boxValid && !s_userFramed) {
            vr_mr_diorama_spectator_pan_to(0.5f * (s_boxMin[0] + s_boxMax[0]), 0.5f * (s_boxMin[1] + s_boxMax[1]));
        }
        if (s_arena && stereo && s_boxValid && !s_userZoomed) {
            /* a headset's table as the browser frames it (owner, 2026-12-02): the
             * players' ground across the table, never more than the whole stage */
            const float fit = vr_mr_diorama_spectator_fit_scale();
            if (fit > 0.0f) {
                float span = s_boxMax[0] - s_boxMin[0];
                if (s_boxMax[1] - s_boxMin[1] > span) span = s_boxMax[1] - s_boxMin[1];
                float radM = *vr_mr_diorama_radius_ref();
                if (radM < 0.25f) radM = 0.25f;
                float goal = span * 1.25f / (2.0f * radM * 100.0f);
                if (goal > fit) goal = fit;
                if (fabsf(goal - SPEC_SCALE) > goal * 0.01f) s_vrScaleGoal = goal;
            }
        }
        if (s_arena && !stereo && s_boxValid && !s_userZoomed) {
            /* the players' ground in view: its span on the table, over the view's height */
            const float fit = vr_mr_diorama_spectator_fit_scale();
            if (fit > 0.0f) {
                float span = s_boxMax[0] - s_boxMin[0];
                if (s_boxMax[1] - s_boxMin[1] > span) span = s_boxMax[1] - s_boxMin[1];
                const float m = span * 1.25f / (fit * 100.0f);
                float d = m * 0.62f / (s_tanY > 0.1f ? s_tanY : 0.577f);
                if (d < 0.45f) d = 0.45f;
                if (d > SPEC_DIST_MAX) d = SPEC_DIST_MAX;
                s_distGoal = d;
            }
        }
    }
    if (dio && !stereo) {
        const float k = 1.0f - expf(-dt * 7.0f);
        s_dist += (s_distGoal - s_dist) * k;
        vr_mr_flat_view(s_pitch, s_dist);
    }
    if (dio && stereo && s_vrScaleGoal > 0.0f) {
        const float k = 1.0f - expf(-dt * 5.0f);
        SPEC_SCALE += (s_vrScaleGoal - SPEC_SCALE) * k;
        if (fabsf(SPEC_SCALE - s_vrScaleGoal) < s_vrScaleGoal * 0.01f) {
            SPEC_SCALE = s_vrScaleGoal;
            s_vrScaleGoal = 0.0f;
        }
    }
}

/* ---- The overlay's picture ---- */

static void specPrompt(GevrSpecHud *h, const char *key, const char *label) {
    if (h->prompts >= GEVR_SPEC_PROMPTS || !key || !key[0]) return;
    snprintf(h->prompt[h->prompts].key, sizeof(h->prompt[0].key), "%s", key);
    snprintf(h->prompt[h->prompts].label, sizeof(h->prompt[0].label), "%s", label);
    h->prompts++;
}

static void specPromptPair(GevrSpecHud *h, u32 a, u32 b, const char *label) {
    char key[24];
    const char *ka = inputPromptName(a), *kb = inputPromptName(b);
    if (ka[0] && kb[0]) snprintf(key, sizeof(key), "%s/%s", kb, ka);
    else snprintf(key, sizeof(key), "%s", ka[0] ? ka : kb);
    specPrompt(h, key, label);
}

void gevrSpecHudGet(GevrSpecHud *h) {
    memset(h, 0, sizeof(*h));
    h->active = s_was && !g_gevrStereo && !gevrNativePauseOpen();
    if (!s_was) return;
    h->view = s_view;
    h->arena = s_arena;
    h->clean = VrMrSpectatorCleanHud != 0;
    h->pad = inputLastDevice() == INPUT_DEVICE_PAD;
    const int following = netSpectatorFollowing();
    for (int slot = 0; slot < GEVR_MAX_PLAYERS && h->rows < GEVR_SPEC_ROWS; slot++) {
        if (!netSlotOccupied(slot) || netSlotIsSpectator(slot)) continue;
        GevrSpecRow *r = &h->row[h->rows++];
        const char *name = netGetSlotName(slot);
        r->slot = slot;
        snprintf(r->name, sizeof(r->name), "%s", name ? name : "Player");
        gevrPausePlayerStats(slot, &r->points, &r->kills, &r->losses);
        const int team = netGetActiveSlotTeam(slot);
        r->team = team == NET_TEAM_RED || team == NET_TEAM_BLUE ? team : -1;
        /* the arena follows no one on the screen (the spectator still rides along someone) */
        r->followed = slot == following && (s_view == GEVR_SPEC_PLAYER || !s_arena);
        r->hovered = slot == s_hover;
        r->platform = netGetSlotPlatform(slot);
        r->ping = netGetSlotPing(slot);
        specVitals(slot, &r->health, &r->armour);
        float eye[3], feetY;
        r->alive = 0;
        if (gevrSpecPlayerPos(slot, eye, &feetY, &r->alive)) {
            const float over[3] = { eye[0], eye[1] + 45.0f, eye[2] };
            r->shown = s_view == GEVR_SPEC_DIORAMA && r->alive && !netSpectatorHides(slot) && gevrSpecProject(over, &r->u, &r->v);
            r->above = s_view == GEVR_SPEC_DIORAMA && specAboveCut(feetY);
        }
    }
    /* best first: points, then fewer losses */
    for (int i = 1; i < h->rows; i++) {
        for (int j = i; j > 0; j--) {
            GevrSpecRow *a = &h->row[j - 1], *b = &h->row[j];
            if (b->points > a->points || (b->points == a->points && b->losses < a->losses)) {
                GevrSpecRow t = *a; *a = *b; *b = t;
            } else break;
        }
    }
    gevrPauseMatchClock(h->clock, sizeof(h->clock));
    if (s_view == GEVR_SPEC_DIORAMA && gevrSpecFloorText(h->floor, sizeof(h->floor))) {
        /* the HUD font's capitals, the overlay's own case */
        for (char *c = h->floor + 1; *c; c++) if (*c >= 'A' && *c <= 'Z') *c = (char)(*c - 'A' + 'a');
    }
    {
        const int idx = netStageIndexOf((uint8_t)bossGetStageNum());
        const char *stage = idx >= 0 ? netStageName(idx) : NULL;
        snprintf(h->stage, sizeof(h->stage), "%s", stage ? stage : "");
    }
    if (s_toastUs) {
        const float age = (float)(sysGetMicroseconds() - s_toastUs) * 1e-6f;
        if (age < 2.0f) {
            snprintf(h->toast, sizeof(h->toast), "%s", s_toast);
            h->toastAlpha = age < 1.4f ? 1.0f : (2.0f - age) / 0.6f;
        }
    }
    /* the prompts: the device in hand's own buttons */
    if (s_view == GEVR_SPEC_DIORAMA) {
        if (h->pad) {
            specPromptPair(h, CK_SPEC_NEXT, CK_SPEC_PREV, "Pick player");
            if (!s_arena) specPrompt(h, inputPromptName(CK_SPEC_SELECT), "Watch their view");
            else specPrompt(h, inputPromptName(CK_SPEC_SELECT), "Follow player");
            if (!s_arena) specPrompt(h, inputPromptName(CK_SPEC_BACK), "Whole arena");
            specPrompt(h, "L-Stick", "Pan");
            specPrompt(h, "R-Stick", "Orbit");
            specPrompt(h, inputPadFamily() == INPUT_PAD_PLAYSTATION ? "L2/R2" : inputPadFamily() == INPUT_PAD_NINTENDO ? "ZL/ZR" : "LT/RT", "Zoom");
        } else {
            specPrompt(h, inputPromptName(CK_SPEC_SELECT), s_arena ? "Pick player" : "Pick again: their view");
            specPrompt(h, "R-Drag", "Orbit");
            specPrompt(h, "Wheel", "Zoom");
            {
                char keys[24];
                snprintf(keys, sizeof(keys), "%s%s%s%s", inputPromptName(CK_C_U), inputPromptName(CK_C_L),
                         inputPromptName(CK_C_D), inputPromptName(CK_C_R));
                specPrompt(h, keys, "Pan");
            }
            specPromptPair(h, CK_SPEC_NEXT, CK_SPEC_PREV, "Players");
            if (!s_arena) specPrompt(h, "R-Click", "Whole arena");
        }
        specPrompt(h, inputPromptName(CK_SPEC_VIEW), "Player view");
        if (s_arena && s_floorCount > 1) specPrompt(h, inputPromptName(CK_SPEC_FLOOR), "Floor");
    } else {
        specPromptPair(h, CK_SPEC_NEXT, CK_SPEC_PREV, "Next / previous");
        if (!h->pad) specPrompt(h, "L-Click", "Next player");
        specPrompt(h, h->pad ? inputPromptName(CK_SPEC_BACK) : "R-Click", "Diorama");
    }
    specPrompt(h, inputPromptName(CK_SPEC_HUD), h->clean ? "Show HUD" : "Clean HUD");
}
