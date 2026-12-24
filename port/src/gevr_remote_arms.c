/*
 * Remote VR player floating first-person arms & hands (#423).
 *
 * When VrRemoteArms == 1 (Floating), remote living VR players with tracked hand
 * poses have their third-person character rig arms (joints 4..9) hidden in the
 * display pass (both standard N64 models and Project Bean skins) while keeping
 * torso, head, legs, and collision hitboxes intact. Their hands are first
 * person's own, as that player's headset draws them: the stereo first-person
 * draw (gunfire.c gevrRemoteHandsRender, gunRenderFirstPersonGunModels) run for
 * that player, its controllers their tracked hands put in this view's space,
 * with the models this machine loaded for their hands in the viewer's look.
 */
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "gevr_remote_arms.h"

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

/* ---- Runtime rendering & model management ---- */
#ifndef GEVR_REMOTE_ARMS_LOGIC_ONLY

#include "net/net_core.h"
#include "gevr_bean.h"
#include "gevr_model.h"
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

extern int VrRemoteArms;
extern s32 g_gevrExtraPass;

typedef struct RemoteChrSlot {
    ChrRecord *chr;
    Model *model;
    RenderPosView *posed;
    int active;
    int slot;
    GevrAvatarPose pose;
    float weight[3];
    int have[2];        /* per hand (GUNRIGHT, GUNLEFT): tracked this frame */
    float grip[2][4][3];/* per hand, world: the grip's place, then its right, up and back */
    int due;            /* the body was drawn this frame: its hands are drawn with this view's (maybe_mp_interface) */
    int hid;            /* the rig's arms were capped in this frame's draw (N64 joints or Bean skin) */
    Mtxf *capped;       /* this frame's capped palette (gevrRemoteArmsArmPalette), floats until the alpha pass */
    int cappedCount;
    int logged;         /* the last hands logged + 1, 0 none (test_remote_arms_play.py) */
    int loggedDraw;     /* the last drawn state logged + 1 */
    int loggedGun;      /* the hands whose gun was logged in the hand (bit per hand) */
} RemoteChrSlot;

static RemoteChrSlot s_slots[GEVR_MAX_PLAYERS];

/* gunfire.c: does this player's hand have its first-person model loaded (the floating hand draws it) */
extern s32 gevrRemoteHandModelReady(s32 slot, s32 hand);
extern Gfx *gevrRemoteHandsRender(Gfx *gdl, s32 slot, const s32 have[2], const f32 pos[2][3], const f32 right[2][3],
                                  const f32 up[2][3], const f32 back[2][3], s32 leftHanded, f32 clenchOff,
                                  f32 clenchGun);
extern f32 D_800364CC;   /* bondview.c: the level's view scale, view units a world unit */

/* ---- Runtime lifecycle hooks ---- */

static const void *raBeanArmPalette(const struct Model *model)
{
    return gevrRemoteArmsArmPalette(model);
}

void gevrRemoteArmsPrepare(ChrRecord *chr)
{
    static int s_beanHooked;
    int slot;
    struct player *pl;
    GevrAvatarPose pose;
    float weight[3];
    int isRemoteLiving;
    RemoteChrSlot *rc;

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

    rc = &s_slots[slot];
    rc->active = 0;
    rc->model = NULL;
    rc->posed = NULL;
    rc->chr = chr;
    rc->slot = slot;
    rc->have[0] = rc->have[1] = 0;
    rc->due = 0;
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

    rc->pose = pose;
    memcpy(rc->weight, weight, sizeof(weight));

    /* each tracked hand's grip in the world, as its sender's camera had it (gevr_avatar.c gevrAvatarCapture) */
    for (int role = 0; role < 2; role++) {
        float gripM[3][3];

        if (weight[role + 1] <= 0.0f)
            continue;
        gevrPoseQuatMatrix(pose.hand[role].q, gripM);
        for (int k = 0; k < 3; k++) {
            rc->grip[role][0][k] = pl->field_488.collision_position.f[k] + pose.head.pos[k] + pose.hand[role].pos[k];
            rc->grip[role][1][k] = gripM[0][k];
            rc->grip[role][2][k] = -gripM[2][k];
            rc->grip[role][3][k] = gripM[1][k];
        }
        rc->have[role] = 1;
    }

    if (rc->have[0] || rc->have[1]) {
        const int hands = rc->have[0] | rc->have[1] << 1;

        rc->active = 1;
        rc->model = chr->model;
        rc->posed = chr->model->render_pos;
        if (rc->logged != hands + 1) {
            rc->logged = hands + 1;
            sysLogPrintf(LOG_NOTE, "remote arms: player %d floating, gun hand %d, off hand %d, first person's own "
                         "hands", slot, rc->have[GUNRIGHT], rc->have[GUNLEFT]);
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

/*
 * The held gun of a hand the floating hand draws (propobj.c chrRenderHeldWeapon):
 * TRUE, and the gun is first person's own in that hand (gevrRemoteArmsHandsDraw),
 * so the held one is not drawn. out still places it (force pull, the flash's
 * light): on the tracked grip, at the character's scale, never mirrored.
 */
int gevrRemoteArmsWeaponBaseMtx(ChrRecord *chr, GUNHAND hand, Mtxf *out, int *physicalLeft)
{
    int slot;
    RemoteChrSlot *rc;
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
    if (!rc->active || rc->chr != chr || !rc->have[(int)hand] || !gevrRemoteHandModelReady(slot, (int)hand))
        return 0;
    w2v = camGetWorldToScreenMtxf();
    if (!w2v)
        return 0;
    scale = (isfinite(chr->model->scale) && chr->model->scale > 0.01f) ? chr->model->scale : 1.0f;
    memset(&worldM, 0, sizeof(worldM));
    for (int k = 0; k < 3; k++) {
        worldM.m[0][k] = -rc->grip[(int)hand][1][k] * scale;
        worldM.m[1][k] = rc->grip[(int)hand][2][k] * scale;
        worldM.m[2][k] = -rc->grip[(int)hand][3][k] * scale;
        worldM.m[3][k] = rc->grip[(int)hand][0][k];
    }
    worldM.m[3][3] = 1.0f;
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
        const int drawn = rc->have[GUNRIGHT] | rc->have[GUNLEFT] << 1 | (rc->hid ? 4 : 0);

        rc->due = 1;
        if (rc->loggedDraw != drawn + 1) {
            rc->loggedDraw = drawn + 1;
            sysLogPrintf(LOG_NOTE, "remote arms: player %d drawn, hands %d, rig arms capped %d" /* hand mask: 1 right, 2 left */,
                         slot, drawn & 3, (drawn & 4) != 0);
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

/*
 * bondview2.c maybe_mp_interface, before this view's own hands: every floating
 * player drawn this frame gets its hands, first person's own, its tracked grips
 * put in this view's space (view units: world units x D_800364CC, as
 * bondviewUpdateCameraMatrices builds view space; controller 1 the gun hand).
 */
Gfx *gevrRemoteArmsHandsDraw(Gfx *gdl)
{
    Mtxf *v2w;

    if (!VrRemoteArms || g_gevrExtraPass)
        return gdl;
    v2w = currentPlayerGetViewToWorldMtxf();
    if (!v2w)
        return gdl;
    for (int slot = 0; slot < GEVR_MAX_PLAYERS; slot++) {
        RemoteChrSlot *rc = &s_slots[slot];
        s32 have[2];
        f32 pos[2][3], right[2][3], up[2][3], back[2][3];

        if (!rc->active || !rc->due)
            continue;
        rc->due = 0;
        for (int ctrl = 0; ctrl < 2; ctrl++) {
            const int role = ctrl == 1 ? GUNRIGHT : GUNLEFT;
            float d[3];

            have[ctrl] = rc->have[role];
            for (int k = 0; k < 3; k++)
                d[k] = rc->grip[role][0][k] - v2w->m[3][k];
            for (int r = 0; r < 3; r++) {
                const float *x = v2w->m[r];   /* the view's axis r in the world */

                pos[ctrl][r] = (d[0] * x[0] + d[1] * x[1] + d[2] * x[2]) * D_800364CC;
                right[ctrl][r] = rc->grip[role][1][0] * x[0] + rc->grip[role][1][1] * x[1] + rc->grip[role][1][2] * x[2];
                up[ctrl][r] = rc->grip[role][2][0] * x[0] + rc->grip[role][2][1] * x[1] + rc->grip[role][2][2] * x[2];
                back[ctrl][r] = rc->grip[role][3][0] * x[0] + rc->grip[role][3][1] * x[1] + rc->grip[role][3][2] * x[2];
            }
        }
        gdl = gevrRemoteHandsRender(gdl, slot, have, (const f32 (*)[3])pos, (const f32 (*)[3])right,
                                    (const f32 (*)[3])up, (const f32 (*)[3])back,
                                    (rc->pose.flags & GEVR_POSE_LEFT_HANDED) != 0,
                                    gevrPoseGestureGrip(rc->pose.hand_gesture[GUNLEFT]),
                                    gevrPoseGestureGrip(rc->pose.hand_gesture[GUNRIGHT]));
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
 * GEVR_TEST_FAKE_AVATAR=3 sends what a headset would send for this copy's view
 * and its test controllers (flat_headset.c GEVR_TEST_STEREO_HANDS, which its own
 * first person draws in stereo): gevr_avatar.c's capture
 * (test_remote_hands_match_play.py).
 */
void gevrRemoteArmsTestPose(GevrAvatarPose *pose, struct player *pl)
{
    extern void gevrAvatarCaptureTest(GevrAvatarPose *p, struct player *pl);   /* gevr_avatar.c */
    static int s_on = -1, s_phase = -1, s_sweep = 0;
    static uint64_t s_sweepStart;
    static const uint8_t s_gestures[4][2] = { { 0x00, 0x00 }, { 0x0F, 0xFF }, { 0xF0, 0x0F }, { 0xFF, 0xF0 } };
    float basis[3][3], grip[3][3];
    float yaw;
    int phase;

    if (s_on < 0) {
        const char *env = getenv("GEVR_TEST_FAKE_AVATAR");
        /* 2: a left-handed player (GEVR_POSE_LEFT_HANDED, the gun hand on the left) */
        s_on = env != NULL && env[0] >= '1' && env[0] <= '3' ? env[0] - '0' : 0;
        /* GEVR_TEST_FAKE_AVATAR_PHASE=0..3 holds one gesture (close-up shots) */
        env = getenv("GEVR_TEST_FAKE_AVATAR_PHASE");
        s_phase = env != NULL && env[0] >= '0' && env[0] <= '3' ? env[0] - '0' : -1;
        env = getenv("GEVR_TEST_FAKE_AVATAR_SWEEP");
        s_sweep = env != NULL && env[0] == '1';
    }
    if (!s_on || !pose || !pl || !pl->prop || pl->bonddead)
        return;
    if (s_on == 3) {
        gevrAvatarCaptureTest(pose, pl);
        return;
    }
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
        const int right = (role == GUNRIGHT) != (s_on == 2);
        const float side = right ? 20.0f : -20.0f;

        for (int k = 0; k < 3; k++)
            pose->hand[role].pos[k] = side * basis[0][k] - 30.0f * basis[1][k] - 35.0f * basis[2][k];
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
}

#endif /* !GEVR_REMOTE_ARMS_LOGIC_ONLY */
