/*
 * Remote VR player floating first-person arms & hands (#423).
 *
 * When VrRemoteArms == 1 (Floating), remote living VR players with tracked hand
 * poses have their third-person character rig arms (joints 4..9) hidden in the
 * display pass (both standard N64 models and Project Bean skins) while keeping
 * torso, head, legs, and collision hitboxes intact. First-person arms/hands are
 * rendered at the tracked world hand poses in the viewer's active visual style
 * (Original N64, Project Bean, or GoldenEye X), wearing the remote player's
 * chosen sleeves (NetLobbySlot.hands -> GEVR_HANDS_*) and animated by the
 * networked per-hand grip/trigger gesture state.
 */
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "gevr_remote_arms.h"
#include "gevr_look.h"

/* ---- Pure decision & rig helpers (unit-testable standalone) ---- */

int gevrRemoteArmsEligible(int setting, int isRemoteLivingViewer,
                           const GevrAvatarPose *pose, const float weight[3])
{
    if (!setting || !isRemoteLivingViewer || !pose || !weight)
        return 0;
    if (!(pose->flags & GEVR_POSE_HEAD))
        return 0;
    if (!(pose->flags & (GEVR_POSE_RIGHT | GEVR_POSE_LEFT)))
        return 0;
    if (weight[0] <= 0.0f)
        return 0;
    if (weight[1] <= 0.0f && weight[2] <= 0.0f)
        return 0;
    return 1;
}

GevrRemoteArmStyle gevrRemoteArmsSelectStyle(int gexEnabled, int gexAvailable, int beanEnabled)
{
    if (gexEnabled && gexAvailable)
        return GEVR_RSTYLE_GEX;
    if (beanEnabled)
        return GEVR_RSTYLE_BEAN;
    return GEVR_RSTYLE_N64;
}

GevrRemoteHandModel gevrRemoteArmsSelectHandModel(GevrRemoteArmStyle style, int role,
                                                  int hasWeapon, uint8_t gesture)
{
    float grip, trig;

    if (style == GEVR_RSTYLE_GEX)
        return GEVR_RHAND_GEX;
    if (hasWeapon)
        return GEVR_RHAND_GRIP;

    grip = gevrPoseGestureGrip(gesture);
    trig = gevrPoseGestureTrigger(gesture);

    if (grip >= 0.45f && trig < 0.45f)
        return GEVR_RHAND_POINT;
    if (grip >= 0.45f || trig >= 0.45f)
        return GEVR_RHAND_GRIP;
    if (role == GUNLEFT)
        return GEVR_RHAND_WATCH_ARM;
    return GEVR_RHAND_FIST;
}

int gevrRemoteArmsResolveCuff(int handsChoice, int bodyCuff, int isCoop, int missionBondType)
{
    static const int s_handsCuff[GEVR_HANDS_COUNT] = {
        -1, CUFF_BROSNAN, CUFF_BLUE, CUFF_BOILER, CUFF_JUNGLE, CUFF_SNOW
    };
    if (handsChoice > GEVR_HANDS_AUTO && handsChoice < GEVR_HANDS_COUNT)
        return s_handsCuff[handsChoice];
    if (bodyCuff >= 0)
        return bodyCuff;
    return isCoop ? missionBondType : CUFF_BLUE;
}

int gevrRemoteArmsIsArmJoint(int jointId)
{
    return jointId >= 4 && jointId <= 9;
}

int gevrRemoteArmsNodeInArm(const ModelNode *node)
{
    int depth = 0;
    while (node != NULL && depth < 64) {
        if ((node->Opcode & 0xff) == MODELNODE_OPCODE_GROUP && node->Data != NULL) {
            int j = node->Data->Group.JointID;
            if (gevrRemoteArmsIsArmJoint(j))
                return 1;
            if (j >= 1 && j <= 3)
                return 0;
            if (j >= 10)
                return 0;
        }
        node = node->Parent;
        depth++;
    }
    return 0;
}

static ModelNode *raNextNode(ModelNode *n)
{
    if (n->Child != NULL)
        return n->Child;
    while (n != NULL && n->Next == NULL)
        n = n->Parent;
    return n != NULL ? n->Next : NULL;
}

int gevrRemoteArmsCollectArmMatrices(const Model *model, uint8_t *isArm, int maxMatrices)
{
    ModelNode *n;
    int visits = 0;
    int marked = 0;

    if (!isArm || maxMatrices <= 0)
        return 0;
    memset(isArm, 0, (size_t)maxMatrices);
    if (!model || !model->obj || !model->obj->RootNode)
        return 0;

    for (n = model->obj->RootNode; n != NULL && visits < 1024; n = raNextNode(n), visits++) {
        if ((n->Opcode & 0xff) != MODELNODE_OPCODE_GROUP || n->Data == NULL)
            continue;
        if (!gevrRemoteArmsNodeInArm(n))
            continue;
        for (int j = 0; j < 3; j++) {
            int idx;
            if (j == 1 && !(n->Opcode & 0x100))
                continue;
            if (j == 2 && !(n->Opcode & 0x200))
                continue;
            idx = n->Data->Group.MatrixIDs[j];
            if (idx >= 0 && idx < maxMatrices && !isArm[idx]) {
                isArm[idx] = 1;
                marked++;
            }
        }
    }
    return marked;
}

int gevrRemoteArmsCollectArmHubs(const Model *model, int16_t *hubOf, int maxMatrices)
{
    ModelNode *n;
    int visits = 0;
    int marked = 0;

    if (!hubOf || maxMatrices <= 0)
        return 0;
    for (int i = 0; i < maxMatrices; i++)
        hubOf[i] = -1;
    if (!model || !model->obj || !model->obj->RootNode)
        return 0;

    for (n = model->obj->RootNode; n != NULL && visits < 1024; n = raNextNode(n), visits++) {
        const ModelNode *root = NULL;
        int hub;

        if ((n->Opcode & 0xff) != MODELNODE_OPCODE_GROUP || n->Data == NULL || !gevrRemoteArmsNodeInArm(n))
            continue;
        /* the topmost arm joint above it: the shoulder its arm hangs from */
        for (const ModelNode *up = n; up != NULL; up = up->Parent) {
            if ((up->Opcode & 0xff) != MODELNODE_OPCODE_GROUP || up->Data == NULL)
                continue;
            if (!gevrRemoteArmsIsArmJoint(up->Data->Group.JointID))
                break;
            root = up;
        }
        if (!root)
            continue;
        hub = root->Data->Group.MatrixIDs[0];
        if (hub < 0 || hub >= maxMatrices)
            continue;
        for (int j = 0; j < 3; j++) {
            int idx;
            if (j == 1 && !(n->Opcode & 0x100))
                continue;
            if (j == 2 && !(n->Opcode & 0x200))
                continue;
            idx = n->Data->Group.MatrixIDs[j];
            if (idx >= 0 && idx < maxMatrices && hubOf[idx] < 0) {
                hubOf[idx] = (int16_t)hub;
                marked++;
            }
        }
    }
    return marked;
}

void gevrRemoteArmsCapPalette(const Mtxf *posed, Mtxf *out, int count, const int16_t *hubOf)
{
    if (!posed || !out || count <= 0)
        return;
    for (int i = 0; i < count; i++) {
        const int hub = hubOf ? hubOf[i] : -1;

        out[i] = posed[i];
        if (hub < 0 || hub >= count)
            continue;
        for (int r = 0; r < 3; r++)
            for (int c = 0; c < 3; c++)
                out[i].m[r][c] = posed[i].m[r][c] * GEVR_REMOTE_ARMS_CAP_SCALE;
        for (int c = 0; c < 3; c++)
            out[i].m[3][c] = posed[hub].m[3][c];
    }
}

/* ---- One frame for every floating hand (#423) ---- */

void gevrRemoteArmsMul(const Mtxf *a, const Mtxf *b, Mtxf *out)
{
    Mtxf r;
    for (int i = 0; i < 4; i++) {
        for (int j = 0; j < 4; j++) {
            r.m[i][j] = a->m[i][0] * b->m[0][j] + a->m[i][1] * b->m[1][j]
                      + a->m[i][2] * b->m[2][j] + a->m[i][3] * b->m[3][j];
        }
    }
    *out = r;
}

float gevrRemoteArmsDet3(const Mtxf *m)
{
    return m->m[0][0] * (m->m[1][1] * m->m[2][2] - m->m[1][2] * m->m[2][1])
         - m->m[0][1] * (m->m[1][0] * m->m[2][2] - m->m[1][2] * m->m[2][0])
         + m->m[0][2] * (m->m[1][0] * m->m[2][1] - m->m[1][1] * m->m[2][0]);
}

void gevrRemoteArmsGripPoint(const float fitCm[3], float out[3])
{
    /* bondview2.c gevrStereoGunMatrix: the model's origin at the grip plus
     * (fit right, fit up, 12 cm + fit back), its axes -right, up and -back at
     * GEVR_VIEWMODEL_CM a tenth of a cm a unit: this is the point on the grip */
    out[0] = fitCm[0] / GEVR_REMOTE_ARMS_VIEWMODEL_UNIT;
    out[1] = -fitCm[1] / GEVR_REMOTE_ARMS_VIEWMODEL_UNIT;
    out[2] = (GEVR_REMOTE_ARMS_GRIP_BACK_CM + fitCm[2]) / GEVR_REMOTE_ARMS_VIEWMODEL_UNIT;
}

void gevrRemoteArmsHandFrame(const float pos[3], const float right[3], const float up[3], const float back[3],
                             int physicalLeft, float unit, const float grip[3], Mtxf *out)
{
    memset(out, 0, sizeof(*out));
    for (int i = 0; i < 3; i++) {
        out->m[0][i] = (physicalLeft ? right[i] : -right[i]) * unit;   /* first person's left-handed mirror */
        out->m[1][i] = up[i] * unit;
        out->m[2][i] = -back[i] * unit;
    }
    for (int i = 0; i < 3; i++)
        out->m[3][i] = pos[i] - (grip[0] * out->m[0][i] + grip[1] * out->m[1][i] + grip[2] * out->m[2][i]);
    out->m[3][3] = 1.0f;
}

void gevrRemoteArmsSleeveSquash(const float axis[3], const float wrist[3], float length, float start, float end,
                                Mtxf *out)
{
    /* along the axis from the wrist end, [0, length] onto [start, end]; across it unchanged */
    const float f = length > 1e-6f ? (end - start) / length : 1.0f;
    const float wa = wrist[0] * axis[0] + wrist[1] * axis[1] + wrist[2] * axis[2];

    memset(out, 0, sizeof(*out));
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++)
            out->m[i][j] = (i == j ? 1.0f : 0.0f) + (f - 1.0f) * axis[i] * axis[j];
        out->m[3][i] = axis[i] * (start - (f - 1.0f) * wa);
    }
    out->m[3][3] = 1.0f;
}

void gevrRemoteArmsSeamMirror(const float plane[4], Mtxf *out)
{
    /* p' = p - 2 (n . p - d) n, n the plane's unit normal */
    const float len = sqrtf(plane[0] * plane[0] + plane[1] * plane[1] + plane[2] * plane[2]);
    float n[3];

    memset(out, 0, sizeof(*out));
    out->m[3][3] = 1.0f;
    if (!(len > 1e-6f)) {
        out->m[0][0] = out->m[1][1] = out->m[2][2] = 1.0f;
        return;
    }
    for (int i = 0; i < 3; i++)
        n[i] = plane[i] / len;
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++)
            out->m[i][j] = (i == j ? 1.0f : 0.0f) - 2.0f * n[i] * n[j];
        out->m[3][i] = 2.0f * (plane[3] / len) * n[i];
    }
}

void gevrRemoteArmsGunBase(const Mtxf *gunFit, float midY, const Mtxf *frame, float scale, Mtxf *out)
{
    Mtxf g;
    float len;

    gevrRemoteArmsMul(gunFit, frame, &g);
    if (gevrRemoteArmsDet3(&g) < 0.0f) {
        /* a left hand's frame is mirrored: the gun turned over across its own
         * middle instead (a mirrored gun would read backwards) */
        Mtxf flip;
        memset(&flip, 0, sizeof(flip));
        flip.m[0][0] = 1.0f;
        flip.m[1][1] = -1.0f;
        flip.m[2][2] = 1.0f;
        flip.m[3][1] = 2.0f * midY;
        flip.m[3][3] = 1.0f;
        gevrRemoteArmsMul(&flip, &g, &g);
    }
    /* the gun at the character's own scale about its middle (y = midY on its root):
     * only where and which way comes from the fit */
    {
        float pivot[3];
        for (int c = 0; c < 3; c++)
            pivot[c] = midY * g.m[1][c] + g.m[3][c];
        for (int r = 0; r < 3; r++) {
            len = sqrtf(g.m[r][0] * g.m[r][0] + g.m[r][1] * g.m[r][1] + g.m[r][2] * g.m[r][2]);
            for (int c = 0; c < 3; c++)
                g.m[r][c] = len > 1e-12f ? g.m[r][c] / len * scale : 0.0f;
        }
        for (int c = 0; c < 3; c++)
            g.m[3][c] = pivot[c] - midY * g.m[1][c];
    }
    *out = g;
}

/* ---- Runtime rendering & model management ---- */
#ifndef GEVR_REMOTE_ARMS_LOGIC_ONLY

#include <assets/animationtable_data.h>
#include "net/net_core.h"
#include "gevr_bean.h"
#include "gevr_gexmodel.h"
#include "gevr_pdanim.h"
#include "gevr_model.h"
#include "gevr_romlayout.h"
#include "gevr_look.h"
#include "model.h"
#include "objecthandler.h"
#include "chrobjdata.h"
#include "chr.h"
#include "player.h"
#include "bondview.h"
#include "gun.h"
#include "matrixmath.h"
#include "dyn.h"
#include "system.h"
#include "image.h"
#include "initanitable.h"
#include "gevr_remote_hands_data.h"
#include "gevr_remote_arms_cut.h"

extern int VrRemoteArms;
extern int VrGexGuns;
extern s32 g_gevrExtraPass;
extern s32 g_gevrHandPatchSkip;
extern GunModelFileRecord gitem_structs[];
extern LEVELID bossGetStageNum(void);
extern u16 get_player_mp_char_body(s32 player);
extern s32 fileGetBondForCurrentFolder(void);
extern s32 gevrCoopActive(void);
extern void sub_GAME_7F05E978(Model *model, s32 val);
extern void sub_GAME_7F05EA94(Model *model, s32 val);
extern void guRotateF(f32 mf[4][4], f32 a, f32 x, f32 y, f32 z);
extern char *get_ptr_item_text_call_line(ITEM_IDS item);
extern ModelFileHeader *get_ptr_weapon_model_header_line(ITEM_IDS weapon);

#define RA_WATCHARM_MODELSIZE 0x18000
#define RA_WATCHARM_BUFSIZE   0x30000
#define RA_WATCHARM_FRAME     20.0f
#define RA_WATCHARM_FACES     4     /* matrices 0-3: the hand and its watch's hands; the rest is the arm */

#define RA_SLEEVE_MODELSIZE   0x18000
#define RA_SLEEVE_BUFSIZE     0x48000
#define RA_SLEEVE_SWITCH      29    /* GwatchlaserZ's sleeves, one an outfit (raApplyCuff's order) */

#define RA_FIST_MODELSIZE     0x10000
#define RA_FIST_BUFSIZE       0x30000

#define RA_TASER_MODELSIZE    0x10000
#define RA_TASER_BUFSIZE      0x40000

#define RA_PPK_MODELSIZE      0x18000
#define RA_PPK_BUFSIZE        0x48000

#define RA_POINT_MODELSIZE    0x18000
#define RA_POINT_BUFSIZE      0x48000 /* gunfire.c GEVR_WATCHHAND_BUFSIZE */
#define RA_POINT_DLS          9

#define RA_GEX_MODELSIZE      0x20000
#define RA_GEX_BUFSIZE        0x50000
#define RA_GEX_SW_LEFT        0
#define RA_GEX_SW_RIGHT       1
#define RA_GEX_RHAND_ARM      1
#define RA_GEX_RHAND_WRIST    2
#define RA_GEX_LHAND_FIRST    17
#define RA_GEX_LHAND_ARM      17
#define RA_GEX_LHAND_WRIST    18
#define RA_GEX_LHAND_LAST     32
#define RA_GEX_OPEN_ANIM      1001
#define RA_GEX_FIST_ANIM      1055
#define RA_GEX_PALM_Z         50.0f

#define RA_VIEWMODEL_SCALE    GEVR_REMOTE_ARMS_VIEWMODEL_UNIT
#define RA_RW_WORDS           256

/* first person's grip fit for the PP7 by look, the defaults (vr_settings_defaults.c,
 * test_remote_hands_data.py checks): GoldenEye's VrGunOffX/Y/Z and Bean's VrGunOffPer[1][4],
 * cm right, up, back. The viewer's own Gun fit trims are theirs, not the remote player's. */
static const f32 s_raGripFit[2][3] = { { 2.74f, 1.94f, -12.35f }, { 2.9164f, -0.1001f, -13.1776f } };

typedef struct RemoteHandSlot {
    int valid;
    int mirror;
    int numMatrices;
    GevrRemoteHandModel kind;
    Model model;
    u32 rw[RA_RW_WORDS];
    Mtxf *mtx;
} RemoteHandSlot;

typedef struct RemoteChrSlot {
    ChrRecord *chr;
    Model *model;
    RenderPosView *posed;
    int active;
    int slot;
    GevrAvatarPose pose;
    float weight[3];
    RemoteHandSlot hand[2];
    RemoteHandSlot sleeve[2];
    RemoteHandSlot sleeveBack[2];   /* the sleeve's other half: itself mirrored across its cut */
    Mtxf frame[2];  /* each hand's frame this frame (gevrRemoteArmsHandFrame), for its gun too */
    int framed[2];
    int fit[2];     /* each hand's s_raHandFit row, -1 GE-X's own hand */
    float unit;     /* world units a PP7 model unit: the character's hand size (raRigHandUnit) */
    int unitMeasured; /* unit came from the rig, not first person's fallback */
    int hid;        /* the rig's arms were capped in this frame's draw (N64 joints or Bean skin) */
    Mtxf *capped;   /* this frame's capped palette (gevrRemoteArmsArmPalette), floats until the alpha pass */
    int cappedCount;
    int logged;     /* the last hand kinds logged + 1, 0 none (test_remote_arms_play.py) */
    int loggedDraw; /* the last drawn state logged + 1 */
    int loggedGun;  /* the hands whose gun was logged in the hand (bit per hand) */
} RemoteChrSlot;

static RemoteChrSlot s_slots[GEVR_MAX_PLAYERS];

/* Shared per-stage model assets */
static u8 *s_watchBuf;
static struct texpool s_watchPool;
static ModelFileHeader s_watchHdr;
static s32 s_watchStage = -1;
static s32 s_watchReady;

static u8 *s_fistBuf;
static struct texpool s_fistPool;
static ModelFileHeader s_fistHdr;
static s32 s_fistStage = -1;
static s32 s_fistReady;

static u8 *s_taserBuf;
static struct texpool s_taserPool;
static ModelFileHeader s_taserHdr;
static s32 s_taserStage = -1;
static s32 s_taserReady;

static u8 *s_ppkBuf;
static struct texpool s_ppkPool;
static ModelFileHeader s_ppkHdr;
static s32 s_ppkStage = -1;
static s32 s_ppkBean = -1;
static s32 s_ppkReady;

static u8 *s_pointBuf;
static struct texpool s_pointPool;
static ModelFileHeader s_pointHdr;
static s32 s_pointStage = -1;
static s32 s_pointReady;

static u8 *s_sleeveBuf;
static struct texpool s_sleevePool;
static ModelFileHeader s_sleeveHdr;
static s32 s_sleeveStage = -1;
static s32 s_sleeveReady;

static const u16 s_gexHandTextures[] = { 1273, 1921, 0 };
static u8 *s_gexBuf;
static struct texpool s_gexPool;
static ModelFileHeader s_gexHdr;
static s32 s_gexStage = -1;
static s32 s_gexReady;
static u64 s_gexIndexMask; /* bitmask of index finger JointIDs (right + left) */

/* ---- Math helpers (row-vector affine: out = a then b) ---- */

static void raMtxMul(const Mtxf *a, const Mtxf *b, Mtxf *out)
{
    Mtxf r;
    s32 i, j;
    for (i = 0; i < 4; i++) {
        for (j = 0; j < 4; j++) {
            r.m[i][j] = a->m[i][0] * b->m[0][j] + a->m[i][1] * b->m[1][j]
                      + a->m[i][2] * b->m[2][j] + a->m[i][3] * b->m[3][j];
        }
    }
    *out = r;
}

static s32 raMtxInvAffine(const Mtxf *m, Mtxf *out)
{
    f32 a = m->m[0][0], b = m->m[0][1], c = m->m[0][2];
    f32 d = m->m[1][0], e = m->m[1][1], f = m->m[1][2];
    f32 g = m->m[2][0], h = m->m[2][1], k = m->m[2][2];
    f32 det = a * (e * k - f * h) - b * (d * k - f * g) + c * (d * h - e * g);
    f32 id;
    s32 j;
    if (!isfinite(det) || fabsf(det) < 1e-12f)
        return 0;
    id = 1.0f / det;
    out->m[0][0] = (e * k - f * h) * id; out->m[0][1] = (c * h - b * k) * id; out->m[0][2] = (b * f - c * e) * id;
    out->m[1][0] = (f * g - d * k) * id; out->m[1][1] = (a * k - c * g) * id; out->m[1][2] = (c * d - a * f) * id;
    out->m[2][0] = (d * h - e * g) * id; out->m[2][1] = (b * g - a * h) * id; out->m[2][2] = (a * e - b * d) * id;
    for (j = 0; j < 3; j++) {
        out->m[3][j] = -(m->m[3][0] * out->m[0][j] + m->m[3][1] * out->m[1][j] + m->m[3][2] * out->m[2][j]);
    }
    out->m[0][3] = out->m[1][3] = out->m[2][3] = 0.0f;
    out->m[3][3] = 1.0f;
    return 1;
}

static void raMtxPoint(const Mtxf *m, const f32 p[3], f32 out[3])
{
    for (s32 i = 0; i < 3; i++) {
        out[i] = p[0] * m->m[0][i] + p[1] * m->m[1][i] + p[2] * m->m[2][i] + m->m[3][i];
    }
}

/* ---- Remote player sleeve / cuff selection ---- */

extern s32 gevrBodyCuff(s32 body);   /* bondview2.c: the sleeve GoldenEye made for a body, or -1 */

static void raApplyCuff(Model *model, ModelFileHeader *header, s32 switchindex, s32 slot)
{
    s32 hands, body, bodyCuff, missionBond, cuff, local, index;
    ModelNode **switches;
    ModelNode **base;
    s32 *rwdata;

    if (!model || !header || !header->Switches || switchindex < 0 || switchindex >= header->numSwitches)
        return;

    hands = gevrLookHands(slot);
    body = (s32)get_player_mp_char_body(slot);
    bodyCuff = gevrBodyCuff(body);
    missionBond = g_CurrentPlayer != NULL ? g_CurrentPlayer->bondtype : CUFF_BLUE;
    cuff = gevrRemoteArmsResolveCuff(hands, bodyCuff, gevrCoopActive() ? 1 : 0, missionBond);
    local = fileGetBondForCurrentFolder();
    switches = header->Switches;
    base = &switches[switchindex];

    if (base[0] != NULL && (base[0]->Opcode & 0xff) == MODELNODE_OPCODE_SWITCH) {
        rwdata = (s32 *)modelGetNodeRwData(model, base[0]);
        *rwdata = (cuff == CUFF_BOILER);
    }
    index = switchindex + 1;
    if (index < header->numSwitches && base[1] != NULL && (base[1]->Opcode & 0xff) == MODELNODE_OPCODE_SWITCH) {
        rwdata = (s32 *)modelGetNodeRwData(model, base[1]);
        *rwdata = (cuff == CUFF_BROSNAN || cuff == CUFF_DALTON || cuff == CUFF_MOORE
                   || (cuff == CUFF_FOLDER && local != 1));
    }
    index = switchindex + 2;
    if (index < header->numSwitches && base[2] != NULL && (base[2]->Opcode & 0xff) == MODELNODE_OPCODE_SWITCH) {
        rwdata = (s32 *)modelGetNodeRwData(model, base[2]);
        *rwdata = (cuff == CUFF_CONNERY || (cuff == CUFF_FOLDER && local == 1));
    }
    index = switchindex + 3;
    if (index < header->numSwitches && base[3] != NULL && (base[3]->Opcode & 0xff) == MODELNODE_OPCODE_SWITCH) {
        rwdata = (s32 *)modelGetNodeRwData(model, base[3]);
        *rwdata = (cuff == CUFF_BLUE);
    }
    index = switchindex + 4;
    if (index < header->numSwitches && base[4] != NULL && (base[4]->Opcode & 0xff) == MODELNODE_OPCODE_SWITCH) {
        rwdata = (s32 *)modelGetNodeRwData(model, base[4]);
        *rwdata = (cuff == CUFF_JUNGLE);
    }
    index = switchindex + 5;
    if (index < header->numSwitches && base[5] != NULL && (base[5]->Opcode & 0xff) == MODELNODE_OPCODE_SWITCH) {
        rwdata = (s32 *)modelGetNodeRwData(model, base[5]);
        *rwdata = (cuff == CUFF_SNOW);
    }
}

/* ---- Private model loaders (per stage) ---- */

/* A floating hand's private load: Bean lays the release's hand out without the
 * forearm it carries past the shared sleeve's start (gevrBeanSetArmCut) */
static void raLoadHand(ModelFileHeader *hdr, s8 *name, u8 *buf, s32 size, struct texpool *pool, int fit)
{
    float plane[4];

    gevrRemoteArmsCutPlane(fit, plane);
    gevrBeanSetArmCut(plane);
    load_object_fill_header(hdr, (u8 *)name, buf, size, pool);
    gevrBeanSetArmCut(NULL);
}

/* a model's own lists that would stick out of the shared sleeve (the fist's sleeve:
 * tools/gevr_remote_hands.py measures them, by their vertex counts) */
static void raHideOwnSleeve(ModelFileHeader *hdr, int fit)
{
    for (ModelNode *n = hdr->RootNode; n != NULL; n = raNextNode(n)) {
        if ((n->Opcode & 0xff) != MODELNODE_OPCODE_DL || !n->Data)
            continue;
        for (int k = 0; k < 2; k++) {
            if (s_raHandHide[fit][k] != 0 && n->Data->DisplayList.numVertices == s_raHandHide[fit][k]) {
                n->Data->DisplayList.Primary = NULL;
                n->Data->DisplayList.Secondary = NULL;
            }
        }
    }
}

static s32 raLoadWatchArm(void)
{
    ModelFileHeader *tmpl;
    s8 *name;
    LEVELID stage = bossGetStageNum();

    if (s_watchStage == stage)
        return s_watchReady;
    if (s_watchHdr.RootNode != NULL)
        gevrBeanForgetModel(&s_watchHdr);
    s_watchReady = FALSE;
    s_watchStage = stage;

    tmpl = get_ptr_weapon_model_header_line(ITEM_SUIT_LF_HAND);
    name = get_ptr_item_text_call_line(ITEM_SUIT_LF_HAND);
    if (!tmpl || !name)
        return FALSE;
    if (!s_watchBuf && (s_watchBuf = malloc(RA_WATCHARM_BUFSIZE)) == NULL)
        return FALSE;

    s_watchHdr = *tmpl;
    texInitPool(&s_watchPool, s_watchBuf + RA_WATCHARM_MODELSIZE, RA_WATCHARM_BUFSIZE - RA_WATCHARM_MODELSIZE);
    raLoadHand(&s_watchHdr, name, s_watchBuf, RA_WATCHARM_MODELSIZE, &s_watchPool, RA_FIT_WATCHARM);
    modelCalculateRwDataLen(&s_watchHdr);
    if (!s_watchHdr.RootNode || (u32)s_watchHdr.numRecords > RA_RW_WORDS || s_watchHdr.numMatrices < 4
        || s_watchHdr.numSwitches < 4 || !s_watchHdr.Switches) {
        return FALSE;
    }
    raHideOwnSleeve(&s_watchHdr, RA_FIT_WATCHARM);
    s_watchReady = TRUE;
    return TRUE;
}

static s32 raLoadFist(void)
{
    ModelFileHeader *tmpl;
    s8 *name;
    LEVELID stage = bossGetStageNum();

    if (s_fistStage == stage)
        return s_fistReady;
    if (s_fistHdr.RootNode != NULL)
        gevrBeanForgetModel(&s_fistHdr);
    s_fistReady = FALSE;
    s_fistStage = stage;

    tmpl = gitem_structs[ITEM_FIST].item_header;
    name = (s8 *)gitem_structs[ITEM_FIST].item_file_name;
    if (!tmpl || !name)
        return FALSE;
    if (!s_fistBuf && (s_fistBuf = malloc(RA_FIST_BUFSIZE)) == NULL)
        return FALSE;

    s_fistHdr = *tmpl;
    texInitPool(&s_fistPool, s_fistBuf + RA_FIST_MODELSIZE, RA_FIST_BUFSIZE - RA_FIST_MODELSIZE);
    raLoadHand(&s_fistHdr, name, s_fistBuf, RA_FIST_MODELSIZE, &s_fistPool, RA_FIT_FIST);
    modelCalculateRwDataLen(&s_fistHdr);
    if (!s_fistHdr.RootNode || s_fistHdr.numMatrices <= 0 || (u32)s_fistHdr.numRecords > RA_RW_WORDS)
        return FALSE;

    raHideOwnSleeve(&s_fistHdr, RA_FIT_FIST);
    s_fistReady = TRUE;
    return TRUE;
}

static void raHideUnswitchedDls(ModelNode *node)
{
    while (node != NULL) {
        u32 op = node->Opcode & 0xff;
        if ((op == MODELNODE_OPCODE_DL
             && (node->Parent == NULL || (node->Parent->Opcode & 0xff) != MODELNODE_OPCODE_SWITCH))
            || op == MODELNODE_OPCODE_DLCOLLISION) {
            if (op == MODELNODE_OPCODE_DL) {
                node->Data->DisplayList.Primary = NULL;
                node->Data->DisplayList.Secondary = NULL;
            } else {
                node->Data->DisplayListCollisions.Primary = NULL;
                node->Data->DisplayListCollisions.Secondary = NULL;
            }
        }
        node = raNextNode(node);
    }
}

static s32 raLoadTaserHand(void)
{
    ModelFileHeader *tmpl;
    s8 *name;
    LEVELID stage = bossGetStageNum();

    if (s_taserStage == stage)
        return s_taserReady;
    if (s_taserHdr.RootNode != NULL)
        gevrBeanForgetModel(&s_taserHdr);
    s_taserReady = FALSE;
    s_taserStage = stage;

    if (GEVR_ITEM_AS(ITEM_TASER) != ITEM_TASER)
        return FALSE;
    tmpl = gitem_structs[ITEM_TASER].item_header;
    name = (s8 *)gitem_structs[ITEM_TASER].item_file_name;
    if (!tmpl || !name)
        return FALSE;
    if (!s_taserBuf && (s_taserBuf = malloc(RA_TASER_BUFSIZE)) == NULL)
        return FALSE;

    s_taserHdr = *tmpl;
    texInitPool(&s_taserPool, s_taserBuf + RA_TASER_MODELSIZE, RA_TASER_BUFSIZE - RA_TASER_MODELSIZE);
    raLoadHand(&s_taserHdr, name, s_taserBuf, RA_TASER_MODELSIZE, &s_taserPool, RA_FIT_TASER);
    modelCalculateRwDataLen(&s_taserHdr);
    if (!s_taserHdr.RootNode || s_taserHdr.numMatrices <= 0 || (u32)s_taserHdr.numRecords > RA_RW_WORDS)
        return FALSE;

    raHideUnswitchedDls(s_taserHdr.RootNode);
    raHideOwnSleeve(&s_taserHdr, RA_FIT_TASER);
    s_taserReady = TRUE;
    return TRUE;
}

/* the PP7's hand: switches 8-13, and with Bean switch 35 too: GoldenEye shows
 * them together (gun.c sub_GAME_7F05E978) and Bean draws its hand on them */
static s32 raPpkHandNode(const ModelFileHeader *header, ModelNode *node, s32 bean)
{
    for (; node != NULL; node = node->Parent) {
        for (s32 s = 8; s <= 13 && s < header->numSwitches; s++) {
            if (header->Switches[s] != NULL && node == header->Switches[s])
                return TRUE;
        }
        if (bean && header->numSwitches > 35 && header->Switches[35] != NULL && node == header->Switches[35])
            return TRUE;
    }
    return FALSE;
}

static s32 raLoadPpkHand(void)
{
    ModelFileHeader *tmpl;
    ModelNode *node;
    s8 *name;
    s32 kept = 0;
    const s32 bean = gevrBeanIsEnabled() ? 1 : 0;
    LEVELID stage = bossGetStageNum();

    if (s_ppkStage == stage && s_ppkBean == bean)
        return s_ppkReady;
    if (s_ppkHdr.RootNode != NULL)
        gevrBeanForgetModel(&s_ppkHdr);
    s_ppkReady = FALSE;
    s_ppkStage = stage;
    s_ppkBean = bean;

    if (GEVR_ITEM_AS(ITEM_WPPK) != ITEM_WPPK)
        return FALSE;
    tmpl = gitem_structs[ITEM_WPPK].item_header;
    name = (s8 *)gitem_structs[ITEM_WPPK].item_file_name;
    if (!tmpl || !name)
        return FALSE;
    if (!s_ppkBuf && (s_ppkBuf = malloc(RA_PPK_BUFSIZE)) == NULL)
        return FALSE;

    s_ppkHdr = *tmpl;
    texInitPool(&s_ppkPool, s_ppkBuf + RA_PPK_MODELSIZE, RA_PPK_BUFSIZE - RA_PPK_MODELSIZE);
    raLoadHand(&s_ppkHdr, name, s_ppkBuf, RA_PPK_MODELSIZE, &s_ppkPool, RA_FIT_PPK);
    modelCalculateRwDataLen(&s_ppkHdr);
    if (!s_ppkHdr.RootNode || s_ppkHdr.numMatrices <= 0 || (u32)s_ppkHdr.numRecords > RA_RW_WORDS)
        return FALSE;

    for (node = s_ppkHdr.RootNode; node != NULL; node = raNextNode(node)) {
        if ((node->Opcode & 0xff) != MODELNODE_OPCODE_DL)
            continue;
        if (raPpkHandNode(&s_ppkHdr, node, bean)) {
            kept++;
        } else {
            node->Data->DisplayList.Primary = NULL;
            node->Data->DisplayList.Secondary = NULL;
        }
    }
    if (kept == 0)
        return FALSE;
    raHideOwnSleeve(&s_ppkHdr, RA_FIT_PPK);
    s_ppkReady = TRUE;
    return TRUE;
}

static s32 raLoadPointHand(void)
{
    ModelFileHeader *tmpl;
    ModelFileHeader *prevGripHdr;
    s8 *name;
    ModelNode *node;
    ModelNode *lists[RA_POINT_DLS];
    ModelNode *left = NULL, *palm = NULL, *finger = NULL;
    s32 dls = 0;
    LEVELID stage = bossGetStageNum();

    if (s_pointStage == stage)
        return s_pointReady;
    if (s_pointHdr.RootNode != NULL)
        gevrBeanForgetModel(&s_pointHdr);
    s_pointReady = FALSE;
    s_pointStage = stage;

    if (GEVR_ITEM_AS(ITEM_WATCHLASER) != ITEM_WATCHLASER)
        return FALSE;
    tmpl = gitem_structs[ITEM_WATCHLASER].item_header;
    name = (s8 *)gitem_structs[ITEM_WATCHLASER].item_file_name;
    if (!tmpl || !name)
        return FALSE;
    if (!s_pointBuf && (s_pointBuf = malloc(RA_POINT_BUFSIZE)) == NULL)
        return FALSE;

    s_pointHdr = *tmpl;
    texInitPool(&s_pointPool, s_pointBuf + RA_POINT_MODELSIZE, RA_POINT_BUFSIZE - RA_POINT_MODELSIZE);
    prevGripHdr = gevrModelWatchGripHeader;
    gevrModelWatchGripHeader = &s_pointHdr;
    raLoadHand(&s_pointHdr, name, s_pointBuf, RA_POINT_MODELSIZE, &s_pointPool, RA_FIT_POINT);
    gevrModelWatchGripHeader = prevGripHdr;
    modelCalculateRwDataLen(&s_pointHdr);
    if (!s_pointHdr.RootNode || s_pointHdr.numMatrices <= 0 || (u32)s_pointHdr.numRecords > RA_RW_WORDS)
        return FALSE;

    for (node = s_pointHdr.RootNode; node != NULL; node = raNextNode(node)) {
        if ((node->Opcode & 0xff) == MODELNODE_OPCODE_DL) {
            if (dls < RA_POINT_DLS)
                lists[dls] = node;
            dls++;
        }
    }
    if (dls != RA_POINT_DLS)
        return FALSE;

    for (s32 i = 0; i < RA_POINT_DLS; i++) {
        switch (lists[i]->Data->DisplayList.numVertices) {
            case 566: if (left) return FALSE; left = lists[i]; break;
            case 886: if (palm) return FALSE; palm = lists[i]; break;
            case 104: if (finger) return FALSE; finger = lists[i]; break;
            default: break;
        }
    }
    if (!left || !palm || !finger)
        return FALSE;
    for (s32 i = 0; i < RA_POINT_DLS; i++) {
        if (lists[i] != palm && lists[i] != finger) {
            lists[i]->Data->DisplayList.Primary = NULL;
            lists[i]->Data->DisplayList.Secondary = NULL;
        }
    }
    raHideOwnSleeve(&s_pointHdr, RA_FIT_POINT);
    s_pointReady = TRUE;
    return TRUE;
}

/* The one sleeve every floating hand wears: the watch laser's (switches 29-34, one
 * an outfit), alone in its own load. Its arm is laid on the PP7 hand
 * (s_raHandFit[RA_FIT_SLEEVEARM]), so it sits where a PP7 hand's would. */
static s32 raSleeveNode(const ModelFileHeader *header, ModelNode *node)
{
    for (; node != NULL; node = node->Parent) {
        for (s32 s = RA_SLEEVE_SWITCH; s < RA_SLEEVE_SWITCH + 6 && s < header->numSwitches; s++) {
            if (header->Switches[s] != NULL && node == header->Switches[s])
                return TRUE;
        }
    }
    return FALSE;
}

static s32 raLoadSleeve(void)
{
    ModelFileHeader *tmpl;
    s8 *name;
    s32 kept = 0;
    LEVELID stage = bossGetStageNum();

    if (s_sleeveStage == stage)
        return s_sleeveReady;
    if (s_sleeveHdr.RootNode != NULL)
        gevrBeanForgetModel(&s_sleeveHdr);
    s_sleeveReady = FALSE;
    s_sleeveStage = stage;

    if (GEVR_ITEM_AS(ITEM_WATCHLASER) != ITEM_WATCHLASER)
        return FALSE;
    tmpl = gitem_structs[ITEM_WATCHLASER].item_header;
    name = (s8 *)gitem_structs[ITEM_WATCHLASER].item_file_name;
    if (!tmpl || !name)
        return FALSE;
    if (!s_sleeveBuf && (s_sleeveBuf = malloc(RA_SLEEVE_BUFSIZE)) == NULL)
        return FALSE;

    s_sleeveHdr = *tmpl;
    texInitPool(&s_sleevePool, s_sleeveBuf + RA_SLEEVE_MODELSIZE, RA_SLEEVE_BUFSIZE - RA_SLEEVE_MODELSIZE);
    load_object_fill_header(&s_sleeveHdr, (u8 *)name, s_sleeveBuf, RA_SLEEVE_MODELSIZE, &s_sleevePool);
    modelCalculateRwDataLen(&s_sleeveHdr);
    if (!s_sleeveHdr.RootNode || s_sleeveHdr.numMatrices <= 0 || (u32)s_sleeveHdr.numRecords > RA_RW_WORDS
        || s_sleeveHdr.numSwitches < RA_SLEEVE_SWITCH + 6 || !s_sleeveHdr.Switches)
        return FALSE;

    for (ModelNode *node = s_sleeveHdr.RootNode; node != NULL; node = raNextNode(node)) {
        if ((node->Opcode & 0xff) != MODELNODE_OPCODE_DL)
            continue;
        if (raSleeveNode(&s_sleeveHdr, node)) {
            kept++;
        } else {
            node->Data->DisplayList.Primary = NULL;
            node->Data->DisplayList.Secondary = NULL;
        }
    }
    if (kept == 0)
        return FALSE;
    s_sleeveReady = TRUE;
    return TRUE;
}

/* Measure which finger chain under a GE-X wrist is the index finger:
 * the 2-bone chain is the thumb, and the 3-bone chain whose knuckle sits
 * closest to the thumb's knuckle is the index finger. */
static int raChainLen(ModelNode *root)
{
    int len = 0;
    ModelNode *cur = root;
    while (cur != NULL && len < 8) {
        if ((cur->Opcode & 0xff) == MODELNODE_OPCODE_GROUP)
            len++;
        ModelNode *nextGroup = NULL;
        for (ModelNode *c = cur->Child; c != NULL; c = c->Next) {
            if ((c->Opcode & 0xff) == MODELNODE_OPCODE_GROUP) {
                nextGroup = c;
                break;
            }
        }
        cur = nextGroup;
    }
    return len;
}

static u64 raFindGexIndexJoints(ModelFileHeader *hdr)
{
    u64 mask = 0;
    for (int side = 0; side < 2; side++) {
        int wristJoint = side == 0 ? RA_GEX_RHAND_WRIST : RA_GEX_LHAND_WRIST;
        ModelNode *wrist = NULL;
        for (ModelNode *n = hdr->RootNode; n != NULL; n = raNextNode(n)) {
            if ((n->Opcode & 0xff) == MODELNODE_OPCODE_GROUP && n->Data
                && n->Data->Group.JointID == wristJoint) {
                wrist = n;
                break;
            }
        }
        if (!wrist)
            continue;
        ModelNode *thumb = NULL;
        for (ModelNode *c = wrist->Child; c != NULL; c = c->Next) {
            if ((c->Opcode & 0xff) == MODELNODE_OPCODE_GROUP && raChainLen(c) == 2) {
                thumb = c;
                break;
            }
        }
        if (!thumb)
            continue;
        ModelNode *bestIdx = NULL;
        f32 bestDist2 = 1e30f;
        for (ModelNode *c = wrist->Child; c != NULL; c = c->Next) {
            if (c == thumb || (c->Opcode & 0xff) != MODELNODE_OPCODE_GROUP || raChainLen(c) < 3)
                continue;
            f32 dx = c->Data->Group.Origin.x - thumb->Data->Group.Origin.x;
            f32 dy = c->Data->Group.Origin.y - thumb->Data->Group.Origin.y;
            f32 dz = c->Data->Group.Origin.z - thumb->Data->Group.Origin.z;
            f32 d2 = dx * dx + dy * dy + dz * dz;
            if (d2 < bestDist2) {
                bestDist2 = d2;
                bestIdx = c;
            }
        }
        for (ModelNode *cur = bestIdx; cur != NULL;) {
            if ((cur->Opcode & 0xff) == MODELNODE_OPCODE_GROUP && cur->Data) {
                int jid = cur->Data->Group.JointID;
                if (jid >= 0 && jid < 64)
                    mask |= (1ULL << jid);
            }
            ModelNode *nextGroup = NULL;
            for (ModelNode *c = cur->Child; c != NULL; c = c->Next) {
                if ((c->Opcode & 0xff) == MODELNODE_OPCODE_GROUP) {
                    nextGroup = c;
                    break;
                }
            }
            cur = nextGroup;
        }
    }
    return mask;
}

static s32 raLoadGexHand(void)
{
    const s32 parts[2] = { 53, 54 };
    ModelFileHeader *tmpl;
    const char *carrier;
    u32 len = 0;
    u16 mtx = 0, tex = 0;
    LEVELID stage = bossGetStageNum();

    if (s_gexStage == stage)
        return s_gexReady;
    s_gexReady = FALSE;
    s_gexStage = stage;
    s_gexIndexMask = 0;

    if (gevrRomIsVariant() || gevrPdAnimNumFrames(RA_GEX_OPEN_ANIM) <= 0)
        return FALSE;
    tmpl = gitem_structs[ITEM_AK47].item_header;
    carrier = (const char *)gitem_structs[ITEM_AK47].item_file_name;
    if (!tmpl || !carrier)
        return FALSE;
    if (!s_gexBuf && (s_gexBuf = malloc(RA_GEX_BUFSIZE)) == NULL)
        return FALSE;

    gevrGexPendingFile = gevrGexBuildModel("Ghand_jowetsuitZ", 2, parts, s_gexHandTextures, &len, &mtx, &tex);
    if (!gevrGexPendingFile)
        return FALSE;
    gevrGexPendingLen = len;
    s_gexHdr = *tmpl;
    s_gexHdr.numSwitches = 2;
    s_gexHdr.numMatrices = mtx;
    s_gexHdr.numtextures = tex;
    g_gevrHandPatchSkip = TRUE;
    texInitPool(&s_gexPool, s_gexBuf + RA_GEX_MODELSIZE, RA_GEX_BUFSIZE - RA_GEX_MODELSIZE);
    load_object_fill_header(&s_gexHdr, (u8 *)carrier, s_gexBuf, RA_GEX_MODELSIZE, &s_gexPool);
    free(gevrGexPendingFile);
    gevrGexPendingFile = NULL;
    gevrGexPendingLen = 0;
    g_gevrHandPatchSkip = FALSE;
    modelCalculateRwDataLen(&s_gexHdr);

    if (!s_gexHdr.RootNode || (u32)s_gexHdr.numRecords > RA_RW_WORDS
        || s_gexHdr.numMatrices <= RA_GEX_LHAND_LAST || s_gexHdr.numMatrices > 64
        || !s_gexHdr.Switches || !s_gexHdr.Switches[RA_GEX_SW_LEFT] || !s_gexHdr.Switches[RA_GEX_SW_RIGHT]) {
        return FALSE;
    }
    s_gexIndexMask = raFindGexIndexJoints(&s_gexHdr);
    s_gexReady = TRUE;
    return TRUE;
}

/* ---- Hand posing helpers (all build world-space matrices, then multiply by w2v) ---- */

static void raPoseGexWalk(ModelFileHeader *hdr, Mtxf *rwmtx, f32 gripAmt, f32 idxAmt)
{
    Mtxf ident;
    ModelNode *node = hdr->RootNode;
    matrix_4x4_set_identity(&ident);

    while (node != NULL) {
        if ((node->Opcode & 0xff) == MODELNODE_OPCODE_GROUP && node->Data) {
            ModelRoData_GroupRecord *group = &node->Data->Group;
            ModelNode *up = node->Parent;
            const Mtxf *parent = &ident;

            while (up != NULL && (up->Opcode & 0xff) != MODELNODE_OPCODE_GROUP)
                up = up->Parent;
            if (up != NULL && up->Data->Group.MatrixID0 >= 0 && up->Data->Group.MatrixID0 < hdr->numMatrices)
                parent = &rwmtx[up->Data->Group.MatrixID0];

            if (group->MatrixID0 >= 0 && group->MatrixID0 < hdr->numMatrices) {
                f32 rot[3] = { 0, 0, 0 }, trans[3] = { 0, 0, 0 }, scale[3] = { 1, 1, 1 };
                f32 pos[3];
                Mtxf offset;
                int jid = group->JointID;

                gevrPdAnimPart(RA_GEX_OPEN_ANIM, 0, jid, rot, trans, scale);
                if ((jid > RA_GEX_RHAND_WRIST && jid < RA_GEX_LHAND_FIRST)
                    || (jid > RA_GEX_LHAND_WRIST && jid <= RA_GEX_LHAND_LAST)) {
                    f32 amt = (jid >= 0 && jid < 64 && (s_gexIndexMask & (1ULL << jid))) ? idxAmt : gripAmt;
                    if (amt > 0.01f) {
                        f32 rot1[3], trans1[3], scale1[3];
                        if (gevrPdAnimPart(RA_GEX_FIST_ANIM, 0, jid, rot1, trans1, scale1)) {
                            for (int i = 0; i < 3; i++) {
                                f32 d = rot1[i] - rot[i];
                                if (d > M_PI_F) d -= 2.0f * M_PI_F;
                                else if (d < -M_PI_F) d += 2.0f * M_PI_F;
                                rot[i] += d * amt;
                            }
                        }
                    }
                }
                if (up == NULL) {
                    pos[0] = trans[0]; pos[1] = trans[1]; pos[2] = trans[2];
                } else {
                    pos[0] = trans[0] + group->Origin.x;
                    pos[1] = trans[1] + group->Origin.y;
                    pos[2] = trans[2] + group->Origin.z;
                }
                gevrPdMtxRotTrans(rot, pos, offset.m);
                matrix_4x4_multiply((Mtxf *)parent, &offset, &rwmtx[group->MatrixID0]);
            }
        }
        node = raNextNode(node);
    }
}

static int raPrepareGexHand(RemoteHandSlot *hs, int physicalLeft, int hasWeapon, uint8_t gesture,
                            const f32 palmW[3], const f32 right[3], const f32 up[3], const f32 back[3],
                            f32 unit, const Mtxf *w2v)
{
    Mtxf rest[64], worldM[64], base;
    Mtxf *viewM;
    f32 gripAmt = gevrPoseGestureGrip(gesture);
    f32 trigAmt = gevrPoseGestureTrigger(gesture);
    f32 palmLocal[3] = { 0.0f, 0.0f, RA_GEX_PALM_Z };
    f32 curPalm[3];
    s32 n, i, j;

    if (!raLoadGexHand())
        return 0;

    if (hasWeapon) {
        if (gripAmt < 0.85f) gripAmt = 0.85f;
        if (trigAmt < 0.55f) trigAmt = 0.55f;
    }

    n = s_gexHdr.numMatrices;
    raPoseGexWalk(&s_gexHdr, rest, gripAmt, trigAmt);

    /* GE-X's hand is a first-person model too: at the character's hand size */
    for (i = 0; i < 3; i++) {
        base.m[0][i] = -right[i] * unit;
        base.m[1][i] = up[i] * unit;
        base.m[2][i] = -back[i] * unit;
        base.m[3][i] = palmW[i];
    }
    base.m[0][3] = base.m[1][3] = base.m[2][3] = 0.0f;
    base.m[3][3] = 1.0f;

    if (!physicalLeft) {
        for (j = 0; j < n; j++)
            raMtxMul(&rest[j], &base, &worldM[j]);
        raMtxPoint(&worldM[RA_GEX_RHAND_WRIST], palmLocal, curPalm);
        for (j = 0; j < n; j++) {
            for (i = 0; i < 3; i++)
                worldM[j].m[3][i] += palmW[i] - curPalm[i];
        }
    } else {
        /* Mirror the right wrist across model X into a true unmirrored left wrist,
         * then attach the native left hand chain (joints 17..32). */
        Mtxf mx, a, wantLeftModel, targetLeft, invLeft, rel;
        matrix_4x4_set_identity(&mx);
        mx.m[0][0] = -1.0f;
        raMtxMul(&rest[RA_GEX_RHAND_WRIST], &mx, &a);
        raMtxMul(&mx, &a, &wantLeftModel);
        raMtxMul(&wantLeftModel, &base, &targetLeft);
        if (!raMtxInvAffine(&rest[RA_GEX_LHAND_WRIST], &invLeft))
            return 0;
        for (j = 0; j < n; j++) {
            if (j >= RA_GEX_LHAND_FIRST && j <= RA_GEX_LHAND_LAST) {
                raMtxMul(&rest[j], &invLeft, &rel);
                raMtxMul(&rel, &targetLeft, &worldM[j]);
            } else {
                worldM[j] = targetLeft;
            }
        }
        raMtxPoint(&worldM[RA_GEX_LHAND_WRIST], palmLocal, curPalm);
        for (j = RA_GEX_LHAND_FIRST; j <= RA_GEX_LHAND_LAST; j++) {
            for (i = 0; i < 3; i++)
                worldM[j].m[3][i] += palmW[i] - curPalm[i];
        }
    }

    viewM = (Mtxf *)dynAllocate(n * (s32)sizeof(Mtxf));
    if (!viewM)
        return 0;
    for (j = 0; j < n; j++)
        matrix_4x4_multiply_homogeneous((Mtxf *)w2v, &worldM[j], &viewM[j]);

    modelInit(&hs->model, &s_gexHdr, (s32 *)hs->rw);
    for (i = 0; i < s_gexHdr.numSwitches; i++) {
        s32 *vis = s_gexHdr.Switches[i] != NULL ? (s32 *)modelGetNodeRwData(&hs->model, s_gexHdr.Switches[i]) : NULL;
        if (vis)
            *vis = (i == (physicalLeft ? RA_GEX_SW_LEFT : RA_GEX_SW_RIGHT));
    }
    hs->model.render_pos = (RenderPosView *)viewM;
    hs->mtx = viewM;
    hs->numMatrices = n;
    hs->mirror = 0;
    hs->kind = GEVR_RHAND_GEX;
    hs->valid = 1;
    return 1;
}

/* a table entry (gevr_remote_hands_data.h) as a matrix */
static void raFitMtx(const float rows[4][3], Mtxf *out)
{
    memset(out, 0, sizeof(*out));
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 3; c++)
            out->m[r][c] = rows[r][c];
    out->m[3][3] = 1.0f;
}

/* A first-person model posed rigidly by A (its coordinates, every group's origin
 * summed with the root's, as model.c poses it in first person, to world): each
 * matrix at its group's place, then world to view. */
static Mtxf *raPoseModel(const ModelFileHeader *hdr, const Mtxf *A, const Mtxf *w2v, Mtxf *viewA)
{
    const s32 n = hdr->numMatrices;
    Mtxf *rwmtx = (Mtxf *)dynAllocate(n * (s32)sizeof(Mtxf));

    if (!rwmtx)
        return NULL;
    matrix_4x4_multiply_homogeneous((Mtxf *)w2v, (Mtxf *)A, viewA);
    for (s32 j = 0; j < n; j++)
        matrix_4x4_copy(viewA, &rwmtx[j]);
    for (ModelNode *node = hdr->RootNode; node != NULL; node = raNextNode(node)) {
        if ((node->Opcode & 0xff) != MODELNODE_OPCODE_GROUP)
            continue;
        s32 idx = node->Data->Group.MatrixID0;
        f32 acc[3] = { 0.0f, 0.0f, 0.0f };
        for (ModelNode *up = node; up != NULL; up = up->Parent) {
            if ((up->Opcode & 0xff) == MODELNODE_OPCODE_GROUP) {
                acc[0] += up->Data->Group.Origin.x;
                acc[1] += up->Data->Group.Origin.y;
                acc[2] += up->Data->Group.Origin.z;
            }
        }
        if (idx >= 0 && idx < n) {
            for (s32 k = 0; k < 3; k++) {
                rwmtx[idx].m[3][k] = acc[0] * viewA->m[0][k] + acc[1] * viewA->m[1][k]
                                   + acc[2] * viewA->m[2][k] + viewA->m[3][k];
            }
        }
    }
    return rwmtx;
}

static void raFinishHand(RemoteHandSlot *hs, ModelFileHeader *hdr, Mtxf *rwmtx, const Mtxf *A,
                         GevrRemoteHandModel kind)
{
    hs->model.render_pos = (RenderPosView *)rwmtx;
    hs->mtx = rwmtx;
    hs->numMatrices = hdr->numMatrices;
    hs->mirror = gevrRemoteArmsDet3(A) < 0.0f;
    hs->kind = kind;
    hs->valid = 1;
}

static void raSwitchesOff(Model *model, ModelFileHeader *hdr, s32 first, s32 count)
{
    for (s32 i = first; i < first + count && i < hdr->numSwitches; i++) {
        if (hdr->Switches[i] != NULL && (hdr->Switches[i]->Opcode & 0xff) == MODELNODE_OPCODE_SWITCH) {
            ModelRwData_SwitchRecord *sw = (ModelRwData_SwitchRecord *)modelGetNodeRwData(model, hdr->Switches[i]);
            if (sw)
                sw->visible = FALSE;
        }
    }
}

static int raPrepareWatchArm(RemoteHandSlot *hs, const Mtxf *frame, const Mtxf *w2v)
{
    ModelRenderData rd;
    Mtxf ident, fit, A, sq;
    Mtxf *matrices;
    Mtxf handM;
    f32 end[3], endW[3];
    s32 n, i;
    int mirror;

    if (!raLoadWatchArm())
        return 0;
    n = s_watchHdr.numMatrices;
    matrices = (Mtxf *)dynAllocate(n * (s32)sizeof(Mtxf));
    if (!matrices)
        return 0;

    animInit(&hs->model, &s_watchHdr, hs->rw);
    modelSetScale(&hs->model, g_gevrRetailChrRecords[41].scale * 0.10000001f);
    modelSetAnimation(&hs->model, (ModelAnimation *)&ptr_animation_table->data[(uintptr_t)&ANIM_DATA_bond_watch],
                      0, 0.0f, 0.0f, 0.0f);
    {
        f32 frameNo = RA_WATCHARM_FRAME;
        if (hs->model.anim != NULL && frameNo > (f32)(hs->model.anim->unk04 - 1))
            frameNo = (f32)(hs->model.anim->unk04 - 1);
        modelSetAnimFrame2(&hs->model, frameNo, 0.0f);
    }
    matrix_4x4_set_identity(&ident);
    memset(&rd, 0, sizeof(rd));
    rd.basemtx = &ident;
    rd.mtxlist = matrices;
    subcalcmatrices(&rd, &hs->model);
    /* its own sleeves (switches 4-9, a long box up to the shoulder) give way to the shared one */
    raSwitchesOff(&hs->model, &s_watchHdr, 4, 6);

    /* the hand (matrix 0) laid on the PP7 hand's frame; GoldenEye drew it as a left arm */
    raFitMtx(s_raHandFit[RA_FIT_WATCHARM], &fit);
    gevrRemoteArmsMul(&fit, frame, &A);
    matrices[0] = A;
    mirror = gevrRemoteArmsDet3(&A) < 0.0f;

    /* the arm's own joints (Bean's skin hangs its forearm on them) drawn to a point
     * inside the sleeve, halfway up it, as the body's arms are capped */
    for (i = 0; i < 3; i++)
        end[i] = s_raSleeveWrist[i] + s_raSleeveAxis[i] * (s_raSleeveStart[RA_FIT_WATCHARM] + RA_SLEEVE_LENGTH * 0.5f);
    raMtxPoint(frame, end, endW);
    memset(&sq, 0, sizeof(sq));
    for (i = 0; i < 3; i++) {
        for (s32 k = 0; k < 3; k++)
            sq.m[i][k] = A.m[i][k] * GEVR_REMOTE_ARMS_CAP_SCALE;
        sq.m[3][i] = endW[i];
    }
    sq.m[3][3] = 1.0f;
    for (i = RA_WATCHARM_FACES; i < n; i++)
        matrices[i] = sq;

    /* Ticking Omega watch hands (mission time) */
    {
        s32 t = (s32)watch_time_0;
        s32 total_s = t / 60;
        s32 sec = total_s % 60;
        s32 min = (total_s / 60) % 60;
        f32 frac = ((f32)(t % 60)) / 60.0f;
        f32 sAng = (-((f32)sec + frac) * M_TAU_F) / 60.0f;
        f32 mAng = ((-(f32)min) * M_TAU_F) / 60.0f + sAng / 60.0f;
        f32 hAng = ((-(f32)((total_s / 3600) % 12)) * M_TAU_F) / 12.0f + mAng / 12.0f + sAng / 720.0f;
        if (mirror) { sAng = -sAng; mAng = -mAng; hAng = -hAng; }   /* drawn mirrored: a right hand */
        while (sAng < 0.0f) sAng += M_TAU_F;
        while (mAng < 0.0f) mAng += M_TAU_F;
        while (hAng < 0.0f) hAng += M_TAU_F;
        matrix_4x4_set_position_and_rotation_around_y((f32 *)s_watchHdr.Switches[0]->Data, hAng, &handM);
        raMtxMul(&handM, &matrices[0], &matrices[1]);
        matrix_4x4_set_position_and_rotation_around_y((f32 *)s_watchHdr.Switches[1]->Data, mAng, &handM);
        raMtxMul(&handM, &matrices[0], &matrices[2]);
        matrix_4x4_set_position_and_rotation_around_y((f32 *)s_watchHdr.Switches[2]->Data, sAng, &handM);
        raMtxMul(&handM, &matrices[0], &matrices[3]);
    }
    {
        ModelRwData_SwitchRecord *face = (ModelRwData_SwitchRecord *)modelGetNodeRwData(&hs->model, s_watchHdr.Switches[3]);
        if (face) face->visible = TRUE;
    }

    /* World -> View */
    for (i = 0; i < n; i++) {
        Mtxf viewM;
        matrix_4x4_multiply_homogeneous((Mtxf *)w2v, &matrices[i], &viewM);
        matrices[i] = viewM;
    }

    hs->model.render_pos = (RenderPosView *)matrices;
    hs->mtx = matrices;
    hs->numMatrices = n;
    hs->mirror = mirror;
    hs->kind = GEVR_RHAND_WATCH_ARM;
    hs->valid = 1;
    return 1;
}

static int raPreparePointHand(RemoteHandSlot *hs, uint8_t gesture, const Mtxf *frame, const Mtxf *w2v)
{
    Mtxf fit, A, viewA;
    Mtxf *rwmtx;
    ModelNode *finger;
    const f32 trig = gevrPoseGestureTrigger(gesture);
    const f32 maxAngle = 0.17453294f; /* 10 deg index press travel */
    const f32 angle = trig * maxAngle;

    if (!raLoadPointHand())
        return 0;
    raFitMtx(s_raHandFit[RA_FIT_POINT], &fit);
    gevrRemoteArmsMul(&fit, frame, &A);
    rwmtx = raPoseModel(&s_pointHdr, &A, w2v, &viewA);
    if (!rwmtx)
        return 0;

    /* Animate index finger hinge from networked trigger curl */
    if (s_pointHdr.numSwitches > 6 && (finger = s_pointHdr.Switches[6]) != NULL) {
        s32 idx = modelFindNodeMtxIndex(finger, 0);
        if (idx >= 0 && idx < s_pointHdr.numMatrices) {
            Mtxf local;
            if (s_pointHdr.numSwitches > 28 && s_pointHdr.Switches[28] != NULL) {
                f32 *hinge = (f32 *)s_pointHdr.Switches[28]->Data;
                guRotateF(local.m, ((angle + M_TAU_F - maxAngle) * 360.0f) / M_TAU_F,
                          hinge[0] - hinge[3], hinge[1] - hinge[4], hinge[2] - hinge[5]);
                matrix_4x4_set_position(&finger->Data->Group.Origin, &local);
            } else {
                matrix_4x4_set_position_and_rotation_around_y((f32 *)&finger->Data->Group.Origin, angle, &local);
            }
            /* its parents' origins, the root's too (raPoseModel) */
            for (ModelNode *up = finger->Parent; up != NULL; up = up->Parent) {
                if ((up->Opcode & 0xff) == MODELNODE_OPCODE_GROUP) {
                    local.m[3][0] += up->Data->Group.Origin.x;
                    local.m[3][1] += up->Data->Group.Origin.y;
                    local.m[3][2] += up->Data->Group.Origin.z;
                }
            }
            matrix_4x4_multiply_homogeneous(&viewA, &local, &rwmtx[idx]);
        }
    }

    modelInit(&hs->model, &s_pointHdr, (s32 *)hs->rw);
    sub_GAME_7F05E978(&hs->model, 1);
    sub_GAME_7F05EA94(&hs->model, 1);
    raFinishHand(hs, &s_pointHdr, rwmtx, &A, GEVR_RHAND_POINT);
    return 1;
}

static int raPrepareViewmodelHand(RemoteHandSlot *hs, GevrRemoteHandModel kind, GevrRemoteArmStyle style,
                                  const Mtxf *frame, const Mtxf *w2v, int *fitOut)
{
    ModelFileHeader *hdr = NULL;
    int isTaser = 0, fitIndex = RA_FIT_FIST;
    Mtxf fit, A, viewA;
    Mtxf *rwmtx;

    if (kind == GEVR_RHAND_GRIP) {
        if (style == GEVR_RSTYLE_BEAN && raLoadPpkHand()) {
            hdr = &s_ppkHdr;
            fitIndex = RA_FIT_PPK;
        } else if (raLoadTaserHand()) {
            hdr = &s_taserHdr;
            isTaser = 1;
            fitIndex = RA_FIT_TASER;
        } else if (raLoadPpkHand()) {
            hdr = &s_ppkHdr;
            fitIndex = RA_FIT_PPK;
        }
    }
    if (!hdr) {
        if (!raLoadFist())
            return 0;
        hdr = &s_fistHdr;
        kind = GEVR_RHAND_FIST;
        fitIndex = RA_FIT_FIST;
    }

    raFitMtx(s_raHandFit[fitIndex], &fit);
    gevrRemoteArmsMul(&fit, frame, &A);
    rwmtx = raPoseModel(hdr, &A, w2v, &viewA);
    if (!rwmtx)
        return 0;

    modelInit(&hs->model, hdr, (s32 *)hs->rw);
    sub_GAME_7F05E978(&hs->model, 1);
    sub_GAME_7F05EA94(&hs->model, 1);
    /* the model's own sleeves give way to the shared one */
    if (hdr->numSwitches >= RA_SLEEVE_SWITCH + 6)
        raSwitchesOff(&hs->model, hdr, RA_SLEEVE_SWITCH, 6);
    if (isTaser && hdr->numSwitches > 16 && hdr->Switches[16] != NULL
        && (hdr->Switches[16]->Opcode & 0xff) == MODELNODE_OPCODE_DLCOLLISION) {
        modelGetNodeRwData(&hs->model, hdr->Switches[16])->DisplayListCollisions.gdl = NULL;
    }
    raFinishHand(hs, hdr, rwmtx, &A, kind);
    if (fitOut)
        *fitOut = fitIndex;
    return 1;
}

/* the shared sleeve on a hand: the sleeve's arm laid on the PP7 hand, the whole
 * sleeve (wrist to elbow) moved along its axis to start where that hand ends, in
 * the remote player's outfit (raApplyCuff). The sleeve is an open shell (first
 * person modelled the side its eye sees, cut along one plane): back, if not NULL,
 * gets its other half, the same sleeve mirrored across that cut (s_raSleeveSeam) */
static int raPrepareSleeve(RemoteHandSlot *hs, RemoteHandSlot *back, s32 slot, int fitIndex, const Mtxf *frame,
                           const Mtxf *w2v)
{
    Mtxf fit, sq, tmp, A, viewA;
    Mtxf *rwmtx;
    s32 shown = -1;

    if (fitIndex < 0 || fitIndex >= RA_FIT_COUNT || !raLoadSleeve())
        return 0;
    raFitMtx(s_raHandFit[RA_FIT_SLEEVEARM], &fit);
    gevrRemoteArmsSleeveSquash(s_raSleeveAxis, s_raSleeveWrist, RA_SLEEVE_LENGTH, s_raSleeveStart[fitIndex],
                               s_raSleeveStart[fitIndex] + RA_SLEEVE_LENGTH, &sq);
    gevrRemoteArmsMul(&fit, &sq, &tmp);
    gevrRemoteArmsMul(&tmp, frame, &A);
    rwmtx = raPoseModel(&s_sleeveHdr, &A, w2v, &viewA);
    if (!rwmtx)
        return 0;
    modelInit(&hs->model, &s_sleeveHdr, (s32 *)hs->rw);
    sub_GAME_7F05E978(&hs->model, 1);
    sub_GAME_7F05EA94(&hs->model, 1);
    raApplyCuff(&hs->model, &s_sleeveHdr, RA_SLEEVE_SWITCH, slot);
    raFinishHand(hs, &s_sleeveHdr, rwmtx, &A, GEVR_RHAND_NONE);

    for (s32 i = 0; i < 6; i++) {
        ModelNode *sw = s_sleeveHdr.Switches[RA_SLEEVE_SWITCH + i];
        s32 *vis = sw != NULL ? (s32 *)modelGetNodeRwData(&hs->model, sw) : NULL;
        if (vis && *vis)
            shown = i;
    }
    if (back && shown >= 0) {
        Mtxf mirror, rest;
        Mtxf *backmtx;

        gevrRemoteArmsSeamMirror(s_raSleeveSeam[shown], &mirror);
        gevrRemoteArmsMul(&mirror, &A, &rest);
        backmtx = raPoseModel(&s_sleeveHdr, &rest, w2v, &viewA);
        if (backmtx) {
            modelInit(&back->model, &s_sleeveHdr, (s32 *)back->rw);
            sub_GAME_7F05E978(&back->model, 1);
            sub_GAME_7F05EA94(&back->model, 1);
            raApplyCuff(&back->model, &s_sleeveHdr, RA_SLEEVE_SWITCH, slot);
            raFinishHand(back, &s_sleeveHdr, backmtx, &rest, GEVR_RHAND_NONE);
        }
    }
    return 1;
}

/* A mesh node's vertices: characters' bodies are collision display lists
 * (opcode 24), guns and hands plain ones (4), some models primary-only (22) */
static int raNodeVertices(const ModelNode *n, const Vertex **verts, s32 *count)
{
    *verts = NULL;
    *count = 0;
    if (!n || !n->Data)
        return 0;
    switch (n->Opcode & 0xff) {
    case MODELNODE_OPCODE_DL:
        *verts = n->Data->DisplayList.Vertices;
        *count = n->Data->DisplayList.numVertices;
        break;
    case MODELNODE_OPCODE_DLPRIMARY:
        *verts = n->Data->DisplayListPrimary.Vertices;
        *count = n->Data->DisplayListPrimary.numVertices;
        break;
    case MODELNODE_OPCODE_DLCOLLISION:
        *verts = n->Data->DisplayListCollisions.Vertices;
        *count = n->Data->DisplayListCollisions.numVertices;
        break;
    default:
        return 0;
    }
    return *verts != NULL && *count > 0;
}

/* The character's hand size, in world units a PP7 model unit: the rig's wrist
 * (joint 8 or 9) to its farthest hand vertex, against the PP7 hand's reach
 * (tools/gevr_remote_hands.py). The rig's posed matrices hold its world scale
 * (against the camera's own). 0: not found. */
static f32 raRigHandUnit(const Model *model, const Mtxf *w2v)
{
    static struct { const ModelFileHeader *obj; f32 reach; s32 mtx; } s_cache[8];
    static s32 s_next;
    const ModelFileHeader *obj = model ? model->obj : NULL;
    f32 reach = 0.0f, rs, cs;
    s32 mtx = -1, i;

    if (!obj || !obj->RootNode || !model->render_pos || !w2v)
        return 0.0f;
    for (i = 0; i < 8; i++) {
        if (s_cache[i].obj == obj) {
            reach = s_cache[i].reach;
            mtx = s_cache[i].mtx;
            break;
        }
    }
    if (i == 8) {
        for (ModelNode *n = obj->RootNode; n != NULL; n = raNextNode(n)) {
            if ((n->Opcode & 0xff) != MODELNODE_OPCODE_GROUP || !n->Data)
                continue;
            if (n->Data->Group.JointID != 8 && n->Data->Group.JointID != 9)
                continue;
            s32 m = n->Data->Group.MatrixID0;
            for (ModelNode *d = obj->RootNode; d != NULL; d = raNextNode(d)) {
                const Vertex *verts;
                s32 count;
                if (!raNodeVertices(d, &verts, &count) || modelFindNodeMtxIndex(d, 0) != m)
                    continue;
                for (s32 v = 0; v < count; v++) {
                    const Vertex *vx = &verts[v];
                    f32 r = sqrtf((f32)vx->coord.x * vx->coord.x + (f32)vx->coord.y * vx->coord.y
                                  + (f32)vx->coord.z * vx->coord.z);
                    if (r > reach) {
                        reach = r;
                        mtx = m;
                    }
                }
            }
        }
        s_cache[s_next].obj = obj;
        s_cache[s_next].reach = reach;
        s_cache[s_next].mtx = mtx;
        s_next = (s_next + 1) % 8;
    }
    if (reach <= 0.0f || mtx < 0 || mtx >= obj->numMatrices)
        return 0.0f;
    {
        const Mtxf *pm = &model->render_pos[mtx].pos;
        rs = sqrtf(pm->m[0][0] * pm->m[0][0] + pm->m[0][1] * pm->m[0][1] + pm->m[0][2] * pm->m[0][2]);
        cs = sqrtf(w2v->m[0][0] * w2v->m[0][0] + w2v->m[0][1] * w2v->m[0][1] + w2v->m[0][2] * w2v->m[0][2]);
    }
    if (!isfinite(rs) || !isfinite(cs) || cs < 1e-12f || rs < 1e-12f)
        return 0.0f;
    return reach * (rs / cs) / RA_PPK_REACH;
}

/* ---- Runtime lifecycle hooks ---- */

static const void *raBeanArmPalette(const struct Model *model)
{
    return gevrRemoteArmsArmPalette(model);
}

#ifdef GEVR_PC
/*
 * test_remote_arms_whole.py, PC only: gevr_remote_arms.txt in the game's folder,
 * read about twice a second and deleted: "blink" leaves the floating hands and
 * sleeves out of every other game frame (a burst of shots then has the scene
 * with them and without them a frame apart: what differs is what they drew)
 * and the floating-armed players' bodies and the level's rooms out of all of
 * them, the view mid grey behind (a dark sleeve in front of a dark suit or wall
 * differs from nothing; bg.c, sky.c), "show" draws them all again,
 * "probe" logs where each floating hand's wrist and the far end of its whole
 * forearm (the cartridge's sleeve at its full length from where it starts on
 * that hand, the elbow) land on the 3D view, in -1..1 of its width and height.
 */
static int s_raTestHide;
static int s_raTestBlink;
static int s_raTestProbe;

static void raTestHook(void)
{
    extern s32 g_GlobalTimer;
    static u32 s_tick;
    static s32 s_frame;
    char word[16];
    FILE *fp;

    if (s_raTestBlink && g_GlobalTimer != s_frame) {
        s_frame = g_GlobalTimer;
        s_raTestHide = !s_raTestHide;
    }
    if ((++s_tick % 30u) != 0u || (fp = fopen("gevr_remote_arms.txt", "r")) == NULL)
        return;
    word[0] = 0;
    if (fscanf(fp, "%15s", word) != 1)
        word[0] = 0;
    fclose(fp);
    remove("gevr_remote_arms.txt");
    if (strcmp(word, "blink") == 0 || strcmp(word, "show") == 0) {
        s_raTestBlink = word[0] == 'b';
        s_raTestHide = 0;
        sysLogPrintf(LOG_NOTE, "remote arms: test: floating hands %s", s_raTestBlink ? "blinking" : "shown");
    } else if (strcmp(word, "probe") == 0) {
        s_raTestProbe = 8;   /* the next few remote players' hands (every one in sight) */
    }
}

static void raTestProbe(const RemoteChrSlot *rc, const Mtxf *w2v)
{
    const f32 fovy = g_CurrentPlayer != NULL ? g_CurrentPlayer->c_perspfovy : 60.0f;
    const f32 aspect = g_CurrentPlayer != NULL ? g_CurrentPlayer->c_perspaspect : 1.0f;
    const f32 t = tanf(fovy * (M_PI_F / 360.0f));

    for (int role = 0; role < 2; role++) {
        f32 at[2][3], ndc[2][2], rad[2];
        int ok = rc->framed[role] && rc->hand[role].valid;

        /* GE-X's own hand has no sleeve start: the shared sleeve's length from its wrist */
        const f32 reach = (rc->fit[role] >= 0 ? s_raSleeveStart[rc->fit[role]] : 0.0f) + RA_SLEEVE_LENGTH;

        for (int i = 0; ok && i < 3; i++) {
            at[0][i] = s_raSleeveWrist[i];
            at[1][i] = s_raSleeveWrist[i] + s_raSleeveAxis[i] * reach;
        }
        for (int p = 0; ok && p < 2; p++) {
            /* and a whole sleeve's radius there, on the view's height (a point beside the axis) */
            f32 side[3] = { 0.0f, s_raSleeveAxis[2], -s_raSleeveAxis[1] }, off[3], w[3], v[3], vo[3];
            const f32 n = sqrtf(side[1] * side[1] + side[2] * side[2]);

            for (int i = 0; i < 3; i++)
                off[i] = at[p][i] + side[i] / n * RA_SLEEVE_RADIUS;
            raMtxPoint(&rc->frame[role], at[p], w);
            raMtxPoint(w2v, w, v);
            raMtxPoint(&rc->frame[role], off, w);
            raMtxPoint(w2v, w, vo);
            if (v[2] > -1e-3f || t <= 0.0f || aspect <= 0.0f) {
                ok = 0;
                break;
            }
            ndc[p][0] = v[0] / -v[2] / (t * aspect);
            ndc[p][1] = v[1] / -v[2] / t;
            rad[p] = sqrtf((vo[0] - v[0]) * (vo[0] - v[0]) + (vo[1] - v[1]) * (vo[1] - v[1])
                           + (vo[2] - v[2]) * (vo[2] - v[2])) / -v[2] / t;
        }
        if (ok) {
            sysLogPrintf(LOG_NOTE, "remote arms: test: player %d hand %d kind %d wrist %.4f %.4f elbow %.4f %.4f "
                         "radius %.4f %.4f", rc->slot, role, rc->hand[role].kind, ndc[0][0], ndc[0][1],
                         ndc[1][0], ndc[1][1], rad[0], rad[1]);
        }
    }
}

int gevrRemoteArmsTestBare(void)
{
    return s_raTestBlink;
}

int gevrRemoteArmsTestHidesBody(ChrRecord *chr)
{
    int slot;

    if (!s_raTestBlink || !VrRemoteArms || !chr || !chr->prop || chr->prop->type != PROP_TYPE_VIEWER)
        return 0;
    slot = getPlayerPointerIndex(chr->prop);
    return slot >= 0 && slot < GEVR_MAX_PLAYERS && s_slots[slot].active && s_slots[slot].chr == chr;
}
#endif

void gevrRemoteArmsPrepare(ChrRecord *chr)
{
    static int s_beanHooked;
    int slot;
    struct player *pl;
    GevrAvatarPose pose;
    float weight[3];
    int isRemoteLiving;
    RemoteChrSlot *rc;
    Mtxf *w2v;
    GevrRemoteArmStyle style;

    if (!s_beanHooked) {
        gevrBeanSetArmPalette(raBeanArmPalette);
        s_beanHooked = 1;
    }

    if (!chr || !chr->prop || chr->prop->type != PROP_TYPE_VIEWER || !chr->model)
        return;
    slot = getPlayerPointerIndex(chr->prop);
    if (slot < 0 || slot >= GEVR_MAX_PLAYERS)
        return;
    if (g_gevrExtraPass)
        return;
#ifdef GEVR_PC
    raTestHook();
#endif

    rc = &s_slots[slot];
    rc->active = 0;
    rc->model = NULL;
    rc->posed = NULL;
    rc->chr = chr;
    rc->slot = slot;
    rc->hand[0].valid = 0;
    rc->hand[1].valid = 0;
    rc->sleeve[0].valid = 0;
    rc->sleeve[1].valid = 0;
    rc->sleeveBack[0].valid = 0;
    rc->sleeveBack[1].valid = 0;
    rc->framed[0] = rc->framed[1] = 0;
    rc->hid = 0;
    rc->capped = NULL;
    rc->cappedCount = 0;

    pl = g_playerPointers[slot];
    isRemoteLiving = (pl != NULL && !pl->bonddead && chr->actiontype != ACT_DIE && chr->actiontype != ACT_DEAD
                      && netIsActive() && !netSlotIsLocalHuman(slot));
    if (!isRemoteLiving || !netGetAvatarPose(slot, &pose, weight))
        return;
    if (!gevrRemoteArmsEligible(VrRemoteArms, isRemoteLiving, &pose, weight))
        return;

    w2v = camGetWorldToScreenMtxf();
    if (!w2v)
        return;

    rc->pose = pose;
    memcpy(rc->weight, weight, sizeof(weight));

    /* the GE-X hand is only loaded when this viewer plays with GE-X's guns */
    style = gevrRemoteArmsSelectStyle(VrGexGuns != 0, VrGexGuns && !gevrRomIsVariant() && raLoadGexHand(),
                                      gevrBeanIsEnabled() != 0);

    /* every hand at the character's own hand size (first person's when it is unknown) */
    rc->unit = raRigHandUnit(chr->model, w2v);
    rc->unitMeasured = rc->unit > 0.0f && isfinite(rc->unit);
    if (!rc->unitMeasured)
        rc->unit = RA_VIEWMODEL_SCALE;

    for (int role = 0; role < 2; role++) {
        float gripM[3][3], palmW[3], right[3], up[3], back[3], grip[3];
        int physicalLeft, hasWeapon, ok = 0, fitIndex = -1;
        GevrRemoteHandModel want;

        rc->framed[role] = 0;
        rc->fit[role] = -1;
        rc->sleeve[role].valid = 0;
        rc->sleeveBack[role].valid = 0;
        if (weight[role + 1] <= 0.0f)
            continue;

        gevrPoseQuatMatrix(pose.hand[role].q, gripM);
        for (int k = 0; k < 3; k++) {
            right[k] = gripM[0][k];
            back[k]  = gripM[1][k];
            up[k]    = -gripM[2][k];
            palmW[k] = pl->field_488.collision_position.f[k] + pose.head.pos[k] + pose.hand[role].pos[k];
        }
        physicalLeft = (role == GUNLEFT) ^ ((pose.flags & GEVR_POSE_LEFT_HANDED) ? 1 : 0);
        /* the viewer's own look's grip fit for the PP7 (Bean's models sit differently) */
        gevrRemoteArmsGripPoint(s_raGripFit[style == GEVR_RSTYLE_BEAN ? 1 : 0], grip);
        gevrRemoteArmsHandFrame(palmW, right, up, back, physicalLeft, rc->unit, grip, &rc->frame[role]);
        rc->framed[role] = 1;
        hasWeapon = (chrGetEquippedWeaponProp(chr, (GUNHAND)role) != NULL);
        want = gevrRemoteArmsSelectHandModel(style, role, hasWeapon, pose.hand_gesture[role]);

        if (want == GEVR_RHAND_GEX) {
            ok = raPrepareGexHand(&rc->hand[role], physicalLeft, hasWeapon, pose.hand_gesture[role],
                                  palmW, right, up, back, rc->unit, w2v);
        }
        if (!ok && want == GEVR_RHAND_WATCH_ARM) {
            ok = raPrepareWatchArm(&rc->hand[role], &rc->frame[role], w2v);
            fitIndex = RA_FIT_WATCHARM;
        }
        if (!ok && want == GEVR_RHAND_POINT) {
            ok = raPreparePointHand(&rc->hand[role], pose.hand_gesture[role], &rc->frame[role], w2v);
            fitIndex = RA_FIT_POINT;
        }
        if (!ok) {
            GevrRemoteHandModel fallback = (want == GEVR_RHAND_GRIP || want == GEVR_RHAND_POINT)
                ? GEVR_RHAND_GRIP : GEVR_RHAND_FIST;
            ok = raPrepareViewmodelHand(&rc->hand[role], fallback, style, &rc->frame[role], w2v, &fitIndex);
        }
        /* GE-X's hand has its own sleeve; every other one wears the shared one, whole */
        if (ok && rc->hand[role].kind != GEVR_RHAND_GEX) {
            rc->fit[role] = fitIndex;
            raPrepareSleeve(&rc->sleeve[role], &rc->sleeveBack[role], slot, fitIndex, &rc->frame[role], w2v);
        }
    }

    if (rc->hand[0].valid || rc->hand[1].valid) {
        const int kinds = (rc->hand[0].valid ? rc->hand[0].kind : 0) | (rc->hand[1].valid ? rc->hand[1].kind : 0) << 4
                        | style << 8;

        rc->active = 1;
        rc->model = chr->model;
        rc->posed = chr->model->render_pos;
#ifdef GEVR_PC
        if (s_raTestProbe > 0) {
            s_raTestProbe--;
            raTestProbe(rc, w2v);
        }
#endif
        if (rc->logged != kinds + 1) {
            rc->logged = kinds + 1;
            sysLogPrintf(LOG_NOTE, "remote arms: player %d floating, style %d, right hand %d, left hand %d, "
                         "sleeves %d, hands %.2f of first person's size (%s)", slot, style,
                         rc->hand[0].valid ? rc->hand[0].kind : 0, rc->hand[1].valid ? rc->hand[1].kind : 0,
                         rc->sleeve[0].valid + rc->sleeve[1].valid, rc->unit / RA_VIEWMODEL_SCALE,
                         rc->unitMeasured ? "the rig's hand" : "no rig hand found");
        }
    }
}

const Mtxf *gevrRemoteArmsArmPalette(const Model *model)
{
    if (!VrRemoteArms || !model || !model->obj || g_gevrExtraPass)
        return NULL;
    for (int i = 0; i < GEVR_MAX_PLAYERS; i++) {
        RemoteChrSlot *rc = &s_slots[i];
        int16_t hubOf[256];
        int count;

        if (!rc->active || rc->model != model || rc->posed != model->render_pos)
            continue;
        if (!rc->capped) {
            /* built once a frame, from the posed floats (the body converts after its alpha pass) */
            count = model->obj->numMatrices;
            if (count <= 0 || count > (int)(sizeof(hubOf) / sizeof(hubOf[0]))
                || gevrRemoteArmsCollectArmHubs(model, hubOf, count) <= 0)
                return NULL;
            rc->capped = (Mtxf *)dynAllocate(count * (s32)sizeof(Mtxf));
            if (!rc->capped)
                return NULL;
            gevrRemoteArmsCapPalette(&model->render_pos->pos, rc->capped, count, hubOf);
            rc->cappedCount = count;
        }
        rc->hid = 1;
        return rc->capped;
    }
    return NULL;
}

int gevrRemoteArmsWeaponBaseMtx(ChrRecord *chr, GUNHAND hand, Mtxf *out, int *physicalLeft)
{
    int slot;
    RemoteChrSlot *rc;
    struct player *pl;
    Mtxf *w2v;
    Mtxf worldM;
    float scale;

    if (!VrRemoteArms || !chr || !chr->prop || chr->prop->type != PROP_TYPE_VIEWER
        || !chr->model || !out || !physicalLeft || g_gevrExtraPass || (int)hand < 0 || (int)hand > 1) {
        return 0;
    }
    slot = getPlayerPointerIndex(chr->prop);
    if (slot < 0 || slot >= GEVR_MAX_PLAYERS)
        return 0;
    rc = &s_slots[slot];
    if (!rc->active || rc->chr != chr || rc->weight[(int)hand + 1] <= 0.0f)
        return 0;
    pl = g_playerPointers[slot];
    w2v = camGetWorldToScreenMtxf();
    if (!pl || !w2v)
        return 0;

    if (!rc->framed[(int)hand])
        return 0;
    scale = (isfinite(chr->model->scale) && chr->model->scale > 0.01f) ? chr->model->scale : 1.0f;
    /* the gun where first person holds it in the hand (the guard's PP7 laid on the
     * first-person PP7, tools/gevr_remote_hands.py), at the character's own scale;
     * never mirrored, so propobj.c turns no left hand's gun over again */
    {
        Mtxf gunFit;
        raFitMtx(s_raGunFit, &gunFit);
        gevrRemoteArmsGunBase(&gunFit, RA_GUN_MID_Y, &rc->frame[(int)hand], scale, &worldM);
    }
    *physicalLeft = 0;
    matrix_4x4_multiply_homogeneous(w2v, &worldM, out);
    if (!(rc->loggedGun & (1 << (int)hand))) {
        rc->loggedGun |= 1 << (int)hand;
        sysLogPrintf(LOG_NOTE, "remote arms: player %d holds a gun in the floating hand %d, as first person holds it",
                     slot, (int)hand);
    }
    return 1;
}

Gfx *gevrRemoteArmsDraw(ChrRecord *chr, ModelRenderData *body, Gfx *gdl, s32 withalpha)
{
    int slot;
    RemoteChrSlot *rc;

    if (!VrRemoteArms || !chr || !chr->prop || chr->prop->type != PROP_TYPE_VIEWER
        || !body || g_gevrExtraPass) {
        return gdl;
    }
    slot = getPlayerPointerIndex(chr->prop);
    if (slot < 0 || slot >= GEVR_MAX_PLAYERS)
        return gdl;
    rc = &s_slots[slot];
    if (!rc->active || rc->chr != chr)
        return gdl;
    if (!withalpha) {
        const int drawn = (rc->hand[0].valid ? 1 : 0) | (rc->hand[1].valid ? 2 : 0) | (rc->hid ? 4 : 0)
                        | (rc->sleeve[0].valid ? 8 : 0) | (rc->sleeve[1].valid ? 16 : 0)
                        | (rc->sleeveBack[0].valid ? 32 : 0) | (rc->sleeveBack[1].valid ? 64 : 0);

        if (rc->loggedDraw != drawn + 1) {
            rc->loggedDraw = drawn + 1;
            sysLogPrintf(LOG_NOTE, "remote arms: player %d drawn, hands %d, sleeves %d, rig arms capped %d, "
                         "sleeves closed %d" /* hand and sleeve masks: 1 right, 2 left */, slot,
                         drawn & 3, (drawn >> 3) & 3, (drawn & 4) != 0, (drawn >> 5) & 3);
        }
    }

    for (int part = 0; part < 6; part++) {
        RemoteHandSlot *hs = part < 2 ? &rc->hand[part] : part < 4 ? &rc->sleeve[part - 2] : &rc->sleeveBack[part - 4];
        ModelRenderData rd;

        if (!hs->valid || !hs->mtx || hs->numMatrices <= 0)
            continue;
#ifdef GEVR_PC
        if (s_raTestHide) {
            if (withalpha)
                hs->valid = 0;
            continue;
        }
#endif

        rd = *body;
        rd.gdl = gdl;
        rd.PropType = PROP_TYPE_CHR + 1; /* first-person weapon/hand render modes */
        rd.envcolour.word = body->fogcolour.word;
        rd.zbufferenabled = TRUE;

        if (hs->mirror) {
            gDPNoOpTag(rd.gdl++, 0x56580000); /* VR_CULL_MIRROR_BEGIN */
        }
        subdraw(&rd, &hs->model);
        gdl = rd.gdl;
        if (hs->mirror) {
            gDPNoOpTag(gdl++, 0x56580001); /* VR_CULL_MIRROR_END */
        }

        if (withalpha) {
            bondviewTransformManyPosToViewMatrix(hs->model.render_pos, hs->numMatrices);
            hs->valid = 0;
        }
    }
    /* the capped palette the body drew with, converted as the body is (chr.c, after this) */
    if (withalpha && rc->capped) {
        bondviewTransformManyPosToViewMatrix((RenderPosView *)rc->capped, rc->cappedCount);
        rc->capped = NULL;
        rc->cappedCount = 0;
        rc->posed = NULL;   /* the body's are fixed point now: never capped from them again */
    }

    return gdl;
}

#ifdef GEVR_PC
/*
 * net_player_sync.c, PC only: GEVR_TEST_FAKE_AVATAR=1 makes a flat copy send a
 * tracked VR pose, head and both hands ahead of the chest, its grips and
 * triggers cycling every 2 s through every hand the floating arms pick
 * (test_remote_arms_play.py: the host draws that copy's floating arms).
 * GEVR_TEST_FAKE_AVATAR_SWEEP=1 moves both hands through the scripted sweep
 * instead (gevrPoseTestSweep: sides, hips, across, wrist rolls, overhead;
 * test_remote_ik_sweep_play.py), its clock started at the first pose sent.
 */
void gevrRemoteArmsTestPose(GevrAvatarPose *pose, struct player *pl)
{
    static int s_on = -1, s_phase = -1, s_sweep = 0;
    static uint64_t s_sweepStart;
    static const uint8_t s_gestures[4][2] = { { 0x00, 0x00 }, { 0x0F, 0xFF }, { 0xF0, 0x0F }, { 0xFF, 0xF0 } };
    float basis[3][3], grip[3][3];
    float yaw;
    int phase;

    if (s_on < 0) {
        const char *env = getenv("GEVR_TEST_FAKE_AVATAR");
        /* 2: a left-handed player (GEVR_POSE_LEFT_HANDED, the gun hand on the left) */
        s_on = env != NULL && (env[0] == '1' || env[0] == '2') ? env[0] - '0' : 0;
        /* GEVR_TEST_FAKE_AVATAR_PHASE=0..3 holds one gesture (close-up shots) */
        env = getenv("GEVR_TEST_FAKE_AVATAR_PHASE");
        s_phase = env != NULL && env[0] >= '0' && env[0] <= '3' ? env[0] - '0' : -1;
        env = getenv("GEVR_TEST_FAKE_AVATAR_SWEEP");
        s_sweep = env != NULL && env[0] == '1';
    }
    if (!s_on || !pose || !pl || !pl->prop || pl->bonddead)
        return;
    memset(pose, 0, sizeof(*pose));
    pose->flags = GEVR_POSE_HEAD | GEVR_POSE_RIGHT | GEVR_POSE_LEFT | (s_on == 2 ? GEVR_POSE_LEFT_HANDED : 0);
    pose->body_yaw = pl->vv_theta;
    /* the camera's right, up and back at this heading (gevr_avatar.c gevrAvatarApply's level) */
    yaw = -pl->vv_theta * (M_PI_F / 180.0f);
    basis[0][0] = -cosf(yaw); basis[0][1] = 0.0f; basis[0][2] = sinf(yaw);
    basis[1][0] = 0.0f;       basis[1][1] = 1.0f; basis[1][2] = 0.0f;
    basis[2][0] = -sinf(yaw); basis[2][1] = 0.0f; basis[2][2] = -cosf(yaw);
    gevrPoseMatrixQuat(basis, pose->head.q);
    pose->head.pos[1] = 0.0f;
    /* the grip's axes: +X right, +Y back, +Z down */
    for (int k = 0; k < 3; k++) {
        grip[0][k] = basis[0][k];
        grip[1][k] = basis[2][k];
        grip[2][k] = -basis[1][k];
    }
    phase = s_phase >= 0 ? s_phase : (int)((sysGetMicroseconds() / 2000000u) % 4u);
    if (s_sweep && !s_sweepStart)
        s_sweepStart = sysGetMicroseconds();
    for (int role = 0; role < 2; role++) {
        /* out to the sides and ahead as a player holds a gun, the elbows clear of
         * the chest: a whole forearm (test_remote_arms_whole.py) is in sight */
        const int right = (role == GUNRIGHT) != (s_on == 2);
        const float side = right ? 40.0f : -40.0f;

        for (int k = 0; k < 3; k++)
            pose->hand[role].pos[k] = side * basis[0][k] - 30.0f * basis[1][k] - 50.0f * basis[2][k];
        gevrPoseMatrixQuat(grip, pose->hand[role].q);
        if (s_sweep) {
            /* the sweep's hand and grip, torso axes, to the world's at this heading */
            float hand[3], local[3][3], world[3][3];

            gevrPoseTestSweep((sysGetMicroseconds() - s_sweepStart) * 1e-6f, right, hand, local);
            for (int k = 0; k < 3; k++) {
                pose->hand[role].pos[k] = hand[0] * basis[0][k] + hand[1] * basis[1][k] + hand[2] * basis[2][k];
                for (int r = 0; r < 3; r++)
                    world[r][k] = local[r][0] * basis[0][k] + local[r][1] * basis[1][k] + local[r][2] * basis[2][k];
            }
            gevrPoseMatrixQuat(world, pose->hand[role].q);
        }
        pose->hand_gesture[role] = s_gestures[phase][role];
    }
    if (!gevrPoseValidate(pose))
        memset(pose, 0, sizeof(*pose));
}
#endif

void gevrRemoteArmsReset(void)
{
    memset(s_slots, 0, sizeof(s_slots));
    s_watchStage = -1;
    s_fistStage = -1;
    s_taserStage = -1;
    s_ppkStage = -1;
    s_pointStage = -1;
    s_sleeveStage = -1;
    s_gexStage = -1;
}

#endif /* !GEVR_REMOTE_ARMS_LOGIC_ONLY */
