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

/* the game's side */
struct player;
extern struct player *g_CurrentPlayer;
extern s32 g_gevrStereo;
extern s32 bossGetStageNum(void);
extern int gevrNativePauseOpen(void);
extern int gevrSpecPlayerPos(int slot, float eye[3], float *feetY, int *alive);   /* bondview2.c */
extern int gevrSpecLocalReady(void);                                                 /* bondview2.c */
extern void gevrPausePlayerStats(int slot, int *points, int *kills, int *losses);    /* mpmenu.c */
extern int gevrPauseMatchClock(char *text, unsigned size);                           /* mpmenu.c */
extern int netLocalSeatOfSlot(int slot);
/* the Diorama (vr_mr.cpp) */
extern void vr_mr_spectator_diorama(int stereo, int flat);
extern void vr_mr_flat_view(float pitchRad, float distM);
extern void vr_mr_diorama_orbit(float deltaRad);
extern void vr_mr_diorama_spectator_input(float leftX, float leftY, float rightX, float rightY, float dt);
extern void vr_mr_diorama_spectator_pan_to(float worldX, float worldZ);
extern float vr_mr_diorama_spectator_fit_scale(void);
extern float VrMrDioramaScale;
extern int VrMrSpectatorOverview;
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

/* the Diorama camera (gevrSpecNoteCamera) */
static int s_camOk;
static float s_cam[3], s_fwd[3], s_right[3], s_upv[3], s_tanY = 0.577f, s_aspect = 1.333f;

/* the overlay's scoreboard rows last frame (gevrSpecSetRowRects) */
static int s_rowCount;
static int s_rowSlot[GEVR_SPEC_ROWS];
static float s_rowRect[GEVR_SPEC_ROWS][4];

static void specToast(const char *text) {
    snprintf(s_toast, sizeof(s_toast), "%s", text);
    s_toastUs = sysGetMicroseconds();
}

/* this machine's permanent spectator, in a level (not the menus, not the lobby) */
static int specLive(void) {
    if (!netIsActive() || !netLocalIsPermanentSpectator()) return 0;
    if (bossGetStageNum() == LEVELID_TITLE_STAGE) return 0;
    return gevrSpecLocalReady();
}

int gevrSpecActive(void) { return s_was; }
int gevrSpecView(void) { return s_view; }
int gevrSpecArena(void) { return s_arena; }
int gevrSpecDioramaWanted(void) { return specLive() && s_view == GEVR_SPEC_DIORAMA; }
int gevrSpecWantsPointer(void) { return s_was && !g_gevrStereo; }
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
        /* the arena already: framed again, as it was at the start */
        s_userFramed = s_userZoomed = 0;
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

static int specRowAt(float u, float v) {
    for (int i = 0; i < s_rowCount; i++) {
        if (u >= s_rowRect[i][0] && u <= s_rowRect[i][2] && v >= s_rowRect[i][1] && v <= s_rowRect[i][3]) return s_rowSlot[i];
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

/* ---- A headset's hands over the table ---- */

extern int gevrVrGripPosePlay(int hand, float pos[3], float quat[4]);   /* vr_input.cpp */
extern int vr_mr_world_to_play(const float worldPos[3], float outPlay[3]);
extern int vr_mr_head_play(float out[3]);
extern int vr_mr_diorama_active(void);
extern int trigger_haptic_vibration_c(int hand, float amplitude, float duration);
extern void gevrNotifyModeChange(const char *text);

static int s_vrHover[2] = { -1, -1 };   /* the figure each hand points at or touches */
static int s_vrHeld[2] = { -1, -1 };    /* the figure each hand has hold of */
static int s_vrTrigWas[2], s_vrGripWas[2];

int gevrSpecHandHover(int hand) { return hand >= 0 && hand < 2 ? (s_vrHeld[hand] >= 0 ? s_vrHeld[hand] : s_vrHover[hand]) : -1; }

/* the figure a hand reaches: one it touches (its chest within a few centimetres),
 * else the one its pointing ray passes closest to, a narrow cone out from the hand */
static int specVrReach(const float hp[3], const float hq[4]) {
    /* -Z of the grip's pose: where the hand points */
    const float x = hq[0], y = hq[1], z = hq[2], w = hq[3];
    const float f[3] = { -(2.0f * (x * z + w * y)), -(2.0f * (y * z - w * x)), -(1.0f - 2.0f * (x * x + y * y)) };
    int best = -1;
    float bestScore = 1e9f;
    for (int slot = 0; slot < GEVR_MAX_PLAYERS; slot++) {
        float eye[3], feetY, chest[3], play[3];
        int alive;
        if (!netSpectatorCanWatch(slot) || !gevrSpecPlayerPos(slot, eye, &feetY, &alive)) continue;
        chest[0] = eye[0]; chest[1] = 0.5f * (eye[1] + feetY) + 20.0f; chest[2] = eye[2];
        if (!vr_mr_world_to_play(chest, play)) continue;
        const float d[3] = { play[0] - hp[0], play[1] - hp[1], play[2] - hp[2] };
        const float dist = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (dist < 0.06f) {   /* touching it */
            if (dist < bestScore) { bestScore = dist; best = slot; }
            continue;
        }
        const float t = d[0] * f[0] + d[1] * f[1] + d[2] * f[2];
        if (t <= 0.02f || t > 3.0f) continue;
        const float off[3] = { d[0] - f[0] * t, d[1] - f[1] * t, d[2] - f[2] * t };
        const float miss = sqrtf(off[0] * off[0] + off[1] * off[1] + off[2] * off[2]);
        if (miss > 0.025f + 0.045f * t) continue;   /* about 2.5 degrees, and a figure's width */
        const float score = 0.06f + miss / (0.025f + 0.045f * t);
        if (score < bestScore) { bestScore = score; best = slot; }
    }
    return best;
}

/*
 * A headset's spectator at the table (owner, 2026-12-01: "grab players and pull them
 * to your face as a fun way to jump to their perspective"): a hand points at a
 * figure, or touches it; the trigger follows that player (anywhere else, the whole
 * arena again); the grip takes hold of it, and brought to the face (within a hand's
 * width of the eyes) the view goes into that player's eyes.
 */
void gevrSpecVrHands(int trigL, int trigR, int gripL, int gripR) {
    const int trig[2] = { trigL, trigR }, grip[2] = { gripL, gripR };
    float head[3];
    const int ok = specLive() && s_view == GEVR_SPEC_DIORAMA && vr_mr_diorama_active() && vr_mr_head_play(head);
    for (int h = 0; h < 2; h++) {
        float hp[3], hq[4];
        const int hand = ok && gevrVrGripPosePlay(h, hp, hq);
        const int was = s_vrHover[h];
        s_vrHover[h] = hand ? specVrReach(hp, hq) : -1;
        if (s_vrHover[h] >= 0 && s_vrHover[h] != was && s_vrHeld[h] < 0) trigger_haptic_vibration_c(h, 0.12f, 0.02f);
        if (!hand || (gripL && gripR)) {   /* both grips: the table itself moves (input.c) */
            s_vrHeld[h] = -1;
        } else if (grip[h] && !s_vrGripWas[h] && s_vrHover[h] >= 0) {
            s_vrHeld[h] = s_vrHover[h];
            trigger_haptic_vibration_c(h, 0.45f, 0.05f);
        } else if (!grip[h]) {
            s_vrHeld[h] = -1;
        }
        if (s_vrHeld[h] >= 0) {
            const float d[3] = { hp[0] - head[0], hp[1] - head[1], hp[2] - head[2] };
            if (d[0] * d[0] + d[1] * d[1] + d[2] * d[2] < 0.24f * 0.24f) {
                const int slot = s_vrHeld[h];
                s_vrHeld[0] = s_vrHeld[1] = -1;
                trigger_haptic_vibration_c(h, 0.8f, 0.12f);
                gevrSpecJumpIn(slot);
                {
                    char note[48];
                    const char *name = netGetSlotName(slot);
                    snprintf(note, sizeof(note), "Watching %s", name ? name : "player");
                    gevrNotifyModeChange(note);
                }
            }
        }
        if (ok && trig[h] && !s_vrTrigWas[h] && s_vrHeld[h] < 0) {
            gevrSpecFocus(s_vrHover[h]);
            trigger_haptic_vibration_c(h, 0.25f, 0.03f);
        }
        s_vrTrigWas[h] = trig[h];
        s_vrGripWas[h] = grip[h];
    }
}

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
    if (!s_was || !s_arena || !s_floorValid) return 0;
    *y = s_floor;
    return 1;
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

/* a late joiner waiting for the next round on a flat screen: the next and previous
 * players with the spectator's keys and pad (a headset's A and B: net_player_sync.c) */
extern int gevrSpectating(void);
static void specWaitingInput(void) {
    GevrSpecInput in;
    if (g_gevrStereo || gevrNativePauseOpen() || !netIsActive() || netLocalIsPermanentSpectator() || !gevrSpectating()) return;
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
            s_camOk = 0;
            vr_mr_spectator_diorama(0, 0);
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
        s_rightConsumed = 0;
        sysLogPrintf(LOG_NOTE, "spectator: watching, from the Diorama (%s)", g_gevrStereo ? "headset" : "flat screen");
    }
    const int stereo = g_gevrStereo != 0;
    if (!stereo) specFlatInput(dt);
    /* the player followed went (left, died): the arena */
    if (!s_arena && netSpectatorFollowing() < 0) gevrSpecFocus(-1);
    const int dio = s_view == GEVR_SPEC_DIORAMA;
    vr_mr_spectator_diorama(dio && stereo, dio && !stereo);
    /* the Diorama's own overview framing for both: the table's middle is moved to
     * the player followed, or (a flat screen's arena) to where the players have been */
    VrMrSpectatorOverview = 1;
    specTrackPlayers();
    specTrackFloor(dt);
    if (dio) {
        float eye[3], feetY;
        int alive;
        const int following = netSpectatorFollowing();
        if (!s_arena && following >= 0 && gevrSpecPlayerPos(following, eye, &feetY, &alive)) {
            vr_mr_diorama_spectator_pan_to(eye[0], eye[2]);
        } else if (s_arena && !stereo && s_boxValid && !s_userFramed) {
            vr_mr_diorama_spectator_pan_to(0.5f * (s_boxMin[0] + s_boxMax[0]), 0.5f * (s_boxMin[1] + s_boxMax[1]));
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
        VrMrDioramaScale += (s_vrScaleGoal - VrMrDioramaScale) * k;
        if (fabsf(VrMrDioramaScale - s_vrScaleGoal) < s_vrScaleGoal * 0.01f) {
            VrMrDioramaScale = s_vrScaleGoal;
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
        float eye[3], feetY;
        r->alive = 0;
        if (gevrSpecPlayerPos(slot, eye, &feetY, &r->alive)) {
            const float over[3] = { eye[0], eye[1] + 45.0f, eye[2] };
            r->shown = s_view == GEVR_SPEC_DIORAMA && r->alive && gevrSpecProject(over, &r->u, &r->v);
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
    } else {
        specPromptPair(h, CK_SPEC_NEXT, CK_SPEC_PREV, "Next / previous");
        if (!h->pad) specPrompt(h, "L-Click", "Next player");
        specPrompt(h, h->pad ? inputPromptName(CK_SPEC_BACK) : "R-Click", "Diorama");
    }
    specPrompt(h, inputPromptName(CK_SPEC_HUD), h->clean ? "Show HUD" : "Clean HUD");
}
