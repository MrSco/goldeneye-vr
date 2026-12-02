/* Frames between game ticks (gevr_interp.c, docs/high-refresh.md): the tags,
 * the slot keys, the blend and the timeline, run natively (test_interp.py). */
#include "gevr_interp.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define TICK 16666667LL
#define P144 6944444LL   /* 144 Hz: the delay is three periods, 20.8 ms */

static int near(double a, double b, double eps) { return fabs(a - b) <= eps; }

/* A camera as the game hands it over, kept here to build what fast3d would see */
typedef struct Cam { float pos[3], look[3], up[3], scale, p00, p11; double r[9]; } Cam;

static void cam_basis(Cam *c)
{
    double back[3], right[3], up[3], len = 0;
    for (int i = 0; i < 3; i++) len += (double)c->look[i] * c->look[i];
    len = sqrt(len);
    for (int i = 0; i < 3; i++) back[i] = -c->look[i] / len;
    right[0] = c->up[1] * back[2] - c->up[2] * back[1];
    right[1] = c->up[2] * back[0] - c->up[0] * back[2];
    right[2] = c->up[0] * back[1] - c->up[1] * back[0];
    len = sqrt(right[0] * right[0] + right[1] * right[1] + right[2] * right[2]);
    for (int i = 0; i < 3; i++) right[i] /= len;
    up[0] = back[1] * right[2] - back[2] * right[1];
    up[1] = back[2] * right[0] - back[0] * right[2];
    up[2] = back[0] * right[1] - back[1] * right[0];
    for (int i = 0; i < 3; i++) { c->r[i * 3] = right[i]; c->r[i * 3 + 1] = up[i]; c->r[i * 3 + 2] = back[i]; }
}

static void send_cam(int view, const Cam *c, uint32_t seq, int cut)
{
    float proj[16] = { 0 };   /* only the scales matter here; the rest as guPerspective's */
    proj[0] = c->p00;
    proj[5] = c->p11;
    proj[10] = -1.0f;
    proj[11] = -1.0f;
    proj[14] = -2.0f;
    gevrInterpCamera(view, c->pos, c->look, c->up, c->scale, proj, seq, cut);
}

/* world point (game units) to the eye space fast3d's replay works in (scaled) */
static void to_eye(const Cam *c, const double world[3], double eye[3])
{
    for (int i = 0; i < 3; i++) {
        eye[i] = 0;
        for (int k = 0; k < 3; k++) eye[i] += c->r[k * 3 + i] * (world[k] - c->pos[k]) * c->scale;
    }
}

/* fast3d's model x projection (row vectors) for an unrotated model at world point t:
 * model units are scaled world units, like the game's matrices */
static void make_mp(const Cam *c, const double t[3], float mp[4][4])
{
    double eye[3];
    to_eye(c, t, eye);
    memset(mp, 0, sizeof(float) * 16);
    for (int k = 0; k < 3; k++) {          /* model axis k in the eye: R^T e_k */
        const double ex = c->r[k * 3 + 0], ey = c->r[k * 3 + 1], ez = c->r[k * 3 + 2];
        mp[k][0] = (float)(c->p00 * ex);
        mp[k][1] = (float)(c->p11 * ey);
        mp[k][2] = (float)(-ez);
        mp[k][3] = (float)(-ez);
    }
    mp[3][0] = (float)(c->p00 * eye[0]);
    mp[3][1] = (float)(c->p11 * eye[1]);
    mp[3][2] = (float)(-eye[2]);
    mp[3][3] = (float)(-eye[2]);
}

static void apply(const float *m, const double in[3], double out[3])
{
    for (int i = 0; i < 3; i++) out[i] = m[i] * in[0] + m[4 + i] * in[1] + m[8 + i] * in[2] + m[12 + i];
}

static void expect_eye(const double got[3], const double want[3], double eps, const char *what)
{
    if (!near(got[0], want[0], eps) || !near(got[1], want[1], eps) || !near(got[2], want[2], eps)) {
        fprintf(stderr, "%s: got (%g %g %g) want (%g %g %g)\n", what, got[0], got[1], got[2], want[0], want[1], want[2]);
        assert(0);
    }
}

static void test_tags(void)
{
    assert((GEVR_INTERP_TAG_PROP(1599, 1) & GEVR_INTERP_TAG_MASK) == GEVR_INTERP_TAG_PREFIX);
    assert((GEVR_INTERP_TAG_VIEW(7) & GEVR_INTERP_TAG_MASK) == GEVR_INTERP_TAG_PREFIX);
    assert(GEVR_INTERP_TAG_PROP(0, 0) != GEVR_INTERP_TAG_NONE);
    assert(GEVR_INTERP_TAG_PROP(5, 0) != GEVR_INTERP_TAG_PROP(5, 1));
    assert(GEVR_INTERP_TAG_PROP(5, 1) != GEVR_INTERP_TAG_PROP(6, 0));
    /* glass shards (200 at most) past every prop index and below the bodies */
    assert(GEVR_INTERP_SHARD_BASE >= 1600 && GEVR_INTERP_SHARD_BASE + 200 <= GEVR_INTERP_BODY_BASE);
    /* effect parts (explosion.c): past the props, in order, before the shards */
    assert(GEVR_INTERP_FLARE_BASE >= 1600 && GEVR_INTERP_FLARE_BASE + 100 * 40 <= GEVR_INTERP_PUFF_BASE);
    assert(GEVR_INTERP_PUFF_BASE + 100 * 10 <= GEVR_INTERP_FLECK_BASE);
    assert(GEVR_INTERP_FLECK_BASE + 200 <= GEVR_INTERP_FLECK_END && GEVR_INTERP_FLECK_END <= GEVR_INTERP_SPARK_BASE);
    assert(GEVR_INTERP_SPARK_BASE + 100 + 50 <= GEVR_INTERP_SPARK_END && GEVR_INTERP_SPARK_END <= GEVR_INTERP_SHARD_BASE);
    assert(GEVR_INTERP_TAG_EFFECT(GEVR_INTERP_FLARE_BASE) != GEVR_INTERP_TAG_PROP(1599, 0));
    /* ragdoll bodies (24 at most) past every prop index, within the tag's 13 bits */
    assert(GEVR_INTERP_TAG_BODY(0) != GEVR_INTERP_TAG_PROP(1599, 0) && GEVR_INTERP_BODY_BASE > 1600);
    assert(GEVR_INTERP_BODY_BASE + 23 <= 0x1FFF && GEVR_INTERP_TAG_BODY(23) == GEVR_INTERP_TAG_PROP(GEVR_INTERP_BODY_BASE + 23, 0));
    assert(GEVR_INTERP_TAG_VIEW(0) != GEVR_INTERP_TAG_NONE);
    /* the fresh mark is no prop's, view's, model's or the closing tag */
    assert((GEVR_INTERP_TAG_FRESH & 0xE000u) == 0 && GEVR_INTERP_TAG_FRESH != GEVR_INTERP_TAG_NONE);
    /* a model tag is neither a prop's, a view's nor the closing one */
    assert((GEVR_INTERP_TAG_MODEL(0x1FFF) & 0xC000u) == 0 && GEVR_INTERP_TAG_MODEL(0) != GEVR_INTERP_TAG_NONE);
    /* the other port tags around it stay out (0x5667: the MR room pass) */
    assert((0x56670000u & GEVR_INTERP_TAG_MASK) != GEVR_INTERP_TAG_PREFIX);
    assert((0x56690000u & GEVR_INTERP_TAG_MASK) != GEVR_INTERP_TAG_PREFIX);
}

static void rot_z(double deg, double s, double tx, double w[12])
{
    const double a = deg * M_PI / 180.0;
    memset(w, 0, sizeof(double) * 12);
    w[0] = cos(a) * s; w[1] = -sin(a) * s;
    w[4] = sin(a) * s; w[5] = cos(a) * s;
    w[10] = s;
    w[3] = tx;
}

static void test_math(void)
{
    double a[12], b[12], o[12], inv[12], id[12];
    rot_z(0, 2, 0, a);
    rot_z(60, 2, 30, b);
    gevrInterpBlend(a, b, 0.5, o);
    /* the axis is 30 degrees round and still twice as long: no cos(theta/2) shrink */
    assert(near(sqrt(o[0] * o[0] + o[4] * o[4]), 2.0, 1e-9));
    assert(near(atan2(o[4], o[0]) * 180.0 / M_PI, 30.0, 1e-9));
    assert(near(o[3], 15.0, 1e-12));
    gevrInterpBlend(a, b, 0.0, o);
    for (int k = 0; k < 12; k++) assert(near(o[k], a[k], 1e-12));
    gevrInterpBlend(a, b, 1.0, o);
    for (int k = 0; k < 12; k++) assert(near(o[k], b[k], 1e-12));

    assert(gevrInterpInvert(b, inv));
    gevrInterpMultiply(b, inv, id);
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 4; j++) assert(near(id[i * 4 + j], (i == j) ? 1.0 : 0.0, 1e-12));
    double flat[12] = {0};
    assert(!gevrInterpInvert(flat, inv));

    /* one thing a tick apart: a small turn, a step; not a half turn or a jump */
    rot_z(20, 1, 0, a); rot_z(0, 1, 50, b);
    assert(gevrInterpPlausible(a, b, 100));
    assert(!gevrInterpPlausible(a, b, 40));
    rot_z(90, 1, 0, a); rot_z(0, 1, 0, b);
    assert(!gevrInterpPlausible(a, b, 100));
    rot_z(0, 3, 0, a); rot_z(0, 1, 0, b);
    assert(!gevrInterpPlausible(a, b, 100));

    assert(gevrInterpAlphaAt(5, 0, 10) == 0.5);
    assert(gevrInterpAlphaAt(-5, 0, 10) == 0.0);
    assert(gevrInterpAlphaAt(50, 0, 10) == 1.0);
    assert(gevrInterpAlphaAt(5, 10, 10) == 1.0);
}

/* one game frame: a prop at a world point, drawn from a camera */
static uint16_t frame(int64_t now, const Cam *c, uint32_t seq, int cut, int prop, const double t[3])
{
    float mp[4][4];
    send_cam(0, c, seq, cut);
    gevrInterpFrameBegin(now, P144, 1);
    gevrInterpTag(GEVR_INTERP_TAG_VIEW(0));
    gevrInterpTag(GEVR_INTERP_TAG_PROP(prop, 0));
    make_mp(c, t, mp);
    const uint16_t slot = gevrInterpMatrix(mp, 0);
    gevrInterpTag(GEVR_INTERP_TAG_NONE);
    return slot;
}

static void test_guard_walks(Cam cam, const char *what)
{
    const int64_t t0 = 5000000000LL;
    const double a[3] = { 10, 0, -300 }, b[3] = { 18, 2, -296 };
    double eyeA[3], eyeB[3], got[3], tick[3], want[3];

    gevrInterpFrameBegin(0, P144, 0);   /* off: forget everything */
    cam_basis(&cam);
    assert(frame(t0, &cam, 100, 1, 7, a));
    uint16_t s = frame(t0 + TICK, &cam, 101, 0, 7, b);
    assert(s);
    to_eye(&cam, a, eyeA);
    to_eye(&cam, b, eyeB);

    /* the tick's own frame: the delayed target (20.8 ms back) is before the
     * last frame, so it shows the guard where the frame before had him */
    assert(near(gevrInterpTickAlpha(), 0.0, 1e-6));
    const float *fix = gevrInterpTickFix(s);
    assert(fix);
    apply(fix, eyeB, tick);
    expect_eye(tick, eyeA, 1e-3 * cam.scale, what);
    unsigned slots, matched, moving;
    gevrInterpStats(&slots, &matched, &moving);
    assert(slots == 1 && matched == 1 && moving == 1);

    /* 12 ms on: alpha (now - 20.8 ms - prev) / tick = 0.45; the refresh moves the
     * already drawn (tick-placed) guard on from there */
    const int64_t later = t0 + TICK + 12000000;
    assert(gevrInterpRedrawPrepare(later) == 1);
    const double alpha = (double)(later - 3 * P144 - t0) / (double)TICK;
    assert(near(gevrInterpRedrawAlpha(), alpha, 1e-5));
    fix = gevrInterpRedrawFix(s);
    assert(fix);
    apply(fix, tick, got);
    for (int i = 0; i < 3; i++) want[i] = eyeA[i] + (eyeB[i] - eyeA[i]) * alpha;
    expect_eye(got, want, 1e-3 * cam.scale, what);

    /* long after: the last frame exactly */
    assert(gevrInterpRedrawPrepare(t0 + 3 * TICK) == 1);
    apply(gevrInterpRedrawFix(s), tick, got);
    expect_eye(got, eyeB, 1e-3 * cam.scale, what);
}

static void test_pairs(void)
{
    const int64_t t0 = 9000000000LL;
    Cam cam = { {0, 0, 0}, {0, 0, -1}, {0, 1, 0}, 1, 1, 1, {0} };
    const double a[3] = { 0, 0, -100 }, b[3] = { 5, 0, -100 }, far[3] = { 9000, 0, -100 };
    cam_basis(&cam);

    /* the camera walks, the crate stands: nothing of its own to blend */
    gevrInterpFrameBegin(0, P144, 0);
    frame(t0, &cam, 1, 1, 3, a);
    Cam walked = cam;
    walked.pos[0] = 4;
    cam_basis(&walked);
    uint16_t s = frame(t0 + TICK, &walked, 2, 0, 3, a);
    assert(s && !gevrInterpTickFix(s));
    unsigned slots, matched, moving;
    gevrInterpStats(&slots, &matched, &moving);
    assert(matched == 1 && moving == 0);   /* paired, but nothing to move */

    /* a jump across the map (respawn, a reused prop slot): drawn where it is */
    s = frame(t0 + 2 * TICK, &walked, 3, 0, 3, far);
    assert(s && !gevrInterpTickFix(s));
    /* a cut (teleport, stage): nothing pairs across it */
    s = frame(t0 + 3 * TICK, &walked, 4, 1, 3, b);
    s = frame(t0 + 4 * TICK, &walked, 5, 1, 3, a);
    assert(s && !gevrInterpTickFix(s));
    /* another prop index is another thing, however close */
    s = frame(t0 + 5 * TICK, &walked, 6, 0, 4, b);
    assert(s && !gevrInterpTickFix(s));
    /* a gap of game frames past six ticks: no pair */
    frame(t0 + 6 * TICK, &walked, 7, 0, 4, a);
    s = frame(t0 + 14 * TICK, &walked, 15, 0, 4, b);
    assert(s && !gevrInterpTickFix(s));
    /* the same game frame drawn again (a pause, a stall) keeps its pairs */
    frame(t0 + 15 * TICK, &walked, 16, 0, 4, a);
    s = frame(t0 + 16 * TICK, &walked, 17, 0, 4, b);
    assert(gevrInterpTickFix(s));
    s = frame(t0 + 16 * TICK + 3000000, &walked, 17, 0, 4, b);
    assert(gevrInterpTickFix(s));

    /* off: nothing kept, every slot 0 */
    gevrInterpFrameBegin(t0, P144, 0);
    gevrInterpTag(GEVR_INTERP_TAG_PROP(4, 0));
    float mp[4][4];
    make_mp(&walked, a, mp);
    assert(gevrInterpMatrix(mp, 0) == 0);
}

/* g_Props[0], the first prop on every level (initobjects.c g_FreeProps), in its
 * opaque pass: its tag is a tag like any other, kept and paired */
static void test_prop_zero(void)
{
    const int64_t t0 = 10000000000LL;
    Cam cam = { {0, 0, 0}, {0, 0, -1}, {0, 1, 0}, 1, 1, 1, {0} };
    const double a[3] = { 0, 0, -100 }, b[3] = { 5, 0, -100 };
    cam_basis(&cam);
    gevrInterpFrameBegin(0, P144, 0);
    assert(frame(t0, &cam, 1, 1, 0, a));
    const uint16_t s = frame(t0 + TICK, &cam, 2, 0, 0, b);
    assert(s && gevrInterpTickFix(s));
    unsigned slots, matched, moving;
    gevrInterpStats(&slots, &matched, &moving);
    assert(slots == 1 && matched == 1);
}

/* A pooled spark's slot freed and filled again by the next hit, close by: the new
 * spark is drawn where it is (not slid from the old one's hole), and pairs with
 * itself from the frame after. The pools mark a slot's first draw in each view
 * and pass (gevrInterpFirstShow). */
static uint16_t frame_fresh(int64_t now, const Cam *c, uint32_t seq, uint32_t index, int fresh, const double t[3])
{
    float mp[4][4];
    send_cam(0, c, seq, 0);
    gevrInterpFrameBegin(now, P144, 1);
    gevrInterpTag(GEVR_INTERP_TAG_VIEW(0));
    gevrInterpTag(GEVR_INTERP_TAG_EFFECT(index));
    if (fresh) gevrInterpTag(GEVR_INTERP_TAG_FRESH);
    make_mp(c, t, mp);
    const uint16_t slot = gevrInterpMatrix(mp, -1);
    gevrInterpTag(GEVR_INTERP_TAG_NONE);
    return slot;
}

static void test_fresh(void)
{
    const int64_t t0 = 11000000000LL;
    const uint32_t spark = GEVR_INTERP_SPARK_BASE + 4;
    Cam cam = { {0, 0, 0}, {0, 0, -1}, {0, 1, 0}, 1, 1, 1, {0} };
    const double old[3] = { 0, 0, -100 }, hit[3] = { 30, 5, -100 }, on[3] = { 32, 6, -100 };
    cam_basis(&cam);
    gevrInterpFrameBegin(0, P144, 0);
    send_cam(0, &cam, 1, 1);
    frame_fresh(t0, &cam, 1, spark, 1, old);
    uint16_t s = frame_fresh(t0 + TICK, &cam, 2, spark, 1, hit);   /* the slot filled again */
    assert(s && !gevrInterpTickFix(s));
    assert(gevrInterpRedrawPrepare(t0 + TICK + 9000000) == 0 && !gevrInterpRedrawFix(s));
    s = frame_fresh(t0 + 2 * TICK, &cam, 3, spark, 0, on);           /* then itself */
    assert(s && gevrInterpTickFix(s));

    /* the marks: each view and pass's first draw since the slot was filled */
    uint16_t shown = 0;
    assert(gevrInterpFirstShow(&shown, 0, 0) && !gevrInterpFirstShow(&shown, 0, 0));
    assert(gevrInterpFirstShow(&shown, 0, 1) && gevrInterpFirstShow(&shown, 3, 0));
    assert(!gevrInterpFirstShow(&shown, 3, 0) && !gevrInterpFirstShow(&shown, 0xFF, 0));
    assert(gevrInterpFirstShow(&shown, 7, 1) && shown == (1u | 2u | (1u << 6) | (1u << 15)));
}

/* The slot cap: a prop opened with fewer than GEVR_INTERP_PROP_RESERVE slots left is
 * kept not at all (drawn as the game placed it, counted), never cut in two; the
 * props before it are kept whole. A refresh's serial moves on with each prepare. */
static void test_slot_cap(void)
{
    const int64_t t0 = 13000000000LL;
    Cam cam = { {0, 0, 0}, {0, 0, -1}, {0, 1, 0}, 1, 1, 1, {0} };
    const double at[3] = { 0, 0, -100 };
    float mp[4][4];
    cam_basis(&cam);
    make_mp(&cam, at, mp);
    gevrInterpFrameBegin(0, P144, 0);
    const unsigned before = gevrInterpOverflows();
    send_cam(0, &cam, 900, 1);
    gevrInterpFrameBegin(t0, P144, 1);
    gevrInterpTag(GEVR_INTERP_TAG_VIEW(0));
    const unsigned props = GEVR_INTERP_SLOTS / 200;
    unsigned kept = 0, refused = 0;
    for (unsigned p = 0; p < props + 2; p++) {
        gevrInterpTag(GEVR_INTERP_TAG_PROP(p, 0));
        unsigned got = 0;
        for (int j = 0; j < 200; j++) got += gevrInterpMatrix(mp, j) != 0;
        assert(got == 0 || got == 200);   /* all of a prop, or none of it */
        if (got) kept++; else refused++;
    }
    gevrInterpTag(GEVR_INTERP_TAG_NONE);
    assert(kept == (GEVR_INTERP_SLOTS - GEVR_INTERP_PROP_RESERVE) / 200 + 1 && refused == props + 2 - kept);
    assert(gevrInterpOverflows() == before + refused);
    assert(gevrInterpPeakSlots() >= kept * 200);
    const uint32_t serial = gevrInterpRedrawSerial();
    gevrInterpRedrawPrepare(t0 + 5000000);
    assert(gevrInterpRedrawSerial() != serial && gevrInterpRedrawMoving() == 0);
}

/* a skinned guard: one matrix per joint, keyed by the joint's place in the model's
 * block; a joint hidden this frame must not shift the others */
static void test_joints(void)
{
    const int64_t t0 = 12000000000LL;
    Cam cam = { {0, 0, 0}, {0, 0, -1}, {0, 1, 0}, 1, 1, 1, {0} };
    const double j0[3] = { 0, 0, -100 }, j1[3] = { 0, 10, -100 }, j2[3] = { 0, 20, -100 };
    const double j2b[3] = { 3, 20, -100 };
    float mp[4][4];
    double eye[3], got[3], want[3];
    cam_basis(&cam);
    gevrInterpFrameBegin(0, P144, 0);

    send_cam(0, &cam, 50, 1);
    gevrInterpFrameBegin(t0, P144, 1);
    gevrInterpTag(GEVR_INTERP_TAG_VIEW(0));
    gevrInterpTag(GEVR_INTERP_TAG_PROP(9, 0));
    gevrInterpModelSegment();
    make_mp(&cam, j0, mp); gevrInterpMatrix(mp, 0);
    make_mp(&cam, j1, mp); gevrInterpMatrix(mp, 1);
    make_mp(&cam, j2, mp); gevrInterpMatrix(mp, 2);
    gevrInterpTag(GEVR_INTERP_TAG_NONE);

    send_cam(0, &cam, 51, 0);
    gevrInterpFrameBegin(t0 + TICK, P144, 1);
    gevrInterpTag(GEVR_INTERP_TAG_VIEW(0));
    gevrInterpTag(GEVR_INTERP_TAG_PROP(9, 0));
    gevrInterpModelSegment();
    make_mp(&cam, j0, mp); const uint16_t s0 = gevrInterpMatrix(mp, 0);
    make_mp(&cam, j2b, mp); const uint16_t s2 = gevrInterpMatrix(mp, 2);   /* joint 1 hidden */
    gevrInterpTag(GEVR_INTERP_TAG_NONE);
    assert(s0 && s2 && s0 != s2);
    assert(!gevrInterpTickFix(s0));        /* joint 0 stood still */
    to_eye(&cam, j2b, eye);
    apply(gevrInterpTickFix(s2), eye, got);
    to_eye(&cam, j2, want);
    expect_eye(got, want, 1e-3, "joint 2 pairs with joint 2");

    /* an effect (a fleck of debris, explosion.c): no model's matrices, its own from
     * the frame's pool, which looks like a different joint each frame; it is the
     * same fleck, and pairs */
    send_cam(0, &cam, 52, 0);
    gevrInterpFrameBegin(t0 + 2 * TICK, P144, 1);
    gevrInterpTag(GEVR_INTERP_TAG_VIEW(0));
    gevrInterpTag(GEVR_INTERP_TAG_EFFECT(GEVR_INTERP_FLECK_BASE + 3));
    make_mp(&cam, j0, mp); gevrInterpMatrix(mp, 37);
    gevrInterpTag(GEVR_INTERP_TAG_NONE);
    send_cam(0, &cam, 53, 0);
    gevrInterpFrameBegin(t0 + 3 * TICK, P144, 1);
    gevrInterpTag(GEVR_INTERP_TAG_VIEW(0));
    gevrInterpTag(GEVR_INTERP_TAG_EFFECT(GEVR_INTERP_FLECK_BASE + 3));
    make_mp(&cam, j1, mp); const uint16_t fleck = gevrInterpMatrix(mp, 52);
    gevrInterpTag(GEVR_INTERP_TAG_NONE);
    assert(fleck && gevrInterpTickFix(fleck));
    to_eye(&cam, j1, eye);
    apply(gevrInterpTickFix(fleck), eye, got);
    to_eye(&cam, j0, want);
    expect_eye(got, want, 1e-3, "a fleck pairs with itself, wherever the pool put its matrix");

    /* a guard's models drawn in another order, one of them left out (a muzzle
     * flash): each tagged model's joints pair with its own */
    send_cam(0, &cam, 54, 0);
    gevrInterpFrameBegin(t0 + 4 * TICK, P144, 1);
    gevrInterpTag(GEVR_INTERP_TAG_VIEW(0));
    gevrInterpTag(GEVR_INTERP_TAG_PROP(9, 0));
    gevrInterpTag(GEVR_INTERP_TAG_MODEL(77));  gevrInterpModelSegment();
    make_mp(&cam, j0, mp); gevrInterpMatrix(mp, 0);
    gevrInterpTag(GEVR_INTERP_TAG_MODEL(500)); gevrInterpModelSegment();
    make_mp(&cam, j2, mp); gevrInterpMatrix(mp, 0);
    gevrInterpTag(GEVR_INTERP_TAG_MODEL(31));  gevrInterpModelSegment();
    make_mp(&cam, j1, mp); gevrInterpMatrix(mp, 0);
    gevrInterpTag(GEVR_INTERP_TAG_NONE);
    send_cam(0, &cam, 55, 0);
    gevrInterpFrameBegin(t0 + 5 * TICK, P144, 1);
    gevrInterpTag(GEVR_INTERP_TAG_VIEW(0));
    gevrInterpTag(GEVR_INTERP_TAG_PROP(9, 0));
    gevrInterpTag(GEVR_INTERP_TAG_MODEL(31));  gevrInterpModelSegment();
    make_mp(&cam, j1, mp); const uint16_t m31 = gevrInterpMatrix(mp, 0);
    gevrInterpTag(GEVR_INTERP_TAG_MODEL(77));  gevrInterpModelSegment();
    make_mp(&cam, j2b, mp); const uint16_t m77 = gevrInterpMatrix(mp, 0);
    gevrInterpTag(GEVR_INTERP_TAG_NONE);
    assert(m31 && m77);
    assert(!gevrInterpTickFix(m31));   /* model 31 stood still: paired with itself */
    to_eye(&cam, j2b, eye);
    apply(gevrInterpTickFix(m77), eye, got);
    to_eye(&cam, j0, want);
    expect_eye(got, want, 1e-3, "a model pairs with its own id, drawn in another order");

    /* a matrix after the tag is closed belongs to nothing */
    make_mp(&cam, j0, mp);
    assert(gevrInterpMatrix(mp, 0) == 0);
    /* a view past the screen's (a barrel's own pass) keeps nothing */
    gevrInterpTag(GEVR_INTERP_TAG_VIEW(0xFF));
    gevrInterpTag(GEVR_INTERP_TAG_PROP(9, 0));
    assert(gevrInterpMatrix(mp, 0) == 0);
}

/* split screen: each view's draws are seen by its own camera */
static void test_views(void)
{
    const int64_t t0 = 15000000000LL;
    Cam c0 = { {0, 0, 0}, {0, 0, -1}, {0, 1, 0}, 1, 1, 1, {0} };
    Cam c1 = { {500, 40, -200}, {-1, 0, 0}, {0, 1, 0}, 1, 1.4f, 1.1f, {0} };
    const double a[3] = { 0, 0, -100 }, b[3] = { 6, 0, -104 };
    float mp[4][4];
    uint16_t s[2][2];
    cam_basis(&c0);
    cam_basis(&c1);
    gevrInterpFrameBegin(0, P144, 0);
    for (int f = 0; f < 2; f++) {
        const double *t = f ? b : a;
        send_cam(0, &c0, 70 + f, !f);
        send_cam(1, &c1, 70 + f, !f);
        gevrInterpFrameBegin(t0 + f * TICK, P144, 1);
        gevrInterpTag(GEVR_INTERP_TAG_VIEW(0));
        gevrInterpTag(GEVR_INTERP_TAG_PROP(2, 0));
        make_mp(&c0, t, mp); s[f][0] = gevrInterpMatrix(mp, 0);
        gevrInterpTag(GEVR_INTERP_TAG_NONE);
        gevrInterpTag(GEVR_INTERP_TAG_VIEW(1));
        gevrInterpTag(GEVR_INTERP_TAG_PROP(2, 0));
        make_mp(&c1, t, mp); s[f][1] = gevrInterpMatrix(mp, 0);
        gevrInterpTag(GEVR_INTERP_TAG_NONE);
    }
    for (int v = 0; v < 2; v++) {
        const Cam *c = v ? &c1 : &c0;
        double eye[3], got[3], want[3];
        float p00, p11;
        gevrInterpSlotProjection(s[1][v], &p00, &p11);
        assert(p00 == c->p00 && p11 == c->p11);
        to_eye(c, b, eye);
        apply(gevrInterpTickFix(s[1][v]), eye, got);
        to_eye(c, a, want);
        expect_eye(got, want, 1e-3, v ? "view 1" : "view 0");
    }
}

/* At 144 Hz the delay (three refreshes, 20.8 ms) is longer than a tick: the tick's
 * own frame shows the frame before last and the one before it, blended */
static void test_three_frames(void)
{
    const int64_t t0 = 30000000000LL;
    Cam cam = { {0, 0, 0}, {0, 0, -1}, {0, 1, 0}, 1, 1, 1, {0} };
    const double a[3] = { 0, 0, -100 }, b[3] = { 8, 0, -100 }, c[3] = { 16, 4, -100 };
    double eye[3], got[3], want[3], tick[3], world[3];
    cam_basis(&cam);
    gevrInterpFrameBegin(0, P144, 0);
    frame(t0, &cam, 300, 1, 1, a);
    frame(t0 + TICK, &cam, 301, 0, 1, b);
    const uint16_t s = frame(t0 + 2 * TICK, &cam, 302, 0, 1, c);
    /* target t0 + 2 ticks - 20.8 ms: a quarter tick before b */
    const double back = (double)(2 * TICK - 3 * P144) / (double)TICK;   /* 0.75 of the way a to b */
    assert(near(gevrInterpTickAlpha(), back - 1.0, 1e-5));
    to_eye(&cam, c, eye);
    apply(gevrInterpTickFix(s), eye, tick);
    for (int i = 0; i < 3; i++) world[i] = a[i] + (b[i] - a[i]) * back;
    to_eye(&cam, world, want);
    expect_eye(tick, want, 1e-3, "between the two frames before");
    /* a refresh later the target has crossed b: between b and c, and continuous */
    const int64_t later = t0 + 2 * TICK + 7000000;
    const double at = (double)(later - 3 * P144 - (t0 + TICK)) / (double)TICK;
    assert(at > 0.0 && gevrInterpRedrawPrepare(later) == 1);
    assert(near(gevrInterpRedrawAlpha(), at, 1e-5));
    apply(gevrInterpRedrawFix(s), tick, got);
    for (int i = 0; i < 3; i++) world[i] = b[i] + (c[i] - b[i]) * at;
    to_eye(&cam, world, want);
    expect_eye(got, want, 1e-3, "between the last two");
}

/* A view's own camera moves between ticks too (split screen, a spectator, third
 * person): a point the game frame's camera saw is put where the camera the
 * delayed timeline has would see it, for each view on its own. */
static Cam cam_at(double x, double z, double deg, float scale)
{
    const double a = deg * M_PI / 180.0;
    Cam c = { {(float)x, 30, (float)z}, {(float)sin(a), 0, (float)-cos(a)}, {0, 1, 0}, scale, 1.2f, 1.6f, {0} };
    cam_basis(&c);
    return c;
}

static void test_camera_moves(void)
{
    const int64_t t0 = 40000000000LL;
    const double still[3] = { 50, 0, -400 };
    const double pts[3][3] = { { 0, 0, -300 }, { 120, 60, -500 }, { -80, -20, -150 } };
    /* view 0 walks and turns, view 1 turns the other way, three ticks */
    Cam a[3], b[3];
    for (int f = 0; f < 3; f++) {
        a[f] = cam_at(10.0 * f, -4.0 * f, 2.0 * f, 0.13f);
        b[f] = cam_at(900, 300, 90.0 - 3.0 * f, 0.13f);
    }
    float mp[4][4], d[16];
    gevrInterpFrameBegin(0, P144, 0);
    for (int f = 0; f < 3; f++) {
        send_cam(0, &a[f], 400 + f, !f);
        send_cam(1, &b[f], 400 + f, !f);
        gevrInterpFrameBegin(t0 + f * TICK, P144, 1);
        gevrInterpTag(GEVR_INTERP_TAG_VIEW(0));
        gevrInterpTag(GEVR_INTERP_TAG_PROP(4, 0));
        make_mp(&a[f], still, mp);
        gevrInterpMatrix(mp, 0);
        gevrInterpTag(GEVR_INTERP_TAG_NONE);
        if (f == 0) assert(gevrInterpViewsPaired() == 0 && !gevrInterpViewDelta(0, 0, d));
    }
    assert(gevrInterpViewsPaired() == 3u);
    float proj[16];
    assert(gevrInterpViewProjection(1, proj) && proj[0] == b[2].p00 && proj[5] == b[2].p11);
    assert(!gevrInterpViewProjection(5, proj));
    /* the tick's frame: a quarter tick before the middle frame (three refreshes back) */
    const double back = (double)(2 * TICK - 3 * P144) / (double)TICK;
    for (int v = 0; v < 2; v++) {
        const Cam *c = v ? b : a;
        const Cam shown = v ? cam_at(900, 300, 90.0 - 3.0 * back, 0.13f)
                            : cam_at(10.0 * back, -4.0 * back, 2.0 * back, 0.13f);
        assert(gevrInterpViewDelta(v, 0, d));
        for (int k = 0; k < 3; k++) {
            double eye[3], got[3], want[3];
            to_eye(&c[2], pts[k], eye);
            apply(d, eye, got);
            to_eye(&shown, pts[k], want);
            expect_eye(got, want, 1e-3, v ? "view 1's camera, tick" : "view 0's camera, tick");
        }
    }
    /* a refresh later: between the last two frames */
    const int64_t later = t0 + 2 * TICK + 9000000;
    const double at = (double)(later - 3 * P144 - (t0 + TICK)) / (double)TICK;
    gevrInterpRedrawPrepare(later);
    for (int v = 0; v < 2; v++) {
        const Cam *c = v ? b : a;
        const Cam shown = v ? cam_at(900, 300, 90.0 - 3.0 * (1.0 + at), 0.13f)
                            : cam_at(10.0 * (1.0 + at), -4.0 * (1.0 + at), 2.0 * (1.0 + at), 0.13f);
        assert(gevrInterpViewDelta(v, 1, d));
        for (int k = 0; k < 3; k++) {
            double eye[3], got[3], want[3];
            to_eye(&c[2], pts[k], eye);
            apply(d, eye, got);
            to_eye(&shown, pts[k], want);
            expect_eye(got, want, 1e-3, v ? "view 1's camera, refresh" : "view 0's camera, refresh");
        }
    }
    /* a spectator switching whom it follows (no cut flag): a jump, not a swoop */
    Cam far = cam_at(5000, 3000, 0, 0.13f);
    send_cam(0, &far, 403, 0);
    send_cam(1, &b[2], 403, 0);
    gevrInterpFrameBegin(t0 + 3 * TICK, P144, 1);
    assert(gevrInterpViewsPaired() == 2u && !gevrInterpViewDelta(0, 0, d) && gevrInterpViewDelta(1, 0, d));
    /* a cut */
    send_cam(0, &far, 404, 0);
    send_cam(1, &b[2], 404, 1);
    gevrInterpFrameBegin(t0 + 4 * TICK, P144, 1);
    assert(gevrInterpViewsPaired() == 1u && !gevrInterpViewDelta(1, 0, d));
    /* a cut on a tick whose picture is never begun (a dropped frame, a VR
     * screen-pass frame): the next frame still does not pair across it */
    send_cam(1, &b[1], 405, 0);
    gevrInterpFrameBegin(t0 + 5 * TICK, P144, 1);
    assert(gevrInterpViewsPaired() & 2u);
    send_cam(1, &b[2], 406, 1);        /* the cut: no frame begun for it */
    send_cam(1, &b[2], 407, 0);
    gevrInterpFrameBegin(t0 + 7 * TICK, P144, 1);
    assert(!(gevrInterpViewsPaired() & 2u) && !gevrInterpViewDelta(1, 0, d));
    send_cam(1, &b[1], 408, 0);        /* taken: the frame after pairs again */
    gevrInterpFrameBegin(t0 + 8 * TICK, P144, 1);
    assert(gevrInterpViewsPaired() & 2u);
    /* views the renderer takes draws for */
    gevrInterpTag(GEVR_INTERP_TAG_VIEW(1));
    assert(gevrInterpView() == 1);
    gevrInterpTag(GEVR_INTERP_TAG_VIEW(0xFF));
    assert(gevrInterpView() == 0xFF);
}

/* A skinned body (Bean's GPU skins): its pose is blended with its placement, each
 * bone on the same timeline; a second skin at the same slot is told apart by
 * order, and another run of the same skin shares its entry. */
static void test_skins(void)
{
    const int64_t t0 = 50000000000LL;
    Cam cam = { {0, 0, 0}, {0, 0, -1}, {0, 1, 0}, 1, 1, 1, {0} };
    const double at[3] = { 0, 0, -200 };
    static float rows[3][2][GEVR_INTERP_BONES * 12];
    const uint32_t valid[2] = { 0x3u, 0 }, head[2] = { 0x1u, 0 };
    float mp[4][4];
    const float *shown = NULL;
    int skin[3][2];
    cam_basis(&cam);
    /* bone 0 lifts 9 units a frame, bone 1 slides 3; the second skin's bone 0 drops 6 */
    for (int f = 0; f < 3; f++) {
        memset(rows[f], 0, sizeof(rows[f]));
        for (int s = 0; s < 2; s++) {
            for (int b = 0; b < 2; b++) {
                float *r = &rows[f][s][b * 12];
                r[0] = r[5] = r[10] = 1.0f;
            }
        }
        rows[f][0][7] = 9.0f * f;
        rows[f][0][12 + 3] = 3.0f * f;
        rows[f][1][7] = -6.0f * f;
    }
    gevrInterpFrameBegin(0, P144, 0);
    for (int f = 0; f < 3; f++) {
        send_cam(0, &cam, 500 + f, !f);
        gevrInterpFrameBegin(t0 + f * TICK, P144, 1);
        gevrInterpTag(GEVR_INTERP_TAG_VIEW(0));
        gevrInterpTag(GEVR_INTERP_TAG_PROP(7, 0));
        make_mp(&cam, at, mp);
        const uint16_t slot = gevrInterpMatrix(mp, 0);
        skin[f][0] = gevrInterpSkin(slot, rows[f][0], valid, &shown);
        assert(skin[f][0] > 0 && (f == 0) == (shown == NULL));
        assert(gevrInterpSkin(slot, rows[f][0], valid, &shown) == skin[f][0]);   /* another run */
        skin[f][1] = gevrInterpSkin(slot, rows[f][1], head, &shown);
        assert(skin[f][1] > 0 && skin[f][1] != skin[f][0]);
        if (f == 2) {
            /* the tick's frame: 0.75 of the way from the first frame to the middle one */
            const double back = (double)(2 * TICK - 3 * P144) / (double)TICK;
            assert(shown != NULL && near(shown[7], -6.0 * back, 1e-4));
            assert(gevrInterpSkin(slot, rows[f][0], valid, &shown) == skin[f][0]);
            assert(shown != NULL && near(shown[7], 9.0 * back, 1e-4) && near(shown[12 + 3], 3.0 * back, 1e-4));
        }
        gevrInterpTag(GEVR_INTERP_TAG_NONE);
    }
    const int64_t later = t0 + 2 * TICK + 9000000;
    const double a = (double)(later - 3 * P144 - (t0 + TICK)) / (double)TICK;
    gevrInterpRedrawPrepare(later);
    const float *r0 = gevrInterpRedrawSkin(skin[2][0]), *r1 = gevrInterpRedrawSkin(skin[2][1]);
    assert(r0 != NULL && r1 != NULL);
    assert(near(r0[7], 9.0 * (1.0 + a), 1e-4) && near(r0[12 + 3], 3.0 * (1.0 + a), 1e-4));
    assert(near(r1[7], -6.0 * (1.0 + a), 1e-4));
    assert(gevrInterpRedrawSkin(0) == NULL && gevrInterpRedrawSkin(99) == NULL);
}

/* the timeline is the local walk's: an anchor handed over is used as it is */
static void test_align(void)
{
    const int64_t t0 = 20000000000LL;
    Cam cam = { {0, 0, 0}, {0, 0, -1}, {0, 1, 0}, 1, 1, 1, {0} };
    const double a[3] = { 0, 0, -100 }, b[3] = { 8, 0, -100 };
    cam_basis(&cam);
    gevrInterpFrameBegin(0, P144, 0);
    frame(t0, &cam, 200, 1, 1, a);
    /* the walk's history says tick 200 was at t0 - 5 ms */
    gevrInterpAlign(t0 - 5000000, 200);
    frame(t0 + TICK, &cam, 201, 0, 1, b);
    /* target t0 + tick - 20.8 ms against ticks at t0 - 5 ms and t0 + 11.7 ms */
    const double alpha = (double)(TICK - 3 * P144 + 5000000) / (double)TICK;
    assert(near(gevrInterpTickAlpha(), alpha, 1e-5));
    /* the headset's walk counts game frames, not ticks: aligned by its newest pose
     * (tick 202 at t0 + 2 ticks - 5 ms), whatever its own count */
    send_cam(0, &cam, 202, 0);
    gevrInterpAlignLatest(t0 + 2 * TICK - 5000000);
    gevrInterpFrameBegin(t0 + 2 * TICK, P144, 1);
    assert(near(gevrInterpTickAlpha(), alpha, 1e-5));

    /* a walk that took this tick's camera aligns; one left from an earlier view
     * (a second player dropped in: split screen updates no single walk) does not,
     * however far off its anchor: the frames keep their own clock */
    send_cam(0, &cam, 203, 0);
    gevrInterpAlignFresh(t0 + 3 * TICK - 5000000, 203, 203);
    gevrInterpFrameBegin(t0 + 3 * TICK, P144, 1);
    assert(near(gevrInterpTickAlpha(), alpha, 1e-5));
    send_cam(0, &cam, 204, 0);
    /* stale (newest pose 203, camera 204), 15 ms off: inside the re-seed rule's reach */
    gevrInterpAlignFresh(t0 - 20000000, 200, 203);
    gevrInterpFrameBegin(t0 + 4 * TICK, P144, 1);
    assert(near(gevrInterpTickAlpha(), alpha, 1e-5));
}

int main(void)
{
    test_tags();
    test_math();
    {
        Cam ahead = { {0, 0, 0}, {0, 0, -1}, {0, 1, 0}, 1, 1, 1, {0} };
        test_guard_walks(ahead, "camera at the origin");
        /* turned, tilted, away from the origin, Dam's scale, a wide flat screen */
        Cam turned = { {1200, 80, -3400}, {0.6f, -0.2f, 0.77f}, {0, 1, 0}, 0.13f, 0.75f, 1.33f, {0} };
        test_guard_walks(turned, "turned camera");
    }
    test_pairs();
    test_prop_zero();
    test_fresh();
    test_slot_cap();
    test_joints();
    test_views();
    test_align();
    test_three_frames();
    test_camera_moves();
    test_skins();
    printf("interp_native: ok\n");
    return 0;
}
