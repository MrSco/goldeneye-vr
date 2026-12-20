/* Unit tests for Discussion #423:
 * - Quantized per-hand grip/trigger gesture packing, unpacking, clamping, interpolation
 * - Floating VR remote arms eligibility (setting, remote living VR player, flat/bot/dead exclusion)
 * - Viewer visual style selection (N64, Project Bean, GoldenEye X)
 * - Hand model selection (watch arm, fist, grip, pointing, GE-X, held weapon)
 * - Remote player sleeve/cuff resolution (NetLobbySlot.hands -> GEVR_HANDS_*)
 * - Rig arm hiding helpers (joints 4..9, children, bend matrices vs torso/head/legs)
 */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "gevr_remote_arms.h"
#include "gevr_avatar_math.h"

static void testGestures(void)
{
    /* Exact 4-bit quantization across all 16x16 combinations */
    for (int g = 0; g <= 15; g++) {
        for (int t = 0; t <= 15; t++) {
            float gf = (float)g / 15.0f;
            float tf = (float)t / 15.0f;
            uint8_t packed = gevrPosePackGesture(gf, tf);
            assert((packed & 0x0F) == g);
            assert(((packed >> 4) & 0x0F) == t);
            assert(fabsf(gevrPoseGestureGrip(packed) - gf) < 1e-5f);
            assert(fabsf(gevrPoseGestureTrigger(packed) - tf) < 1e-5f);
        }
    }
    /* Out-of-range and non-finite inputs clamp cleanly to [0, 1] */
    assert(gevrPosePackGesture(-5.0f, 99.0f) == 0xF0);
    assert(gevrPosePackGesture(2.5f, -0.1f) == 0x0F);
    assert(gevrPosePackGesture(NAN, INFINITY) == 0x00);
    assert(gevrPosePackGesture(-INFINITY, NAN) == 0x00);

    /* Untracked hands have their gesture cleared by gevrPoseValidate */
    GevrAvatarPose p = {0};
    p.flags = GEVR_POSE_HEAD | GEVR_POSE_RIGHT;
    p.head.q[3] = p.hand[0].q[3] = 1.0f;
    p.hand_gesture[0] = 0xAB;
    p.hand_gesture[1] = 0xCD;
    assert(gevrPoseValidate(&p));
    assert(p.hand_gesture[0] == 0xAB);
    assert(p.hand_gesture[1] == 0x00);

    /* Smooth gesture interpolation across samples in gevrPoseSample */
    GevrPoseHistory h = {0};
    float anchor[3] = {0}, w[3];
    GevrAvatarPose a = {0}, b = {0}, out = {0};
    a.flags = b.flags = GEVR_POSE_HEAD | GEVR_POSE_RIGHT | GEVR_POSE_LEFT;
    a.head.q[3] = a.hand[0].q[3] = a.hand[1].q[3] = 1.0f;
    b.head.q[3] = b.hand[0].q[3] = b.hand[1].q[3] = 1.0f;
    a.hand_gesture[0] = gevrPosePackGesture(0.0f, 0.0f);
    a.hand_gesture[1] = gevrPosePackGesture(1.0f, 0.0f);
    b.hand_gesture[0] = gevrPosePackGesture(1.0f, 0.5f);
    b.hand_gesture[1] = gevrPosePackGesture(0.0f, 1.0f);
    gevrPosePush(&h, &a, anchor, 1, 1, 1000000);
    gevrPosePush(&h, &b, anchor, 1, 1, 1100000);
    /* Sample at t=0.5 (now = 1100000 -> presentation delay 50ms -> at = 1050000) */
    assert(gevrPoseSample(&h, 1100000, &out, w));
    assert(fabsf(gevrPoseGestureGrip(out.hand_gesture[0]) - 0.5f) < 0.08f);
    assert(fabsf(gevrPoseGestureTrigger(out.hand_gesture[0]) - 0.25f) < 0.08f);
    assert(fabsf(gevrPoseGestureGrip(out.hand_gesture[1]) - 0.5f) < 0.08f);
    assert(fabsf(gevrPoseGestureTrigger(out.hand_gesture[1]) - 0.5f) < 0.08f);
}

static void testEligibility(void)
{
    GevrAvatarPose pose = {0};
    float w[3] = { 1.0f, 1.0f, 1.0f };
    pose.flags = GEVR_POSE_HEAD | GEVR_POSE_RIGHT | GEVR_POSE_LEFT;

    /* Setting off -> never eligible */
    assert(!gevrRemoteArmsEligible(0, 1, &pose, w));
    /* Not remote living viewer (local, dead, bot) -> not eligible */
    assert(!gevrRemoteArmsEligible(1, 0, &pose, w));
    /* Eligible remote living VR player */
    assert(gevrRemoteArmsEligible(1, 1, &pose, w));
    /* Single tracked hand still eligible */
    pose.flags = GEVR_POSE_HEAD | GEVR_POSE_RIGHT;
    w[2] = 0.0f;
    assert(gevrRemoteArmsEligible(1, 1, &pose, w));
    /* Flat player / bot (flags == 0) -> not eligible */
    pose.flags = 0;
    assert(!gevrRemoteArmsEligible(1, 1, &pose, w));
    /* Head-only with no tracked hands -> not eligible */
    pose.flags = GEVR_POSE_HEAD;
    assert(!gevrRemoteArmsEligible(1, 1, &pose, w));
    /* Both hand weights faded to 0 -> not eligible */
    pose.flags = GEVR_POSE_HEAD | GEVR_POSE_RIGHT | GEVR_POSE_LEFT;
    w[1] = 0.0f; w[2] = 0.0f;
    assert(!gevrRemoteArmsEligible(1, 1, &pose, w));
}

static void testStyleAndHands(void)
{
    /* Viewer visual style selection */
    assert(gevrRemoteArmsSelectStyle(0, 0, 0) == GEVR_RSTYLE_N64);
    assert(gevrRemoteArmsSelectStyle(0, 1, 1) == GEVR_RSTYLE_BEAN);
    assert(gevrRemoteArmsSelectStyle(1, 1, 1) == GEVR_RSTYLE_GEX);
    assert(gevrRemoteArmsSelectStyle(1, 0, 1) == GEVR_RSTYLE_BEAN); /* GE-X unavailable falls back to Bean */
    assert(gevrRemoteArmsSelectStyle(1, 0, 0) == GEVR_RSTYLE_N64);  /* GE-X unavailable falls back to N64 */

    uint8_t relaxed = gevrPosePackGesture(0.0f, 0.0f);
    uint8_t point   = gevrPosePackGesture(0.9f, 0.0f);
    uint8_t clench  = gevrPosePackGesture(1.0f, 1.0f);
    uint8_t trig    = gevrPosePackGesture(0.0f, 0.8f);

    /* GE-X always selects articulated GE-X hand */
    assert(gevrRemoteArmsSelectHandModel(GEVR_RSTYLE_GEX, GUNRIGHT, 0, relaxed) == GEVR_RHAND_GEX);
    assert(gevrRemoteArmsSelectHandModel(GEVR_RSTYLE_GEX, GUNLEFT, 0, point) == GEVR_RHAND_GEX);
    assert(gevrRemoteArmsSelectHandModel(GEVR_RSTYLE_GEX, GUNRIGHT, 1, relaxed) == GEVR_RHAND_GEX);

    /* N64 and Bean follow identical hand model rules */
    for (int s = GEVR_RSTYLE_N64; s <= GEVR_RSTYLE_BEAN; s++) {
        GevrRemoteArmStyle style = (GevrRemoteArmStyle)s;
        /* Unarmed off-hand relaxed -> watch arm; gun-hand relaxed -> fist */
        assert(gevrRemoteArmsSelectHandModel(style, GUNLEFT, 0, relaxed) == GEVR_RHAND_WATCH_ARM);
        assert(gevrRemoteArmsSelectHandModel(style, GUNRIGHT, 0, relaxed) == GEVR_RHAND_FIST);
        /* Pointing (grip held, trigger open) -> pointing hand with animated index finger */
        assert(gevrRemoteArmsSelectHandModel(style, GUNLEFT, 0, point) == GEVR_RHAND_POINT);
        assert(gevrRemoteArmsSelectHandModel(style, GUNRIGHT, 0, point) == GEVR_RHAND_POINT);
        /* Clenched or trigger squeezed -> gripping hand */
        assert(gevrRemoteArmsSelectHandModel(style, GUNLEFT, 0, clench) == GEVR_RHAND_GRIP);
        assert(gevrRemoteArmsSelectHandModel(style, GUNRIGHT, 0, trig) == GEVR_RHAND_GRIP);
        /* Holding any weapon -> gripping hand regardless of gesture */
        assert(gevrRemoteArmsSelectHandModel(style, GUNRIGHT, 1, relaxed) == GEVR_RHAND_GRIP);
        assert(gevrRemoteArmsSelectHandModel(style, GUNLEFT, 1, relaxed) == GEVR_RHAND_GRIP);
    }
}

static void testCuffResolution(void)
{
    /* Explicit remote hands choice overrides character body cuff */
    assert(gevrRemoteArmsResolveCuff(1, CUFF_SNOW, 0, CUFF_JUNGLE) == CUFF_BROSNAN);
    assert(gevrRemoteArmsResolveCuff(2, CUFF_SNOW, 0, CUFF_JUNGLE) == CUFF_BLUE);
    assert(gevrRemoteArmsResolveCuff(3, CUFF_SNOW, 0, CUFF_JUNGLE) == CUFF_BOILER);
    assert(gevrRemoteArmsResolveCuff(4, CUFF_SNOW, 0, CUFF_JUNGLE) == CUFF_JUNGLE);
    assert(gevrRemoteArmsResolveCuff(5, CUFF_BLUE, 0, CUFF_JUNGLE) == CUFF_SNOW);
    /* Auto (0) uses body cuff when available */
    assert(gevrRemoteArmsResolveCuff(0, CUFF_JUNGLE, 0, CUFF_SNOW) == CUFF_JUNGLE);
    /* Auto with unknown body (-1) uses mission bondtype in co-op, blue suit in DM */
    assert(gevrRemoteArmsResolveCuff(0, -1, 1, CUFF_SNOW) == CUFF_SNOW);
    assert(gevrRemoteArmsResolveCuff(0, -1, 0, CUFF_SNOW) == CUFF_BLUE);
    /* Out-of-range hands value falls back safely */
    assert(gevrRemoteArmsResolveCuff(99, CUFF_BOILER, 0, CUFF_BLUE) == CUFF_BOILER);
}

static void testRigArmHiding(void)
{
    ModelNode nodes[14];
    union ModelRoData ro[14];
    ModelFileHeader hdr = {0};
    Model model = {0};
    memset(nodes, 0, sizeof(nodes));
    memset(ro, 0, sizeof(ro));

    /* Synthetic GoldenEye character skeleton:
     * 0: header, 1: pelvis (joint 1), 2: torso (joint 2), 3: head (joint 3),
     * 4/6/8: left shoulder/elbow/wrist, 5/7/9: right shoulder/elbow/wrist,
     * 10/11: left/right legs (joints 10, 11),
     * 12: DL child under left wrist (joint 8), 13: DL child under torso (joint 2). */
    nodes[0].Opcode = MODELNODE_OPCODE_HEADER;
    nodes[0].Data = &ro[0];
    int parents[12] = { -1, 0, 1, 2, 2, 2, 4, 5, 6, 7, 1, 1 };
    for (int j = 1; j <= 11; j++) {
        nodes[j].Opcode = MODELNODE_OPCODE_GROUP | 0x300; /* 3 matrices: primary + 2 bend */
        nodes[j].Data = &ro[j];
        nodes[j].Parent = &nodes[parents[j]];
        ro[j].Group.JointID = j;
        ro[j].Group.MatrixID0 = j * 3;
        ro[j].Group.MatrixID1 = j * 3 + 1;
        ro[j].Group.MatrixID2 = j * 3 + 2;
        if (!nodes[parents[j]].Child) nodes[parents[j]].Child = &nodes[j];
        else {
            ModelNode *c = nodes[parents[j]].Child;
            while (c->Next) c = c->Next;
            c->Next = &nodes[j];
        }
    }
    /* Leaf DL under left wrist (arm) and leaf DL under torso (not arm) */
    nodes[12].Opcode = MODELNODE_OPCODE_DL;
    nodes[12].Parent = &nodes[8];
    nodes[8].Child = &nodes[12];
    nodes[13].Opcode = MODELNODE_OPCODE_DL;
    nodes[13].Parent = &nodes[2];
    nodes[13].Next = nodes[2].Child;
    nodes[2].Child = &nodes[13];

    hdr.RootNode = &nodes[0];
    hdr.numMatrices = 40;
    model.obj = &hdr;

    /* Joint ID classification */
    for (int j = 0; j <= 15; j++) {
        assert(gevrRemoteArmsIsArmJoint(j) == (j >= 4 && j <= 9));
    }

    /* Node-in-arm classification */
    assert(!gevrRemoteArmsNodeInArm(&nodes[0]));
    assert(!gevrRemoteArmsNodeInArm(&nodes[1]));
    assert(!gevrRemoteArmsNodeInArm(&nodes[2]));
    assert(!gevrRemoteArmsNodeInArm(&nodes[3]));
    assert(!gevrRemoteArmsNodeInArm(&nodes[10]));
    assert(!gevrRemoteArmsNodeInArm(&nodes[11]));
    assert(!gevrRemoteArmsNodeInArm(&nodes[13])); /* torso DL preserved */
    for (int j = 4; j <= 9; j++) {
        assert(gevrRemoteArmsNodeInArm(&nodes[j]));
    }
    assert(gevrRemoteArmsNodeInArm(&nodes[12])); /* wrist child DL hidden */

    /* Matrix collection for Bean skin arm hiding */
    uint8_t isArm[40];
    int marked = gevrRemoteArmsCollectArmMatrices(&model, isArm, 40);
    assert(marked == 6 * 3); /* 6 arm joints x 3 matrices each */
    for (int m = 0; m < 40; m++) {
        int joint = m / 3;
        int expect = (joint >= 4 && joint <= 9);
        assert(isArm[m] == expect);
    }

    /* Capped arms (shoulder holes): every arm matrix hangs from its own shoulder,
     * the left arm's (joints 4, 6, 8) from joint 4's matrix, the right's from 5's */
    int16_t hubOf[40];
    assert(gevrRemoteArmsCollectArmHubs(&model, hubOf, 40) == marked);
    for (int m = 0; m < 40; m++) {
        int joint = m / 3;
        int expect = (joint >= 4 && joint <= 9) ? ((joint & 1) == 0 ? 4 * 3 : 5 * 3) : -1;
        assert(hubOf[m] == expect);
    }
    /* The palette: the rest untouched, each arm matrix shrunk onto its shoulder's origin */
    Mtxf posed[40], capped[40];
    for (int m = 0; m < 40; m++) {
        float a = 0.3f * m, c = cosf(a), s = sinf(a), k = 1.0f + 0.01f * m;
        memset(&posed[m], 0, sizeof(posed[m]));
        posed[m].m[0][0] = c * k; posed[m].m[0][1] = s * k;
        posed[m].m[1][0] = -s * k; posed[m].m[1][1] = c * k;
        posed[m].m[2][2] = k;
        posed[m].m[3][0] = 10.0f * m; posed[m].m[3][1] = 100.0f - m; posed[m].m[3][2] = 3.0f * m;
        posed[m].m[3][3] = 1.0f;
    }
    gevrRemoteArmsCapPalette(posed, capped, 40, hubOf);
    for (int m = 0; m < 40; m++) {
        if (hubOf[m] < 0) {
            assert(memcmp(&capped[m], &posed[m], sizeof(Mtxf)) == 0);
            continue;
        }
        /* a vertex 600 units out on the arm (a whole GE arm) lands within a unit of the shoulder */
        for (int r = 0; r < 3; r++) {
            float len = sqrtf(capped[m].m[r][0] * capped[m].m[r][0] + capped[m].m[r][1] * capped[m].m[r][1]
                              + capped[m].m[r][2] * capped[m].m[r][2]);
            assert(len * 600.0f < 1.0f && len > 0.0f);
        }
        for (int c = 0; c < 3; c++)
            assert(capped[m].m[3][c] == posed[hubOf[m]].m[3][c]);
        assert(capped[m].m[3][3] == 1.0f);
    }
}

static void apply(const Mtxf *m, const float p[3], float out[3])
{
    for (int i = 0; i < 3; i++)
        out[i] = p[0] * m->m[0][i] + p[1] * m->m[1][i] + p[2] * m->m[2][i] + m->m[3][i];
}

static float dist3(const float a[3], const float b[3])
{
    return sqrtf((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
}

/* #423: one frame for every floating hand, first person's; the sleeve shortened
 * about its wrist; the held gun never mirrored */
static void testHandFrame(void)
{
    const float fit[3] = { 2.74f, 1.94f, -12.35f };
    const float pos[3] = { 100.0f, 50.0f, -30.0f };
    /* a grip turned 90 degrees: right = +Z, up = +Y, back = -X */
    const float right[3] = { 0, 0, 1 }, up[3] = { 0, 1, 0 }, back[3] = { -1, 0, 0 };
    float grip[3], at[3], o[3] = { 0, 0, 0 }, ox[3] = { 1, 0, 0 };
    Mtxf fr, fl, sq, gun, base;

    gevrRemoteArmsGripPoint(fit, grip);
    /* gevrStereoGunMatrix: the model origin (fit right, up, 12 + back) cm from the grip */
    assert(fabsf(grip[0] - 2.74f / 0.085f) < 1e-3f);
    assert(fabsf(grip[1] + 1.94f / 0.085f) < 1e-3f);
    assert(fabsf(grip[2] - (12.0f - 12.35f) / 0.085f) < 1e-3f);
    for (int left = 0; left < 2; left++) {
        Mtxf *f = left ? &fl : &fr;
        gevrRemoteArmsHandFrame(pos, right, up, back, left, 0.05f, grip, f);
        apply(f, grip, at);
        assert(dist3(at, pos) < 1e-3f);                         /* the grip point on the tracked grip */
        assert((gevrRemoteArmsDet3(f) < 0.0f) == left);         /* (-right, up, -back) is proper: the left hand mirrored */
        apply(f, o, at);
        {
            float want[3];
            for (int i = 0; i < 3; i++)
                want[i] = pos[i] + (fit[0] * right[i] + fit[1] * up[i] + (12.0f + fit[2]) * back[i]) * 0.05f / 0.085f
                        * (i >= 0 ? 1.0f : 0.0f);
            if (!left)
                assert(dist3(at, want) < 1e-3f);                /* first person's origin, at this hand size */
        }
        apply(f, ox, at);
        {
            float o2[3];
            apply(f, o, o2);
            assert(fabsf(dist3(at, o2) - 0.05f) < 1e-5f);       /* a model unit is the hand's unit */
        }
    }

    /* the sleeve along +Z from (0,0,10): [0, 300] onto [-10, 80] */
    {
        const float axis[3] = { 0, 0, 1 }, wrist[3] = { 0, 0, 10 };
        float p[3], q[3];
        gevrRemoteArmsSleeveSquash(axis, wrist, 300.0f, -10.0f, 80.0f, &sq);
        p[0] = 5; p[1] = -7; p[2] = 10;
        apply(&sq, p, q);
        assert(fabsf(q[0] - 5) < 1e-4f && fabsf(q[1] + 7) < 1e-4f && fabsf(q[2] - 0.0f) < 1e-4f);
        p[2] = 310;
        apply(&sq, p, q);
        assert(fabsf(q[0] - 5) < 1e-4f && fabsf(q[1] + 7) < 1e-4f && fabsf(q[2] - 90.0f) < 1e-3f);
    }

    /* drawn whole (#423): [0, 300] onto [-10, 290] only moves it, nothing shortened */
    {
        const float axis[3] = { 0, 0, 1 }, wrist[3] = { 0, 0, 10 };
        float p[3] = { 5, -7, 10 }, q[3];
        gevrRemoteArmsSleeveSquash(axis, wrist, 300.0f, -10.0f, 290.0f, &sq);
        for (int k = 0; k < 3; k++) {
            p[2] = 10.0f + 150.0f * k;
            apply(&sq, p, q);
            assert(fabsf(q[0] - 5) < 1e-4f && fabsf(q[1] + 7) < 1e-4f && fabsf(q[2] - (p[2] - 10.0f)) < 1e-3f);
        }
    }

    /* the sleeve's other half: itself mirrored across its cut, n . p = d (n not unit) */
    {
        const float plane[4] = { 0.0f, 2.0f, 0.0f, 10.0f };   /* y = 5 */
        const float zero[4] = { 0, 0, 0, 3 };
        Mtxf mir;
        float p[3] = { 1, 7, 2 }, q[3], r[3];
        gevrRemoteArmsSeamMirror(plane, &mir);
        apply(&mir, p, q);
        assert(fabsf(q[0] - 1) < 1e-5f && fabsf(q[1] - 3) < 1e-5f && fabsf(q[2] - 2) < 1e-5f);
        apply(&mir, q, r);
        assert(dist3(r, p) < 1e-5f);                             /* twice is the sleeve again */
        p[1] = 5;
        apply(&mir, p, q);
        assert(dist3(q, p) < 1e-5f);                             /* the cut stays where it is: the halves meet */
        assert(gevrRemoteArmsDet3(&mir) < 0.0f);                 /* mirrored: drawn with the winding flipped */
        gevrRemoteArmsSeamMirror(zero, &mir);                    /* no plane: left as it is */
        apply(&mir, p, q);
        assert(dist3(q, p) < 1e-6f && gevrRemoteArmsDet3(&mir) > 0.0f);
    }

    /* the gun: proper in both hands, at the character's scale, its origin where the fit puts it */
    {
        Mtxf gunFit;
        float g0[3] = { 0, 0, 0 }, at2[3], want[3];
        memset(&gunFit, 0, sizeof(gunFit));
        gunFit.m[0][2] = -0.97f;   /* barrel -X to the model's +Z */
        gunFit.m[1][0] = -0.97f;
        gunFit.m[2][1] = 0.97f;
        gunFit.m[3][0] = 8; gunFit.m[3][1] = -92; gunFit.m[3][2] = -110;
        gunFit.m[3][3] = 1;
        for (int left = 0; left < 2; left++) {
            const Mtxf *f = left ? &fl : &fr;
            gevrRemoteArmsGunBase(&gunFit, 8.0f, f, 0.2f, &gun);
            assert(gevrRemoteArmsDet3(&gun) > 0.0f);
            for (int r = 0; r < 3; r++) {
                float len = sqrtf(gun.m[r][0] * gun.m[r][0] + gun.m[r][1] * gun.m[r][1] + gun.m[r][2] * gun.m[r][2]);
                assert(fabsf(len - 0.2f) < 1e-5f);
            }
            /* the gun's middle (y = 8) where the fit and the hand's frame put it */
            {
                float mid[3] = { 0, 8, 0 }, ppk[3];
                apply(&gunFit, mid, ppk);
                apply(f, ppk, want);
                apply(&gun, mid, at2);
                assert(dist3(at2, want) < 1e-3f);
            }
            (void)g0;
            /* the barrel forward (-back) in both hands */
            {
                float b0[3] = { 0, 8, 0 }, b1[3] = { -100, 8, 0 }, p0[3], p1[3];
                apply(&gun, b0, p0);
                apply(&gun, b1, p1);
                assert((p1[0] - p0[0]) * -back[0] + (p1[1] - p0[1]) * -back[1] + (p1[2] - p0[2]) * -back[2] > 0.0f);
            }
        }
        (void)base;
    }
}

int main(void)
{
    testGestures();
    testEligibility();
    testStyleAndHands();
    testCuffResolution();
    testRigArmHiding();
    testHandFrame();
    puts("PASS: remote arms: gesture pack/unpack/lerp, eligibility, style/hand selection, cuff resolution, rig arm hiding, capped shoulders, hand frame, sleeve whole, its mirrored half, gun base");
    return 0;
}
