/*
 * Watching a match (docs/spectator.md): port/src/gevr_spectator.c, the real file,
 * over stand-ins for the net, the game, the input and the Diorama. What the owner
 * asked for on 2026-12-01, as behaviour:
 *   - a spectator starts at the Diorama, on a flat screen too, the whole arena in view;
 *   - it never steers a camera of its own in a player's eyes (net_player_sync.c takes
 *     the player's view) and a click picks a player, a second their eyes;
 *   - back out a step at a time: eyes -> Diorama following them -> the arena;
 *     one right click is one step, not two (the release used to step again);
 *   - the picture's projection is GoldenEye's handedness (a player to the right of
 *     the view shows right of the middle) and a body under the pointer is picked;
 *   - a headset's hand grabs a figure off the table, and at the face goes into its eyes;
 *   - the arena is cut at the floor most players stand on, taken only once held;
 *   - the prompts are the device in hand's buttons.
 */
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include <PR/ultratypes.h>
#include "gevr_spectator.h"
#include "input.h"
#include "../vr/vr_mr.h"   /* the one pluck's entity ids and figure states */

static int fails;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL: %s\n", m); fails++; } } while (0)

/* ---- the world: four slots, 0..2 players, 3 this spectator ---- */
static float s_pos[4][3];
static float s_feet[4];
static int s_alive[4] = { 1, 1, 1, 0 };
static int s_following = 0, s_step;
static u64 s_now = 1000000;
static GevrSpecInput s_in;
static int s_device = INPUT_DEVICE_KBM, s_family = INPUT_PAD_XBOX;
static int s_mrStereo = -1, s_mrFlat = -1, s_jumpLogged;
static float s_hand[2][3], s_head[3] = { 0, 1.5f, 0 };
static int s_handOk;
/* a hand held level, pointing ahead (-Z in the play space): a grip pose's pointing
 * axis is its -Y (the gun's barrel), so that is +90 degrees about X */
#define LEVEL_Q { 0.70710678f, 0.0f, 0.0f, 0.70710678f }
static float s_quat[2][4] = { LEVEL_Q, LEVEL_Q };
static int s_ptrMode[2];
static float s_ptrEnd[2][3];
static float s_panTo[2];
static int s_panned;

s32 g_gevrStereo;
void *g_CurrentPlayer;
float VrMrDioramaScale = 30.0f;
float VrMrDioramaRadius = 0.57f;
int VrMrSpectatorCleanHud;

bool netIsActive(void) { return true; }
static int s_permanent = 1;
bool netLocalIsPermanentSpectator(void) { return s_permanent; }
int gevrLocalWatches(void) { return s_permanent; }
int netSpectatorHides(int slot) { (void)slot; return 0; }
const char *gevrSlotOutText(void) { return NULL; }
int gevrSpectating(void) { return 1; }
/* gevr_toys.c: a copy in the hand (800 on) here is of player 2 */
int gevrToySource(int entity) { return entity >= 800 && entity < 900 ? 902 : entity; }
static s32 s_stageNum = 27;
s32 bossGetStageNum(void) { return s_stageNum; }
/* a house round's floors (gevr_house_level.c), world cm */
static int s_houseFloors;
static float s_houseFloorY[4];
int gevrHouseRoundFloorsWorld(float *y, int max) {
    int n = 0;
    for (; n < s_houseFloors && n < max; n++) y[n] = s_houseFloorY[n];
    return n;
}
int gevrSpecLocalReady(void) { return 1; }
int gevrNativePauseOpen(void) { return 0; }
int gevrSpecPlayerPos(int slot, float eye[3], float *feetY, int *alive) {
    if (slot < 0 || slot > 2) return 0;
    memcpy(eye, s_pos[slot], sizeof(float) * 3);
    *feetY = s_feet[slot];
    *alive = s_alive[slot];
    return 1;
}
/* health and armour: Alpha full, Bravo hurt with half armour, Charlie past full (clamped) */
static float s_health[4] = { 1.0f, 0.4f, 1.5f, 0.0f }, s_armour[4] = { 0.0f, 0.5f, -0.2f, 0.0f };
int gevrSpecPlayerVitals(int slot, float *health, float *armour) {
    if (slot < 0 || slot > 2) return 0;
    *health = s_health[slot];
    *armour = s_armour[slot];
    return 1;
}
void gevrPausePlayerStats(int slot, int *p, int *k, int *l) { *p = 3 - slot; *k = 3 - slot; *l = slot; }
int gevrPauseMatchClock(char *t, unsigned n) { snprintf(t, n, "9:00 left"); return 1; }
int netLocalSeatOfSlot(int slot) { return slot == 3 ? 0 : -1; }
void vr_mr_spectator_diorama(int stereo, int flat) { s_mrStereo = stereo; s_mrFlat = flat; }
/* the watch's own table size (vr_mr.cpp keeps a copy while watching; here the one value) */
static int s_session = -1, s_sessionStarts;
void vr_mr_spectator_session(int on) { if (on && s_session != 1) s_sessionStarts++; s_session = on; }
float *vr_mr_diorama_scale_ref(void) { return &VrMrDioramaScale; }
float *vr_mr_diorama_radius_ref(void) { return &VrMrDioramaRadius; }
static int s_mrEyes, s_vrReady;
/* the names over the figures this frame (vr_mr_spectator_tag_add) */
static struct { char name[32], stats[32]; int style; float health, armour; } s_tags[8];
static int s_tagCount;
void vr_mr_spectator_eyes(int on) { s_mrEyes = on; }
int gevrVrReady(void) { return s_vrReady; }
void vr_mr_spectator_tags_clear(void) { s_tagCount = 0; }
void vr_mr_spectator_tag_add(const float at[3], const char *name, const char *stats, int style, int team,
                             float health, float armour) {
    (void)team;
    if (!at || !name || s_tagCount >= 8) return;
    snprintf(s_tags[s_tagCount].name, sizeof(s_tags[0].name), "%s", name);
    snprintf(s_tags[s_tagCount].stats, sizeof(s_tags[0].stats), "%s", stats ? stats : "");
    s_tags[s_tagCount].style = style;
    s_tags[s_tagCount].health = health;
    s_tags[s_tagCount].armour = armour;
    s_tagCount++;
}
/* the standings' board beside the table (vr_mr_spectator_board_*) */
static int s_boardRows = -1, s_boardStyle[8];
static float s_boardHealth[8], s_boardArmour[8];
static char s_boardName[8][32], s_boardTitle[32], s_boardFloor[32];
void vr_mr_spectator_board_hide(void) { s_boardRows = -1; }
int vr_mr_spectator_board_rows(void) { return s_boardRows; }
void vr_mr_spectator_board_title(const char *t, const char *c) { (void)c; snprintf(s_boardTitle, sizeof(s_boardTitle), "%s", t); s_boardFloor[0] = 0; s_boardRows = 0; }
void vr_mr_spectator_board_floor(const char *f) { if (s_boardRows >= 0) snprintf(s_boardFloor, sizeof(s_boardFloor), "%s", f); }
/* the view's controls under the standings (vr_mr_spectator_board_tips), as given */
static char s_boardTips[512];
void vr_mr_spectator_board_tips(const char *t) { snprintf(s_boardTips, sizeof(s_boardTips), "%s", s_boardRows >= 0 && t ? t : ""); }
void vr_mr_spectator_board_row(const char *name, int k, int l, int p, int style, int team, float health, float armour) {
    (void)k; (void)l; (void)p; (void)team;
    if (s_boardRows < 0 || s_boardRows >= 8) return;
    snprintf(s_boardName[s_boardRows], sizeof(s_boardName[0]), "%s", name);
    s_boardHealth[s_boardRows] = health;
    s_boardArmour[s_boardRows] = armour;
    s_boardStyle[s_boardRows++] = style;
}
/* The one pluck (vr_mr.cpp vr_mr_pluck_input from chr.c gevrMrRoomTick; mixed_reality_native
 * drives the real one with a spectator's hands). Here what each hand's pluck points at is the
 * test's (s_ptId, its ring at s_ptAt), hidden as the real one's by a busy hand, by the board
 * nearer than it, by a figure in that hand (its fist, or s_palmed standing on it) and by the
 * other hand holding one or being the pointing one;
 * and pluck() is its grip after the spectator's step: a grip pressed on a figure pointed at
 * takes a copy into that fist; let go, it is put down. The figures' panels are chr.c's (gevrMrFigurePanels). */
static int s_ptId[2] = { -1, -1 }, s_fist[2] = { -1, -1 }, s_busy[2], s_active = 1, s_releases, s_pluckGripWas[2];
static float s_ptAt[2][3], s_board[2];
static int s_palmed[2] = { -1, -1 };
static int s_panelCalls;
int vr_mr_pluck_pointed(int hand, float at[3]) {
    if (s_fist[hand] >= 0 || s_palmed[hand] >= 0 || s_fist[1 - hand] >= 0 || s_ptId[hand] < 0 || s_busy[hand] || hand != s_active) return -1;
    if (s_board[hand] > 0.0f) {
        const float d[3] = { s_ptAt[hand][0] - s_hand[hand][0], s_ptAt[hand][1] - s_hand[hand][1], s_ptAt[hand][2] - s_hand[hand][2] };
        if (sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) >= s_board[hand]) return -1;
    }
    memcpy(at, s_ptAt[hand], sizeof(float) * 3);
    return s_ptId[hand];
}
int vr_mr_figure_state(int slot, int *entityId, float collar[3], float feet[3], float *yaw) {
    (void)collar; (void)feet; (void)yaw;
    if (slot < 0 || slot > 1 || (s_fist[slot] < 0 && s_palmed[slot] < 0)) return VR_MR_FIG_NONE;
    if (entityId) *entityId = s_fist[slot] >= 0 ? s_fist[slot] : s_palmed[slot];
    return s_fist[slot] >= 0 ? VR_MR_FIG_HELD : VR_MR_FIG_STAND;
}
void vr_mr_copy_release(int slot) { s_releases++; if (slot >= 0 && slot < 2) s_fist[slot] = -1; }
void vr_mr_pluck_hand_busy(int hand, int busy) { s_busy[hand] = busy; }
void vr_mr_pluck_hand_board(int hand, float metres) { s_board[hand] = metres; }
int vr_mr_pluck_active_hand(void) { return s_active; }
void vr_mr_pluck_point(int hand) { s_active = hand; }
void gevrMrFigurePanels(void) { s_panelCalls++; }
static void pluck(int gripL, int gripR) {
    const int g[2] = { gripL, gripR };
    for (int h = 0; h < 2; h++) {
        if (g[h] && !s_pluckGripWas[h] && !s_busy[h] && s_fist[h] < 0 && s_fist[1 - h] < 0 && s_ptId[h] >= 0) s_fist[h] = s_ptId[h];
        else if (!g[h]) s_fist[h] = -1;
        s_pluckGripWas[h] = g[h];
    }
}
/* a spectator's frame at the table: their step (input.c), then the room's tick's pluck */
static void hands(int trigL, int trigR, int gripL, int gripR) {
    gevrSpecVrHands(trigL, trigR, gripL, gripR);
    pluck(gripL, gripR);
}
/* the right hand's pluck pointed at a player (slot) with its ring on their chest, or at no one */
static void aim(int slot) {
    s_ptId[1] = slot >= 0 ? VR_MR_COPY_PLAYER + slot : -1;
    s_ptAt[1][0] = 3.0f; s_ptAt[1][1] = 3.4f; s_ptAt[1][2] = 0.0f;
}
/* the tag over a player's head this frame, or NULL */
static int tagOf(const char *name) {
    for (int i = 0; i < s_tagCount; i++) if (!strcmp(s_tags[i].name, name)) return i;
    return -1;
}
static int tagsWithStyle(int style) {
    int n = 0;
    for (int i = 0; i < s_tagCount; i++) n += s_tags[i].style == style;
    return n;
}
void vr_mr_flat_view(float p, float d) { (void)p; (void)d; }
void vr_mr_diorama_orbit(float d) { (void)d; }
void vr_mr_diorama_spectator_input(float a, float b, float c, float d, float e) { (void)a; (void)b; (void)c; (void)d; (void)e; }
void vr_mr_diorama_spectator_pan_to(float x, float z) { s_panTo[0] = x; s_panTo[1] = z; s_panned = 1; }
float vr_mr_diorama_spectator_fit_scale(void) { return 60.0f; }
/* the table's middle (vr_mr.cpp): where the arena's sounds are heard from */
static float s_focus[3] = { 100, 0, 50 };
int vr_mr_diorama_focus(float out[3]) { if (s_mrStereo != 1 && s_mrFlat != 1) return 0; memcpy(out, s_focus, sizeof(s_focus)); return 1; }
int netSpectatorCanWatch(int slot) { return slot >= 0 && slot <= 2 && s_alive[slot]; }
void netSpectatorFollow(int slot) { if (netSpectatorCanWatch(slot)) s_following = slot; }
int netSpectatorFollowing(void) { return s_following; }
void netSpectatorStep(int d) { s_step = d; if (d) s_following = (s_following + d + 3) % 3; }
bool netSlotOccupied(int slot) { return slot >= 0 && slot <= 3; }
bool netSlotIsSpectator(int slot) { return slot == 3; }
const char *netGetSlotName(int slot) { static const char *n[] = { "Alpha", "Bravo", "Charlie", "Watcher" }; return slot >= 0 && slot < 4 ? n[slot] : NULL; }
int netGetActiveSlotTeam(int slot) { (void)slot; return 2; }
int netGetSlotPlatform(int slot) { (void)slot; return 2; }
int netGetSlotPing(int slot) { (void)slot; return 30; }
int netStageIndexOf(uint8_t id) { (void)id; return 0; }
const char *netStageName(int idx) { (void)idx; return "Bunker II"; }
void inputSpecRead(GevrSpecInput *in) { *in = s_in; }
s32 inputLastDevice(void) { return s_device; }
s32 inputPadFamily(void) { return s_family; }
const char *inputPromptName(u32 ck) {
    if (s_device == INPUT_DEVICE_PAD) {
        if (ck == CK_SPEC_SELECT) return s_family == INPUT_PAD_PLAYSTATION ? "Cross" : "A";
        if (ck == CK_SPEC_BACK) return s_family == INPUT_PAD_PLAYSTATION ? "Circle" : "B";
        return "RB";
    }
    return ck == CK_SPEC_SELECT ? "L-Click" : "Key";
}
void sysLogPrintf(s32 l, const char *f, ...) { (void)l; if (strstr(f, "eyes")) s_jumpLogged++; }
u64 sysGetMicroseconds(void) { return s_now; }
int gevrVrGripPosePlay(int hand, float pos[3], float quat[4]) {
    if (!s_handOk) return 0;
    memcpy(pos, s_hand[hand], sizeof(float) * 3);
    memcpy(quat, s_quat[hand], sizeof(float) * 4);
    return 1;
}
void vr_mr_spectator_pointer(int hand, int mode, const float from[3], const float to[3]) {
    (void)from;
    s_ptrMode[hand] = mode;
    if (to) memcpy(s_ptrEnd[hand], to, sizeof(float) * 3);
}
/* the table: a world unit is a hundredth of a metre (1:1 for the test) */
int vr_mr_world_to_play(const float w[3], float out[3]) { out[0] = w[0] / 100.0f; out[1] = w[1] / 100.0f; out[2] = w[2] / 100.0f; return 1; }
int vr_mr_head_play(float out[3]) { memcpy(out, s_head, sizeof(s_head)); return 1; }
int vr_mr_diorama_active(void) { return s_mrStereo == 1 || s_mrFlat == 1; }
int trigger_haptic_vibration_c(int h, float a, float d) { (void)h; (void)a; (void)d; return 0; }
static char s_notified[64];   /* a headset's last toast */
void gevrNotifyModeChange(const char *t) { snprintf(s_notified, sizeof(s_notified), "%s", t); }
int gevrLocalIsPermanentSpectator(void) { return s_permanent; }
int netSlotReady(int slot) { (void)slot; return 0; }
int netGetLocalSlot(void) { return 3; }
int netHordeActive(void) { return 0; }
int netHordeHeldOut(int slot) { (void)slot; return 0; }
/* the sticks' hands (vr_input.cpp) and the watch's roofs (vr_mr.cpp) */
int VrSwapJoysticks, VrLeftHandedMode;
static int s_roofCut = 1;
int vr_mr_diorama_roof_cut(void) { return s_roofCut; }
/* the board beside the table (vr_mr.cpp, whose geometry mixed_reality_native checks): here
 * every pointer meets it s_boardAlong metres on while s_boardHit, and a grip on it holds it */
static int s_boardHit, s_boardHand = -1, s_boardMoves, s_saves;
static float s_boardAlong = 0.5f;
int vr_mr_spectator_board_hit(const float from[3], const float dir[3], float at[3], float *t) {
    if (!s_boardHit || !from || !dir) return 0;
    for (int i = 0; i < 3; i++) at[i] = from[i] + dir[i] * s_boardAlong;
    *t = s_boardAlong;
    return 1;
}
int vr_mr_spectator_board_hold(int hand, const float from[3], const float dir[3], int grip) {
    if (!grip || !from || !dir) { if (hand == s_boardHand) s_boardHand = -1; return 0; }
    if (s_boardHand < 0) { if (!s_boardHit) return 0; s_boardHand = hand; return 1; }
    if (s_boardHand != hand) return 0;
    s_boardMoves++;
    return 1;
}
void vrSettingsSave(void) { s_saves++; }
/* the HUD's messages from play cleared (bondview2.c): once as each watch begins */
static int s_hudCleared;
void gevrHudMessagesClear(void) { s_hudCleared++; }

#define SPEC(ck) (1u << ((ck) - CK_SPEC_SELECT))

static void frame(void) { s_now += 16667; gevrSpecFrame(); memset(&s_in, 0, sizeof(s_in)); }
static void press(u32 ck) { s_in.pressed = s_in.held = SPEC(ck); frame(); }
static void pointAt(float u, float v) { s_in.pointer = 1; s_in.u = u; s_in.v = v; }

int main(void) {
    /* three players on one floor, one a storey up */
    float pos[3][3] = { { 0, 60, 0 }, { 300, 60, 0 }, { -300, 360, 400 } };
    memcpy(s_pos, pos, sizeof(pos));
    s_feet[0] = s_feet[1] = 0; s_feet[2] = 300;

    /* 1. a flat screen's spectator starts at the Diorama, the whole arena */
    frame();
    CHECK(gevrSpecActive() && gevrSpecView() == GEVR_SPEC_DIORAMA && gevrSpecArena(), "a spectator starts at the Diorama, the arena");
    CHECK(s_mrFlat == 1 && s_mrStereo == 0, "a flat screen's Diorama, not a headset's");
    CHECK(gevrSpecWantsPointer(), "the mouse stays a pointer for picking players");
    CHECK(s_session == 1 && s_sessionStarts == 1, "a watch has its own table size from its first frame");
    /* owner, 2026-12-10: "ghost left over ammo collected message" over the Diorama: the
     * messages from play go as the watch begins, and only then (what the watch posts stays) */
    CHECK(s_hudCleared == 1, "the HUD's messages from play are cleared as the watch begins");
    frame();
    frame();
    CHECK(s_hudCleared == 1, "and not again while it goes on");

    /* 2. GoldenEye's handedness: look down -Y from above, up the screen = +Z */
    {
        const float cam[3] = { 0, 1000, 0 }, look[3] = { 0, -1, 0 }, up[3] = { 0, 0, 1 };
        gevrSpecNoteCamera(cam, look, up, 60.0f, 1.0f);
        float u, v;
        const float mid[3] = { 0, 0, 0 }, ahead[3] = { 0, 0, 200 }, side[3] = { -200, 0, 0 };
        CHECK(gevrSpecProject(mid, &u, &v) && fabsf(u - 0.5f) < 1e-3f && fabsf(v - 0.5f) < 1e-3f, "the point looked at is the picture's middle");
        CHECK(gevrSpecProject(ahead, &u, &v) && v < 0.5f, "up the screen is the up vector's way");
        /* look x up = (0,-1,0) x (0,0,1) = (-1,0,0): GoldenEye's right is -X here */
        CHECK(gevrSpecProject(side, &u, &v) && u > 0.5f, "a point to the right shows right of the middle");
        const float behind[3] = { 0, 2000, 0 };
        CHECK(!gevrSpecProject(behind, &u, &v), "nothing behind the camera projects");
    }

    /* 2b. the arena's sounds (gevr_sndpath.c): from the table's middle, turned with the
     * camera, every distance scaled so the view's edge is SPEC_HEAR_REACH away */
    {
        const float cam[3] = { 100, 3000, 50 }, look[3] = { 0, -1, 0 }, up[3] = { 0, 0, 1 };
        gevrSpecNoteCamera(cam, look, up, 60.0f, 1.0f);
        float at[3], fwd[3], upv[3], scale = 0.0f;
        CHECK(gevrSpecListener(at, fwd, upv, &scale) == 2, "the arena: heard from the table");
        CHECK(at[0] == 100 && at[2] == 50 && fwd[1] < -0.99f && upv[2] > 0.99f, "the table's middle, turned with the camera");
        const float reach = 3000.0f * tanf(30.0f * 3.14159265f / 180.0f);
        CHECK(fabsf(scale - 1200.0f / reach) < 1e-3f, "the view's edge sounds 12 m off");
        const float close[3] = { 100, 500, 50 };
        gevrSpecNoteCamera(close, look, up, 60.0f, 1.0f);
        gevrSpecListener(at, fwd, upv, &scale);
        CHECK(scale == 1.0f, "zoomed in close, distances are the world's own");
    }

    /* 2b. the pointer on a name label over a head hovers that player (PC rig,
     * 2026-12-02: only the body under the label was a target, so a label pointed at
     * showed no stats) */
    {
        const int slots[1] = { 2 };
        const float rects[1][4] = { { 0.40f, 0.02f, 0.50f, 0.06f } };
        GevrSpecHud h;
        int hovered = -1;
        gevrSpecSetLabelRects(1, slots, rects);
        pointAt(0.45f, 0.04f);
        frame();
        gevrSpecHudGet(&h);
        for (int i = 0; i < h.rows; i++) if (h.row[i].hovered) hovered = h.row[i].slot;
        CHECK(hovered == 2, "the pointer on Charlie's name label hovers Charlie");
        {
            float hp[4] = { -9, -9, -9, -9 }, ar[4] = { -9, -9, -9, -9 };
            for (int i = 0; i < h.rows; i++) { hp[h.row[i].slot] = h.row[i].health; ar[h.row[i].slot] = h.row[i].armour; }
            CHECK(fabsf(hp[0] - 1.0f) < 1e-4f && fabsf(hp[1] - 0.4f) < 1e-4f && fabsf(ar[1] - 0.5f) < 1e-4f
                  && hp[2] == 1.0f && ar[2] == 0.0f, "the overlay's rows have each player's health and armour, 0..1");
        }
        gevrSpecSetLabelRects(0, NULL, NULL);
        frame();
        gevrSpecHudGet(&h);
        hovered = -1;
        for (int i = 0; i < h.rows; i++) if (h.row[i].hovered) hovered = h.row[i].slot;
        CHECK(hovered != 2, "no label there, no hover");
        s_in.pointer = 0;
        frame();
    }

    /* 3. a click on a body follows them; again, into their eyes */
    {
        const float cam[3] = { 0, 1500, -1500 }, look[3] = { 0, -1, 1 }, up[3] = { 0, 1, 1 };
        gevrSpecNoteCamera(cam, look, up, 60.0f, 1.333f);
        float u, v;
        const float chest[3] = { 300, 30, 0 };
        gevrSpecProject(chest, &u, &v);
        CHECK(gevrSpecPick(u, v) == 1, "the body under the pointer is picked");
        CHECK(gevrSpecPick(0.02f, 0.98f) == -1, "nothing picked away from every body");
        pointAt(u, v);
        press(CK_SPEC_SELECT);
        CHECK(gevrSpecView() == GEVR_SPEC_DIORAMA && !gevrSpecArena() && netSpectatorFollowing() == 1, "a click follows the player");
        frame();
        CHECK(s_panned && fabsf(s_panTo[0] - 300) < 1e-3f, "the table moves to the player followed");
        pointAt(u, v);
        press(CK_SPEC_SELECT);
        CHECK(gevrSpecView() == GEVR_SPEC_PLAYER && netSpectatorFollowing() == 1, "a second click goes into their eyes");
        CHECK(s_mrFlat == 0, "in their eyes the Diorama is off");
    }

    /* 4. one right click is one step back */
    s_in.mouseR = 1;
    frame();
    CHECK(gevrSpecView() == GEVR_SPEC_DIORAMA && !gevrSpecArena(), "a right click in their eyes: the Diorama, still following them");
    s_in.mouseR = 0;
    frame();
    CHECK(gevrSpecView() == GEVR_SPEC_DIORAMA && !gevrSpecArena(), "its release does not step again");
    s_in.mouseR = 1; frame();
    s_in.mouseR = 0; frame();
    CHECK(gevrSpecArena(), "a second right click: the whole arena");

    /* 5. the keys: next, the view, back */
    press(CK_SPEC_NEXT);
    CHECK(!gevrSpecArena() && s_step == 1, "next follows the next player");
    press(CK_SPEC_VIEW);
    CHECK(gevrSpecView() == GEVR_SPEC_PLAYER, "the view key goes into their eyes");
    press(CK_SPEC_BACK);
    CHECK(gevrSpecView() == GEVR_SPEC_DIORAMA && !gevrSpecArena(), "back: the Diorama, following");
    press(CK_SPEC_BACK);
    CHECK(gevrSpecArena(), "back again: the arena");

    /* 6. the prompts are the device in hand's */
    {
        GevrSpecHud h;
        gevrSpecHudGet(&h);
        CHECK(!h.pad && h.prompts > 0 && !strcmp(h.prompt[0].key, "L-Click"), "a mouse's prompts");
        s_device = INPUT_DEVICE_PAD; s_family = INPUT_PAD_PLAYSTATION;
        gevrSpecHudGet(&h);
        int cross = 0;
        for (int i = 0; i < h.prompts; i++) if (!strcmp(h.prompt[i].key, "Cross")) cross = 1;
        CHECK(h.pad && cross, "a PlayStation pad's prompts name Cross");
        CHECK(h.rows == 3 && h.row[0].points >= h.row[1].points && h.row[1].points >= h.row[2].points, "the scoreboard: players only, best first");
        s_device = INPUT_DEVICE_KBM;
    }

    /* 7. the arena is cut at the floor most players stand on, once it has held */
    {
        float y = -1;
        for (int i = 0; i < 10; i++) frame();
        CHECK(gevrSpecArenaFloor(&y) && fabsf(y) < 1.0f, "two of three on the ground floor: cut there");
        s_feet[0] = s_feet[1] = 300; s_pos[0][1] = s_pos[1][1] = 360;
        for (int i = 0; i < 30; i++) frame();
        gevrSpecArenaFloor(&y);
        CHECK(fabsf(y) < 1.0f, "a new floor is not taken at once");
        for (int i = 0; i < 240; i++) frame();
        gevrSpecArenaFloor(&y);
        CHECK(fabsf(y - 300) < 5.0f, "held two seconds, the new floor is taken");
    }

    /* 7b. floors over floors (owner, 2026-12-02: the Diorama could not tell which floor
     * was wanted): the floors the players have stood on, the arena stepped through them */
    {
        float y = -1;
        char t[32];
        GevrSpecHud h;
        s_feet[0] = 0; s_pos[0][1] = 60;   /* Alpha back down; Bravo and Charlie up a storey */
        for (int i = 0; i < 100; i++) frame();
        CHECK(gevrSpecFloorText(t, sizeof(t)) && !strcmp(t, "FLOOR 2 OF 2"), "two floors stood on; the arena cut at the upper, where most are");
        /* a stair climbed is no floor: under a second and a half at one height */
        s_feet[1] = 150; s_pos[1][1] = 210;
        for (int i = 0; i < 40; i++) frame();
        s_feet[1] = 300; s_pos[1][1] = 360;
        for (int i = 0; i < 5; i++) frame();
        CHECK(gevrSpecFloorText(t, sizeof(t)) && !strcmp(t, "FLOOR 2 OF 2"), "passing a height on the stairs makes no floor");
        /* the next floor up from the top: the lowest */
        gevrSpecFloorNext();
        CHECK(gevrSpecArenaFloor(&y) && fabsf(y) < 1.0f && gevrSpecFloorText(t, sizeof(t)) && !strcmp(t, "FLOOR 1 OF 2"),
              "past the top floor, the lowest");
        gevrSpecHudGet(&h);
        int aboveAll = 1, alphaAbove = 0;
        for (int i = 0; i < h.rows; i++) {
            if (h.row[i].slot == 0) alphaAbove = h.row[i].above;
            else aboveAll &= h.row[i].above;
        }
        CHECK(aboveAll && !alphaAbove && !strcmp(h.floor, "Floor 1 of 2"),
              "the players over the floor cut at are marked above (their bodies are cut away); the HUD says which floor");
        for (int i = 0; i < 300; i++) frame();
        CHECK(gevrSpecArenaFloor(&y) && fabsf(y) < 1.0f, "a floor picked holds, though most stand on another");
        press(CK_SPEC_FLOOR);
        CHECK(gevrSpecArenaFloor(&y) && fabsf(y - 300) < 1.0f, "the floor key steps up a floor");
        press(CK_SPEC_FLOOR);
        CHECK(gevrSpecArenaFloor(&y) && fabsf(y) < 1.0f, "and round to the lowest");
        /* following a player, the floor key goes to the arena at the floor over theirs */
        gevrSpecFocus(0);
        CHECK(!gevrSpecArena(), "following Alpha");
        gevrSpecFloorNext();
        CHECK(gevrSpecArena() && gevrSpecArenaFloor(&y) && fabsf(y - 300) < 1.0f, "from a player followed: the arena, a floor over theirs");
        gevrSpecFloorNext();
        /* backing out at the arena: framed afresh, the players' floor again */
        gevrSpecBack();
        CHECK(gevrSpecArenaFloor(&y) && fabsf(y - 300) < 1.0f, "backed out at the arena, the floor is the players' again");
        s_feet[0] = 300; s_pos[0][1] = 360;
        frame();
    }

    /* 7c. floors a little over a storey apart, the arena's cut settled between two
     * (PC rig, Bunker II, 2026-12-02: the floor key went 1, 3, 1): the next floor is
     * the one after the floor the HUD names */
    {
        float y = -1;
        char t[32];
        for (int i = 0; i < 3; i++) { s_feet[i] = 0; s_pos[i][1] = 60; }   /* all down on the ground */
        for (int i = 0; i < 300; i++) frame();
        /* then Alpha up a floor, Bravo on a ledge over it, Charlie a storey and a little
         * over Alpha: a third floor, and the arena settles at Bravo's ledge between */
        s_feet[0] = 300; s_pos[0][1] = 360;
        s_feet[1] = 360; s_pos[1][1] = 420;
        s_feet[2] = 455; s_pos[2][1] = 515;
        for (int i = 0; i < 420; i++) frame();
        CHECK(gevrSpecArenaFloor(&y) && y > 330.0f && y < 400.0f && gevrSpecFloorText(t, sizeof(t)) && !strcmp(t, "FLOOR 2 OF 3"),
              "three floors; the arena cut on the second, above its own height");
        press(CK_SPEC_FLOOR);
        CHECK(gevrSpecFloorText(t, sizeof(t)) && !strcmp(t, "FLOOR 3 OF 3") && gevrSpecArenaFloor(&y) && fabsf(y - 455) < 1.0f,
              "the floor key from the second: the third, not round to the first");
        gevrSpecBack();
        s_feet[1] = s_feet[2] = 300; s_pos[1][1] = s_pos[2][1] = 360;
        for (int i = 0; i < 240; i++) frame();
    }

    /* 7d. a house round's floors are the scan's, before anyone stands on them (owner,
     * 2026-12-09: the PC spectator's Diorama of the owner's two-floor house said one floor) */
    {
        char t[32];
        float keepPos[4][3], keepFeet[4];
        memcpy(keepPos, s_pos, sizeof(s_pos)); memcpy(keepFeet, s_feet, sizeof(s_feet));
        s_stageNum = 28;   /* another stage: its floors afresh */
        s_houseFloors = 2; s_houseFloorY[0] = 0.0f; s_houseFloorY[1] = 280.0f;
        for (int i = 0; i < 3; i++) { s_feet[i] = 0; s_pos[i][1] = 60; }
        for (int i = 0; i < 240; i++) frame();
        CHECK(gevrSpecFloorText(t, sizeof(t)) && !strcmp(t, "FLOOR 1 OF 2"), "a house round: both its floors, though all stand on the lower");
        s_houseFloors = 0; s_stageNum = 27;
        memcpy(s_pos, keepPos, sizeof(s_pos)); memcpy(s_feet, keepFeet, sizeof(s_feet));
        for (int i = 0; i < 240; i++) frame();
    }

    /* 8. a headset: the Diorama whatever the Play mode; the hands the one pluck's (owner,
     * 2026-12-21: "everything's the same, except for slight variations"), a player plucked a
     * copy in the fist, and brought to the face their eyes */
    {
        g_gevrStereo = 1;
        frame();
        CHECK(s_mrStereo == 1 && s_mrFlat == 0 && gevrSpecDioramaWanted(), "a headset's spectator gets the table");
        CHECK(!gevrSpecWantsPointer(), "no mouse pointer in a headset");
        /* the right hand by Bravo, the pluck's ring on him (play metres: world / 100) */
        s_handOk = 1;
        s_hand[1][0] = 3.0f; s_hand[1][1] = (360 + 300) * 0.5f / 100.0f + 0.2f; s_hand[1][2] = 0.0f;
        s_hand[0][0] = 10; s_hand[0][1] = 10; s_hand[0][2] = 10;
        aim(1);
        hands(0, 0, 0, 0);
        CHECK(gevrSpecHandHover(1) == 1 && gevrSpecVrPointed() == 1, "the player the pluck's ring is on is the one pointed at");
        CHECK(!s_busy[0] && !s_busy[1], "the spectator leaves both hands to the pluck");
        CHECK(s_ptrMode[1] == 0, "and draws no line of its own to them (the pluck's ring and ray are theirs)");
        {
            /* owner, 2026-12-02: the plucked player shows in the hand, their stats over them;
             * the one on the table plays on. 2026-12-21: "no duplication of code": the pluck's
             * copy in the fist, the panel the figures' own (chr.c), none of ours */
            const int panels = s_panelCalls;
            hands(0, 0, 0, 1);
            hands(0, 0, 0, 1);
            int held = -1;
            for (int i = 0; i < s_tagCount; i++) if (s_tags[i].style == 4 /* VR_MR_TAG_HELD */) held = i;
            CHECK(s_fist[1] == VR_MR_COPY_PLAYER + 1 && gevrSpecHandHover(1) == 1, "the grip plucks a copy of them into that fist");
            CHECK(held < 0 && s_panelCalls > panels, "their panel is the figures' own (chr.c gevrMrFigurePanels), not a second one of ours");
            CHECK(tagOf("Alpha") >= 0, "the table's names stay");
            hands(0, 0, 0, 1);
            CHECK(s_fist[1] == VR_MR_COPY_PLAYER + 1 && gevrSpecView() == GEVR_SPEC_DIORAMA, "held where it was taken: still at the table");
        }
        const int jumped = s_jumpLogged, releases = s_releases;
        s_hand[1][0] = s_head[0]; s_hand[1][1] = s_head[1]; s_hand[1][2] = s_head[2] - 0.1f;
        hands(0, 0, 0, 1);
        CHECK(gevrSpecView() == GEVR_SPEC_PLAYER && netSpectatorFollowing() == 1 && s_jumpLogged > jumped,
              "brought to the face, into that player's eyes");
        CHECK(s_releases == releases + 1 && s_fist[1] < 0, "and the copy in the fist is let go (vr_mr_copy_release)");
        hands(0, 0, 0, 0);
        gevrSpecBack();
        CHECK(gevrSpecView() == GEVR_SPEC_DIORAMA, "and back to the table");
        /* owner, 2026-12-10: "you should also be able to grab with a grip and move the hud
         * panel around": the hand pointing at the board (Bravo further along its pointer)
         * takes the board with its grip, and the pluck is told that hand is busy, so it plucks
         * no one; held, the trigger follows no one; let go, its place is saved */
        {
            static const float level[4] = LEVEL_Q;
            float keep[3];
            memcpy(keep, s_hand[1], sizeof(keep));
            s_hand[1][0] = 3.0f; s_hand[1][1] = 3.5f; s_hand[1][2] = 0.8f;   /* 80 cm before Bravo */
            memcpy(s_quat[1], level, sizeof(level));
            s_boardHit = 1; s_boardAlong = 0.4f;
            hands(0, 0, 0, 0);
            CHECK(gevrSpecHandHover(1) == -1 && s_ptrMode[1] == 1 && fabsf(s_ptrEnd[1][2] - 0.4f) < 0.01f && fabsf(s_board[1] - 0.4f) < 0.01f,
                  "the board in front of a figure: the pointer ends on the board, which hides the figure from the pluck");
            hands(0, 0, 0, 1);
            CHECK(s_boardHand == 1 && s_fist[1] < 0 && gevrSpecView() == GEVR_SPEC_DIORAMA,
                  "a grip on the board takes the board, and plucks no one");
            s_hand[1][0] += 0.2f;
            hands(0, 0, 0, 1);
            CHECK(s_boardHand == 1 && s_boardMoves == 1 && s_busy[1], "held, it goes with the pointer, the hand still busy");
            const int following = netSpectatorFollowing(), arena = gevrSpecArena();
            hands(0, 1, 0, 1);
            CHECK(s_boardHand == 1 && s_fist[1] < 0 && s_boardMoves == 2 && netSpectatorFollowing() == following
                  && gevrSpecArena() == arena, "the trigger while it is held: still the board's, no figure, no follow");
            hands(0, 0, 0, 1);
            const int saves = s_saves;
            s_boardHit = 0;
            hands(0, 0, 0, 0);
            CHECK(s_boardHand == -1 && s_saves == saves + 1 && !s_busy[1], "let go, it stays where it was put (saved), the hand the pluck's again");
            /* a figure nearer than the board along the pointer: the figure's, though the pointer
             * was on the board alone the frame before (code review 2026-12-21: from the board
             * a figure before it could not be reached) */
            s_boardHit = 1;
            s_hand[1][0] = 3.0f;
            s_boardAlong = 2.0f;
            aim(-1);
            hands(0, 0, 0, 0);
            CHECK(s_ptrMode[1] == 1 && gevrSpecHandHover(1) == -1, "the pointer on the board alone");
            aim(1);
            hands(0, 0, 0, 0);
            CHECK(gevrSpecHandHover(1) == 1 && !s_busy[1], "a figure nearer than the board is the one pointed at");
            hands(0, 0, 0, 1);
            CHECK(s_boardHand == -1 && s_fist[1] == VR_MR_COPY_PLAYER + 1, "and the grip plucks it, not the board");
            hands(0, 0, 0, 0);
            {
                /* a figure standing on this hand's palm: its grip is the figure's (pinched up),
                 * never the board's too (code review 2026-12-21: one grip took both) */
                s_boardAlong = 0.4f;
                aim(-1);
                s_palmed[1] = VR_MR_COPY_PLAYER + 1;
                hands(0, 0, 0, 0);
                hands(0, 0, 0, 1);
                CHECK(s_boardHand == -1 && !s_busy[1], "a hand with a figure on its palm takes no board");
                s_palmed[1] = -1;
                hands(0, 0, 0, 0);
            }
            /* a grip already held when the pointer comes onto the board takes nothing */
            s_boardHit = 0;
            aim(-1);
            hands(0, 0, 0, 1);
            s_boardHit = 1; s_boardAlong = 0.4f;
            hands(0, 0, 0, 1);
            CHECK(s_boardHand == -1, "only a grip pressed on the board takes it");
            hands(0, 0, 0, 0);
            s_boardHit = 0;
            aim(1);
            memcpy(s_hand[1], keep, sizeof(keep));
        }
        hands(0, 0, 0, 0);
        g_gevrStereo = 0;
    }

    /* 8b. a headset's pointer, as the browser's mouse (owner, 2026-12-02): the hand points
     * as the pluck's do (its ring on the figure); the trigger follows (and the card has their
     * stats), the grip plucks and a pull toward the face goes into their eyes */
    {
        static const float level[4] = LEVEL_Q, flat[4] = { 0, 0, 0, 1 };
        g_gevrStereo = 1;
        gevrSpecFocus(-1);
        frame();
        s_handOk = 1;
        s_hand[0][0] = 10; s_hand[0][1] = 10; s_hand[0][2] = 10;
        /* 80 cm in front of Bravo's chest (feet 3.0 m up, head 3.85), held level */
        s_hand[1][0] = 3.0f; s_hand[1][1] = 3.5f; s_hand[1][2] = 0.8f;
        memcpy(s_quat[1], level, sizeof(level));
        aim(1);
        hands(0, 0, 0, 0);
        CHECK(gevrSpecHandHover(1) == 1, "a hand pointing at a figure across the table has it");
        CHECK(s_ptrMode[1] == 0, "the pluck's ring and ray show it, no line of the spectator's own");
        {
            const int t = tagOf(netGetSlotName(1));
            CHECK(gevrSpecVrPointed() == 1 && t >= 0 && s_tags[t].style == 1 /* VR_MR_TAG_POINTED */
                  && strstr(s_tags[t].stats, " K ") && strstr(s_tags[t].stats, " D ") && strstr(s_tags[t].stats, "PTS"),
                  "the figure pointed at is named over its head, with its kills, deaths and points");
            CHECK(tagOf("Alpha") >= 0 && tagOf("Charlie") >= 0 && tagOf("Watcher") < 0 && tagsWithStyle(1) == 1
                  && s_tags[tagOf("Alpha")].stats[0] == 0,
                  "every player on the table is named all the time, the others plainly (owner: as the browser's)");
        }
        CHECK(s_ptrMode[0] == 0, "the other hand, pointing at no one, draws nothing");
        /* the same hand laid flat (its -Y now straight down): -Z, the old axis, would
         * still have pointed at Bravo; the real pointing axis does not */
        memcpy(s_quat[1], flat, sizeof(flat));
        aim(-1);
        hands(0, 0, 0, 0);
        CHECK(gevrSpecHandHover(1) == -1 && (s_ptrMode[1] == 1 || s_ptrMode[1] == 4) && tagsWithStyle(1) == 0
              && s_tagCount == 3, "pointing down at the floor points at no one: the active hand's faint laser, the names plain");
        /* the other hand the pluck's pointing one: its laser instead */
        s_active = 0;
        hands(0, 0, 0, 0);
        CHECK(s_ptrMode[1] == 0 && (s_ptrMode[0] == 1 || s_ptrMode[0] == 4), "the laser follows the pluck's pointing hand");
        s_active = 1;
        memcpy(s_quat[1], level, sizeof(level));
        aim(1);
        hands(0, 0, 0, 0);
        /* the trigger follows, and the card has their numbers */
        hands(0, 1, 0, 0);
        CHECK(!gevrSpecArena() && netSpectatorFollowing() == 1, "the trigger on a figure follows that player");
        {
            /* pointing elsewhere: the one followed keeps its gold tag and stats */
            s_hand[1][1] = 10.0f;
            aim(-1);
            hands(0, 0, 0, 0);
            const int t = tagOf(netGetSlotName(1));
            CHECK(t >= 0 && s_tags[t].style == 2 /* VR_MR_TAG_FOLLOWED */ && strstr(s_tags[t].stats, "PTS"),
                  "the player followed is named in gold with their stats");
            /* the board: every player best first (points 3 - slot), the one followed marked */
            CHECK(s_boardRows == 3 && !strcmp(s_boardTitle, "Bunker II") && !strcmp(s_boardName[0], "Alpha")
                  && !strcmp(s_boardName[1], "Bravo") && s_boardStyle[1] == 2 && s_boardStyle[0] == 0,
                  "the standings stand on a board beside the table, best first, the player followed in gold");
            {
                /* owner, 2026-12-09: "how do you switch the floor that you're looking at?": the
                 * board names the arena's floor (its line names the stick click). Bravo and
                 * Charlie a storey up long enough to be a floor, then all put back. */
                float keepPos[4][3], keepFeet[4];
                char ft[32] = "";
                memcpy(keepPos, s_pos, sizeof(s_pos)); memcpy(keepFeet, s_feet, sizeof(s_feet));
                s_feet[0] = 0; s_pos[0][1] = 60;
                for (int k = 1; k < 3; k++) { s_feet[k] = 300; s_pos[k][1] = 360; }
                for (int k = 0; k < 240; k++) frame();
                hands(0, 0, 0, 0);
                const int have = gevrSpecFloorText(ft, sizeof(ft));
                int same = s_boardFloor[0] != 0 && strlen(s_boardFloor) == strlen(ft);
                for (size_t c = 0; same && ft[c]; c++)
                    same = (s_boardFloor[c] & ~0x20) == (ft[c] & ~0x20);   /* the board's own case */
                CHECK(have && same, "the board names the arena's floor, two of them known");
                /* owner, 2026-12-10: "the green text hud should be moved into it" and "redundant
                 * r-stick and floor x of x tips": the controls stand on the board, under its
                 * floor line, and say neither the floor nor its click again */
                CHECK(strstr(s_boardTips, "FOLLOWING BRAVO") && strstr(s_boardTips, "GRIP + PULL, X: EYES")
                      && strstr(s_boardTips, "#2 OF 3"), "following: the board has their card and the controls");
                gevrSpecFocus(-1);
                hands(0, 0, 0, 0);
                CHECK(strstr(s_boardTips, "THE WHOLE ARENA\n") && strstr(s_boardTips, "POINT + TRIGGER: FOLLOW")
                      && strstr(s_boardTips, "MENU: PLAY NEXT ROUND"), "the arena: the board has the table's controls");
                CHECK(!strstr(s_boardTips, "FLOOR") && !strstr(s_boardTips, "STICK CLICK"),
                      "the controls leave the floor and its click to the floor's line (said once)");
                /* owner, 2026-12-10: "the tips in hud don't mention that you can two grip and
                 * resize and change height and view types": input.c's two-grip controls */
                CHECK(strstr(s_boardTips, "BOTH GRIPS: MOVE, RAISE, TWIST TO TURN\n") && strstr(s_boardTips, "SPREAD/PINCH: ZOOM  R-STICK: SIZE\n")
                      && strstr(s_boardTips, "L-STICK: ROOF HEIGHT\n") && strstr(s_boardTips, "A: ROOFS (DOLLHOUSE)  B: RESET"),
                      "the board tells both grips: move, raise, twist, zoom, the table's size, the roof's height, the roofs' view, reset");
                CHECK(strstr(s_boardTips, "POINT AT THIS BOARD + GRIP: MOVE IT\n") != NULL, "and that a grip moves the board itself");
                VrLeftHandedMode = 1;
                s_roofCut = 2;
                hands(0, 0, 0, 0);
                CHECK(strstr(s_boardTips, "L-STICK: SIZE") && strstr(s_boardTips, "R-STICK: VIEW CUT SIZE") && strstr(s_boardTips, "A: ROOFS (VIEW)"),
                      "left-handed, the sticks named on their own hands; the View roofs' cut named");
                s_roofCut = 0;
                hands(0, 0, 0, 0);
                CHECK(!strstr(s_boardTips, "STICK: ROOF") && !strstr(s_boardTips, "CUT SIZE") && strstr(s_boardTips, "A: ROOFS (OFF)"),
                      "roofs off: no roof stick to tell");
                VrLeftHandedMode = 0;
                s_roofCut = 1;
                hands(0, 0, 0, 0);
                s_notified[0] = 0;
                gevrSpecFloorNext();
                CHECK(s_notified[0] == 0, "a floor stepped in a headset: the board's line says it, no toast as well");
                VrMrSpectatorCleanHud = 1;
                gevrSpecFloorNext();
                CHECK(strstr(s_notified, "Floor") != NULL, "with the clean HUD (no board), the toast says it");
                VrMrSpectatorCleanHud = 0;
                /* code review 2026-12-10: no board up (none this frame): the toast says the
                 * floor, and the HUD label that stands in for the board says the floor and
                 * its click, and no board to move */
                vr_mr_spectator_board_hide();
                s_notified[0] = 0;
                gevrSpecFloorNext();
                CHECK(strstr(s_notified, "Floor") != NULL, "with no board up, the toast says the floor");
                {
                    char label[512];
                    gevrSpecVrTipsTextFor(label, sizeof(label), 0);
                    CHECK(strstr(label, "FLOOR ") && strstr(label, "R-STICK CLICK: NEXT") && !strstr(label, "THIS BOARD"),
                          "the no-board label: the floor and its click, no board to move");
                    gevrSpecVrTipsTextFor(label, sizeof(label), 1);
                    CHECK(!strstr(label, "STICK CLICK: NEXT") && strstr(label, "THIS BOARD + GRIP: MOVE IT"),
                          "the board's own tips: the board's floor line says the floor, a grip moves it");
                }
                gevrSpecBack();   /* the players' floor again */
                gevrSpecFocus(1);
                memcpy(s_pos, keepPos, sizeof(s_pos)); memcpy(s_feet, keepFeet, sizeof(s_feet));
                for (int k = 0; k < 240; k++) frame();
                hands(0, 0, 0, 0);
            }
            /* owner, 2026-12-09: "why can't we see the health of players in spectator diorama
             * views?... (armor too)": each row and each tag carries both, clamped to 0..1 */
            CHECK(fabsf(s_boardHealth[0] - 1.0f) < 1e-4f && fabsf(s_boardHealth[1] - 0.4f) < 1e-4f
                  && fabsf(s_boardArmour[1] - 0.5f) < 1e-4f && fabsf(s_boardHealth[2] - 1.0f) < 1e-4f
                  && s_boardArmour[2] == 0.0f, "the board's rows carry each player's health and armour");
            CHECK(tagOf("Bravo") >= 0 && fabsf(s_tags[tagOf("Bravo")].health - 0.4f) < 1e-4f
                  && fabsf(s_tags[tagOf("Bravo")].armour - 0.5f) < 1e-4f && tagOf("Alpha") >= 0
                  && s_tags[tagOf("Alpha")].health == 1.0f, "every tag carries its player's health and armour");
            VrMrSpectatorCleanHud = 1;
            hands(0, 0, 0, 0);
            CHECK(s_tagCount == 0 && s_boardRows < 0, "the clean HUD names no one but the figure pointed at, and no board");
            VrMrSpectatorCleanHud = 0;
            s_hand[1][1] = 3.5f;
            aim(1);
        }
        {
            char card[128];
            CHECK(gevrSpecCardText(1, card, sizeof(card)) && strstr(card, "PTS") && strstr(card, "KILLS")
                  && strstr(card, "PC") && strstr(card, "30 MS"), "their card: place, points, kills, device and ping");
            CHECK(strstr(card, "HEALTH 40  ARMOR 50") != NULL, "and their health and armour");
        }
        hands(0, 0, 0, 0);
        /* the trigger off the players: the whole arena again */
        s_hand[1][1] = 10.0f;
        aim(-1);
        hands(0, 0, 0, 0);
        hands(0, 1, 0, 0);
        CHECK(gevrSpecArena(), "the trigger off the players: the whole arena");
        {
            /* a guard under the pointer is no player: the arena too, never a dead trigger */
            hands(0, 0, 0, 0);
            gevrSpecFocus(1);
            s_ptId[1] = 7;
            hands(0, 0, 0, 0);
            hands(0, 1, 0, 0);
            CHECK(gevrSpecArena(), "the trigger on a guard: the whole arena");
            aim(-1);
            hands(0, 0, 0, 0);
            /* the other hand's trigger makes it the pointing one and does its work a frame on:
             * the player it points at followed, not the arena */
            s_ptId[0] = VR_MR_COPY_PLAYER + 2;
            hands(1, 0, 0, 0);
            CHECK(s_active == 0 && gevrSpecArena(), "the other hand's trigger: that hand points now");
            hands(1, 0, 0, 0);
            CHECK(!gevrSpecArena() && netSpectatorFollowing() == 2, "...and the player it points at is followed, one pull");
            hands(1, 0, 0, 0);
            CHECK(!gevrSpecArena() && netSpectatorFollowing() == 2, "...once");
            s_ptId[0] = -1;
            hands(0, 0, 0, 0);
            hands(1, 0, 0, 0);
            CHECK(gevrSpecArena(), "and at no one, the whole arena");
            hands(0, 0, 0, 0);
            /* the other hand closed on a figure: no pointing, no trigger */
            s_active = 1;
            s_fist[1] = VR_MR_COPY_PLAYER + 1;
            s_pluckGripWas[1] = 1;
            gevrSpecFocus(1);
            hands(1, 0, 0, 1);
            hands(1, 0, 0, 1);
            CHECK(s_active == 1 && !gevrSpecArena(), "a trigger while the other fist holds a player does nothing");
            hands(0, 0, 0, 0);
            gevrSpecFocus(-1);
        }
        hands(0, 0, 0, 0);
        /* grip, then pull a hand's length toward the face: their eyes */
        s_hand[1][1] = 3.5f;
        aim(1);
        hands(0, 0, 0, 0);
        hands(0, 0, 0, 1);
        hands(0, 0, 0, 1);
        CHECK(s_fist[1] == VR_MR_COPY_PLAYER + 1 && gevrSpecView() == GEVR_SPEC_DIORAMA, "the grip takes hold, still at the table");
        {
            float d[3] = { s_head[0] - s_hand[1][0], s_head[1] - s_hand[1][1], s_head[2] - s_hand[1][2] };
            const float l = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
            for (int i = 0; i < 3; i++) s_hand[1][i] += d[i] / l * 0.10f;
            hands(0, 0, 0, 1);
            CHECK(gevrSpecView() == GEVR_SPEC_DIORAMA, "a little nearer: still holding");
            for (int i = 0; i < 3; i++) s_hand[1][i] += d[i] / l * 0.10f;
            hands(0, 0, 0, 1);
        }
        CHECK(gevrSpecView() == GEVR_SPEC_PLAYER && netSpectatorFollowing() == 1 && s_ptrMode[1] == 0,
              "pulled toward the face, into that player's eyes");
        /* their eyes in a headset (owner, 2026-12-02: "like their first-person view"):
         * on the virtual screen by default, never the viewer's own Diorama round them */
        s_vrReady = 1;
        frame();
        CHECK(gevrSpecEyesOnScreen() && s_mrEyes == 1 && s_mrStereo == 0 && s_mrFlat == 0,
              "in their eyes: the screen, and no Diorama of the viewer's own");
        g_gevrStereo = 0;   /* the stereo decision put the virtual screen up */
        frame();
        CHECK(s_mrFlat == 0 && !gevrSpecWantsPointer() && gevrSpecShowsGun(),
              "the headset's screen is no flat Diorama nor a mouse pointer, and has their gun");
        gevrSpecBack();
        frame();
        CHECK(s_mrStereo == 1 && s_mrFlat == 0 && s_mrEyes == 0 && !gevrSpecEyesOnScreen(),
              "back from the screen: the headset's table straight away");
        g_gevrStereo = 1;
        s_vrReady = 0;
        hands(0, 0, 0, 0);
        /* the arena framed as the browser frames it: the players' ground, not the stage */
        gevrSpecFocus(-1);
        VrMrDioramaScale = 60.0f;
        s_panned = 0;
        for (int i = 0; i < 120; i++) frame();
        CHECK(s_panned && VrMrDioramaScale < 40.0f, "a headset's arena closes in on the players' ground");
        const float framed = VrMrDioramaScale;
        gevrSpecVrMoved(0, 1);
        VrMrDioramaScale = framed * 1.5f;
        for (int i = 0; i < 30; i++) frame();
        CHECK(fabsf(VrMrDioramaScale - framed * 1.5f) < 0.01f, "zoomed by hand, it stays as the spectator put it");
        s_handOk = 0;
        g_gevrStereo = 0;
    }

    /* 9. a late joiner waiting for the next round, on a flat screen: no Diorama,
     * but the next and previous players with the same keys */
    {
        s_permanent = 0;
        s_step = 0;
        press(CK_SPEC_NEXT);
        CHECK(s_step == 1, "a waiting late joiner steps to the next player");
        press(CK_SPEC_PREV);
        CHECK(s_step == -1, "and back");
        CHECK(!gevrSpecActive() && s_mrFlat == 0, "a waiting late joiner has no Diorama");
        char keys[48];
        gevrSpecWaitingKeys(keys, sizeof(keys));
        CHECK(strstr(keys, "NEXT") && strstr(keys, "KEY"), "its label names its own keys");
        s_permanent = 1;
        const int cleared = s_hudCleared;
        frame();
        CHECK(gevrSpecActive() && s_hudCleared == cleared + 1, "a new watch clears the messages from play again");
    }

    if (fails) { printf("%d failed\n", fails); return 1; }
    printf("PASS: spectator (starts at the Diorama on every screen, a click follows and a second goes into "
           "their eyes, one right click one step, GoldenEye's handedness and picking, prompts by device, "
           "the arena's floor, floors stepped through, a headset's grab to the face, its pointer, active hand's laser, name tag, trigger, pluck and framing, its eyes on a screen)\n");
    return 0;
}
