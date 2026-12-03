/*
 * Frames between game ticks: the record of what the last two game frames drew
 * that moves on its own, and where each refresh shows it (gevr_interp.h,
 * docs/high-refresh.md).
 *
 * Placements are kept in the world (scaled units, as the matrices carry them),
 * so a pair is compared and blended whatever each frame's camera was. A slot's
 * correction is handed back in its view's eye space, where the renderer
 * rebuilds a vertex from its clip position (x / P00, y / P11, -w): the space
 * the camera's own move (the turn since the tick, the delayed walk, the head)
 * is already applied in.
 */
#include "gevr_interp.h"
#include "gevr_locomotion.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct InterpCam {
    double r[9];       /* eye to world rotation, row-major: columns right, up, back */
    double c[3];       /* the eye in the world (scaled units) */
    double scale;
    float p00, p11;
    float proj[16];    /* the game's projection (row vectors, g_viProjectionMatrixF) */
    uint32_t seq;
    int valid, cut;
} InterpCam;

typedef struct InterpSlot {
    uint64_t key;
    uint8_t view;
    int16_t match;      /* the previous frame's slot, or -1 */
    uint8_t tickMoving, redrawMoving;
    int16_t skin;       /* its first skinned mesh's entry, or -1 */
    double w[12];       /* its placement in the world this frame */
    double wTick[12];   /* where the frame drawn now shows it */
    float tickFix[16], redrawFix[16];
} InterpSlot;

/* a skinned mesh's bones at a slot (gevrInterpSkin): the slot's ordinal-th skin */
typedef struct InterpSkin {
    float rows[GEVR_INTERP_BONES * 12];
    uint32_t valid[2];
    uint16_t slot;      /* 1 + its slot */
    uint8_t ordinal;
    int16_t next;       /* the slot's next skin, or -1 */
} InterpSkin;

#define HASH_SIZE 8192   /* power of two, twice the slots */
typedef struct InterpFrame {
    InterpSlot slots[GEVR_INTERP_SLOTS];
    uint16_t hash[HASH_SIZE];   /* 1 + slot index, 0 empty */
    unsigned count;
    InterpCam cams[GEVR_INTERP_VIEWS];
    InterpSkin skins[GEVR_INTERP_SKINS];
    unsigned skinCount;
    uint32_t seq;
    int valid;
} InterpFrame;

/* The last three game frames: the delayed target (a tick rounded up to the
 * display's period, gevrLocomotionDelay) can lie before the frame before last
 * (20.8 ms back at 144 Hz), and the camera's own history reaches that far. */
static InterpFrame s_frames[3];
static InterpFrame *s_cur = &s_frames[0], *s_prev = &s_frames[1], *s_prev2 = &s_frames[2];
static InterpCam s_viewCam[GEVR_INTERP_VIEWS];
static uint32_t s_lastSeq;
static int s_enabled;
static int64_t s_anchorTime, s_delay;
static uint32_t s_anchorSeq;
static int s_anchored;
static double s_tickAlpha = 1.0, s_redrawAlpha = 1.0;
static int64_t s_tickTarget, s_shownTarget;
static unsigned s_matched, s_moving;
static int s_redrawMoving;
static uint32_t s_redrawSerial;
static unsigned s_overflows, s_peakSlots;
/* the newest frame's skins as shown: the frame drawn now's and the refresh's */
static float s_skinTick[GEVR_INTERP_SKINS][GEVR_INTERP_BONES * 12];
static float s_skinRedraw[GEVR_INTERP_SKINS][GEVR_INTERP_BONES * 12];
static uint8_t s_skinTickOn[GEVR_INTERP_SKINS], s_skinRedrawOn[GEVR_INTERP_SKINS];

/* the open tag */
static uint32_t s_tagProp;   /* 0x4000 | the prop's tag bits (g_Props[0]'s opaque pass is 0x4000); 0: none */
static unsigned s_model, s_order, s_view;
static unsigned s_modelId;        /* 0x2000 | the tagged model's id, or 0: counted */
static int s_modelPending;        /* a model tag waits for its segment 3 */
static int s_modelSeen;           /* this prop has set a model's matrices */
static int s_tagFresh;            /* GEVR_INTERP_TAG_FRESH: the open tag's slot was filled again */

/* ------------------------------------------------------------------ math */

void gevrInterpMultiply(const double a[12], const double b[12], double out[12])
{
    double r[12];
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 4; j++) {
            double v = j == 3 ? a[i * 4 + 3] : 0.0;
            for (int k = 0; k < 3; k++) v += a[i * 4 + k] * b[k * 4 + j];
            r[i * 4 + j] = v;
        }
    }
    memcpy(out, r, sizeof(r));
}

int gevrInterpInvert(const double w[12], double out[12])
{
    const double a = w[0], b = w[1], c = w[2], d = w[4], e = w[5], f = w[6], g = w[8], h = w[9], i = w[10];
    const double A = e * i - f * h, B = -(d * i - f * g), C = d * h - e * g;
    const double det = a * A + b * B + c * C;
    if (!isfinite(det) || fabs(det) < 1e-12) return 0;
    const double k = 1.0 / det;
    double r[12];
    r[0] = A * k;              r[1] = -(b * i - c * h) * k; r[2] = (b * f - c * e) * k;
    r[4] = B * k;              r[5] = (a * i - c * g) * k;  r[6] = -(a * f - c * d) * k;
    r[8] = C * k;              r[9] = -(a * h - b * g) * k; r[10] = (a * e - b * d) * k;
    for (int row = 0; row < 3; row++) {
        r[row * 4 + 3] = -(r[row * 4] * w[3] + r[row * 4 + 1] * w[7] + r[row * 4 + 2] * w[11]);
    }
    memcpy(out, r, sizeof(r));
    return 1;
}

/* Each basis axis lerped, then put back to its lerped length: a plain lerp of
 * a turning matrix shrinks it by cos(theta / 2) (the PC port's D578 note). */
void gevrInterpBlend(const double a[12], const double b[12], double t, double out[12])
{
    double r[12];
    for (int col = 0; col < 3; col++) {
        double la = 0, lb = 0, lv = 0, v[3];
        for (int row = 0; row < 3; row++) {
            const double x = a[row * 4 + col], y = b[row * 4 + col];
            v[row] = x + (y - x) * t;
            la += x * x;
            lb += y * y;
            lv += v[row] * v[row];
        }
        const double want = sqrt(la) + (sqrt(lb) - sqrt(la)) * t;
        const double k = lv > 1e-24 ? want / sqrt(lv) : 1.0;
        for (int row = 0; row < 3; row++) r[row * 4 + col] = v[row] * k;
    }
    for (int row = 0; row < 3; row++) {
        r[row * 4 + 3] = a[row * 4 + 3] + (b[row * 4 + 3] - a[row * 4 + 3]) * t;
    }
    memcpy(out, r, sizeof(r));
}

/* Could a and b be one thing a tick or so apart? Not over some 35 degrees of
 * turn or a big change of size, not further than limit. A respawn, a
 * teleport, a prop slot reused by a new prop: drawn where the game put it. */
int gevrInterpPlausible(const double a[12], const double b[12], double limit)
{
    double d = 0, n = 0, dt = 0;
    for (int row = 0; row < 3; row++) {
        for (int col = 0; col < 3; col++) {
            const double x = a[row * 4 + col] - b[row * 4 + col];
            d += x * x;
            n += b[row * 4 + col] * b[row * 4 + col];
        }
        const double x = a[row * 4 + 3] - b[row * 4 + 3];
        dt += x * x;
    }
    if (!isfinite(d) || !isfinite(dt) || n <= 0.0) return 0;
    return d <= 0.25 * n && dt <= limit * limit;
}

double gevrInterpAlphaAt(int64_t target, int64_t prevTime, int64_t curTime)
{
    if (curTime <= prevTime) return 1.0;
    const double a = (double)(target - prevTime) / (double)(curTime - prevTime);
    return a < 0.0 ? 0.0 : a > 1.0 ? 1.0 : a;
}

static int still(const double a[12], const double b[12])
{
    for (int k = 0; k < 12; k++) {
        if (fabs(a[k] - b[k]) > 1e-7 * (1.0 + fabs(b[k]))) return 0;
    }
    return 1;
}

/* A world move m into a view's eye space, column-major: R^T (m (R e + c) - c) */
static void eye_fix(const InterpCam *cam, const double m[12], float out[16])
{
    const double *R = cam->r;
    double ma[9], mc[3];
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            double v = 0;
            for (int k = 0; k < 3; k++) v += m[i * 4 + k] * R[k * 3 + j];
            ma[i * 3 + j] = v;   /* m_A R */
        }
        mc[i] = m[i * 4 + 3] - cam->c[i];
        for (int k = 0; k < 3; k++) mc[i] += m[i * 4 + k] * cam->c[k];
    }
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            double v = 0;
            for (int k = 0; k < 3; k++) v += R[k * 3 + i] * ma[k * 3 + j];
            out[j * 4 + i] = (float)v;
        }
        double t = 0;
        for (int k = 0; k < 3; k++) t += R[k * 3 + i] * mc[k];
        out[12 + i] = (float)t;
        out[i * 4 + 3] = 0.0f;
    }
    out[15] = 1.0f;
}

/* ---------------------------------------------------------------- camera */

void gevrInterpCamera(int view, const float position[3], const float look[3], const float up[3],
                      float scale, const float proj[16], uint32_t sequence, int cut)
{
    const float p00 = proj[0], p11 = proj[5];
    if (view < 0 || view >= GEVR_INTERP_VIEWS) return;
    InterpCam *cam = &s_viewCam[view];
    double back[3], right[3], upc[3];
    double len = sqrt((double)look[0] * look[0] + (double)look[1] * look[1] + (double)look[2] * look[2]);
    /* a cut stays until a frame takes it (gevrInterpFrameBegin): a tick whose
     * picture was never begun (a dropped frame, a screen-pass frame) must not
     * let the frames either side of its cut pair */
    const int prevCut = cam->cut;
    cam->valid = 0;
    if (!isfinite(len) || len < 1e-9 || !(scale > 0.0f) || !isfinite(scale) || fabsf(p00) < 1e-6f || fabsf(p11) < 1e-6f) {
        return;
    }
    for (int i = 0; i < 3; i++) back[i] = -look[i] / len;
    right[0] = up[1] * back[2] - up[2] * back[1];
    right[1] = up[2] * back[0] - up[0] * back[2];
    right[2] = up[0] * back[1] - up[1] * back[0];
    len = sqrt(right[0] * right[0] + right[1] * right[1] + right[2] * right[2]);
    if (!isfinite(len) || len < 1e-9) return;
    for (int i = 0; i < 3; i++) right[i] /= len;
    upc[0] = back[1] * right[2] - back[2] * right[1];
    upc[1] = back[2] * right[0] - back[0] * right[2];
    upc[2] = back[0] * right[1] - back[1] * right[0];
    for (int i = 0; i < 3; i++) {
        cam->r[i * 3 + 0] = right[i];
        cam->r[i * 3 + 1] = upc[i];
        cam->r[i * 3 + 2] = back[i];
        cam->c[i] = (double)position[i] * scale;
    }
    cam->scale = scale;
    cam->p00 = p00;
    cam->p11 = p11;
    memcpy(cam->proj, proj, sizeof(cam->proj));
    cam->seq = sequence;
    cam->cut = cut || prevCut;
    cam->valid = 1;
    s_lastSeq = sequence;
}

/* ------------------------------------------------------------- the frame */

static int64_t seq_time(uint32_t seq)
{
    const int64_t ticks = (int64_t)(int32_t)(seq - s_anchorSeq);
    return s_anchorTime + (ticks / 60) * 1000000000LL + (ticks % 60) * 1000000000LL / 60;
}

/* Where a target time lies: 0 at the frame before last, 1 at the last, below 0
 * back towards the one before (-1 at it); for the stats and the tests. */
static double timeline_pos(int64_t target)
{
    if (!s_prev->valid) return 1.0;
    const int64_t tp = seq_time(s_prev->seq), tc = seq_time(s_cur->seq);
    if (tc <= tp) return 1.0;
    if (target >= tp) return gevrInterpAlphaAt(target, tp, tc);
    if (!s_prev2->valid) return 0.0;
    const int64_t tq = seq_time(s_prev2->seq);
    if (tp <= tq) return 0.0;
    return gevrInterpAlphaAt(target, tq, tp) - 1.0;
}

/* A slot's placement at a target time: between the frame before last and the
 * last, or further back between the two before, where the slot was seen there
 * (its matches); held at the oldest it was seen at, never extrapolated. */
static void placement(const InterpSlot *s, int64_t target, double out[12])
{
    if (s->match < 0) {
        memcpy(out, s->w, sizeof(s->w));
        return;
    }
    const InterpSlot *p = &s_prev->slots[s->match];
    const int64_t tp = seq_time(s_prev->seq), tc = seq_time(s_cur->seq);
    if (target >= tp) {
        gevrInterpBlend(p->w, s->w, gevrInterpAlphaAt(target, tp, tc), out);
        return;
    }
    if (p->match < 0 || !s_prev2->valid) {
        memcpy(out, p->w, sizeof(p->w));
        return;
    }
    gevrInterpBlend(s_prev2->slots[p->match].w, p->w,
                    gevrInterpAlphaAt(target, seq_time(s_prev2->seq), tp), out);
}

static int cams_pair(const InterpCam *a, const InterpCam *b)
{
    const int32_t ticks = (int32_t)(b->seq - a->seq);
    return a->valid && b->valid && !b->cut && ticks >= 1 && ticks <= 6;
}

static int view_pairs(unsigned v)
{
    return s_prev->valid && cams_pair(&s_prev->cams[v], &s_cur->cams[v]);
}

/* a camera as a placement: eye to world, the eye's axes and where it is */
static void cam_w(const InterpCam *c, double w[12])
{
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) w[i * 4 + j] = c->r[i * 3 + j];
        w[i * 4 + 3] = c->c[i];
    }
}

/* the camera of a view a tick earlier, close enough to be the same one moving
 * (a spectator switching whom it follows, a respawn: not blended) */
static int cams_follow(const InterpCam *a, const InterpCam *b)
{
    double wa[12], wb[12];
    if (!cams_pair(a, b)) return 0;
    cam_w(a, wa);
    cam_w(b, wb);
    return gevrInterpPlausible(wa, wb, 800.0 * b->scale * (double)(int32_t)(b->seq - a->seq));
}

void gevrInterpFrameBegin(int64_t now, int64_t period, int enabled)
{
    s_tagProp = 0;
    s_tagFresh = 0;
    s_view = 0;
    if (!enabled) {
        s_enabled = 0;
        s_cur->valid = s_prev->valid = s_prev2->valid = 0;
        s_cur->count = 0;
        s_anchored = 0;
        s_tickAlpha = s_redrawAlpha = 1.0;
        return;
    }
    s_enabled = 1;
    s_redrawSerial++;
    s_redrawMoving = 0;
    if (s_cur->count > s_peakSlots) s_peakSlots = s_cur->count;
    if (!(s_cur->valid && s_cur->seq == s_lastSeq)) {   /* a new game frame (else the same one drawn again) */
        InterpFrame *t = s_prev2;
        s_prev2 = s_prev;
        s_prev = s_cur;
        s_cur = t;
    }
    s_cur->count = 0;
    s_cur->skinCount = 0;
    memset(s_cur->hash, 0, sizeof(s_cur->hash));
    memcpy(s_cur->cams, s_viewCam, sizeof(s_cur->cams));
    for (unsigned v = 0; v < GEVR_INTERP_VIEWS; v++) s_viewCam[v].cut = 0;   /* taken */
    s_cur->seq = s_lastSeq;
    s_cur->valid = 1;
    s_matched = s_moving = 0;

    s_delay = gevrLocomotionDelay(period);
    /* the locomotion history's own rule (gevrLocomotionSnapshot): a frame further
     * off its tick's time than the delay and the pump's slack re-seeds the clock */
    if (!s_anchored || llabs(now - seq_time(s_cur->seq)) > s_delay + 2000000) {
        s_anchored = 1;
        s_anchorSeq = s_cur->seq;
        s_anchorTime = now;
    } else if (now + 2000000 < seq_time(s_cur->seq)) {
        /* seeded by a late frame: back to the earliest arrival past the pump's
         * slack, as the locomotion history does (gevrLocomotionSnapshot) */
        s_anchorTime -= seq_time(s_cur->seq) - 2000000 - now;
    }
    s_tickTarget = s_shownTarget = now - s_delay;
    s_tickAlpha = timeline_pos(s_tickTarget);
    s_redrawAlpha = s_tickAlpha;
}

void gevrInterpAlign(int64_t anchorTime, uint32_t anchorSequence)
{
    s_anchorTime = anchorTime;
    s_anchorSeq = anchorSequence;
    s_anchored = 1;
}

void gevrInterpAlignFresh(int64_t anchorTime, uint32_t anchorSequence, uint32_t newestSequence)
{
    if (newestSequence == s_lastSeq) gevrInterpAlign(anchorTime, anchorSequence);
}

void gevrInterpAlignLatest(int64_t time)
{
    gevrInterpAlign(time, s_lastSeq);
}

int gevrInterpEnabled(void)
{
    return s_enabled;
}

void gevrInterpTag(uint32_t tag)
{
    if ((tag & GEVR_INTERP_TAG_MASK) != GEVR_INTERP_TAG_PREFIX) return;
    if (tag & 0x8000u) {
        s_view = tag & 0xFFu;   /* past the views: a pass not shown (a barrel's own), nothing kept */
        s_tagProp = 0;
        s_tagFresh = 0;
    } else if (tag & 0x4000u) {
        s_tagProp = tag & 0x7FFFu;   /* the 0x4000 kept: prop 0's opaque pass is a tag too */
        if (s_enabled && s_cur->count + GEVR_INTERP_PROP_RESERVE > GEVR_INTERP_SLOTS) {
            s_tagProp = 0;   /* no room for all of it: the whole prop as the game placed it */
            s_overflows++;
        }
        s_model = s_order = s_modelId = 0;
        s_modelPending = s_modelSeen = 0;
        s_tagFresh = 0;
    } else if (tag & 0x2000u) {
        if (s_tagProp) {
            s_modelId = tag & 0x3FFFu;
            s_modelPending = 1;
        }
    } else if (tag & 0x1000u) {
        s_tagFresh = s_tagProp != 0;
    } else {
        s_tagProp = 0;
        s_tagFresh = 0;
    }
}

void gevrInterpModelSegment(void)
{
    if (!s_tagProp) return;
    s_modelSeen = 1;
    if (s_modelPending) {
        s_modelPending = 0;   /* the tagged model's */
    } else {
        s_modelId = 0;
        s_model++;
    }
}

static unsigned hash_of(uint64_t key)
{
    key ^= key >> 33;
    key *= 0xff51afd7ed558ccdULL;
    key ^= key >> 33;
    return (unsigned)key & (HASH_SIZE - 1);
}

static int frame_find(const InterpFrame *f, uint64_t key)
{
    for (unsigned h = hash_of(key), n = 0; n < HASH_SIZE; h = (h + 1) & (HASH_SIZE - 1), n++) {
        const uint16_t e = f->hash[h];
        if (!e) return -1;
        if (f->slots[e - 1].key == key) return e - 1;
    }
    return -1;
}

static void frame_put(InterpFrame *f, uint64_t key, unsigned index)
{
    for (unsigned h = hash_of(key), n = 0; n < HASH_SIZE; h = (h + 1) & (HASH_SIZE - 1), n++) {
        if (!f->hash[h]) {
            f->hash[h] = (uint16_t)(index + 1);
            return;
        }
    }
}

static void slot_tick(InterpSlot *s, const InterpCam *cam)
{
    double inv[12], m[12];
    s->tickMoving = 0;
    placement(s, s_tickTarget, s->wTick);
    if (still(s->wTick, s->w) || !gevrInterpInvert(s->w, inv)) {
        memcpy(s->wTick, s->w, sizeof(s->wTick));
        return;
    }
    gevrInterpMultiply(s->wTick, inv, m);
    eye_fix(cam, m, s->tickFix);
    s->tickMoving = 1;
    s_moving++;
}

uint16_t gevrInterpMatrix(const float mp[4][4], int joint)
{
    if (!s_enabled || !s_tagProp || s_cur->count >= GEVR_INTERP_SLOTS - 1) return 0;
    const unsigned view = s_view;
    const unsigned order = s_order++;
    /* A joint is a model's matrix (segment 3) only once this tag has set a
     * model's: an effect's or a shard's matrix (dynAllocateMatrix) can lie in
     * the window past a stale segment 3 and would be keyed by where the pool
     * put it this frame, never pairing (flying debris, 2026-12-01). */
    if (!s_modelSeen) joint = -1;
    if (view >= GEVR_INTERP_VIEWS || !s_cur->cams[view].valid) return 0;
    const InterpCam *cam = &s_cur->cams[view];
    /* the model: its tag's id (14 bits, split round the joint), else its count */
    const unsigned model = s_modelId ? s_modelId : (s_model & 0xFFu);
    uint64_t key = ((uint64_t)view << 56) | ((uint64_t)s_tagProp << 40) | ((uint64_t)(model & 0xFFu) << 32)
                 | ((uint64_t)(joint >= 0 ? 0x8000u | ((unsigned)joint & 0x7FFFu) : order & 0x7FFFu) << 16)
                 | ((uint64_t)((model >> 8) & 0x3Fu) << 8);
    while (frame_find(s_cur, key) >= 0) key++;   /* the same matrix again: its next occurrence (low 8 bits) */

    const unsigned index = s_cur->count++;
    InterpSlot *s = &s_cur->slots[index];
    s->key = key;
    s->view = (uint8_t)view;
    s->match = -1;
    s->skin = -1;
    s->tickMoving = s->redrawMoving = 0;
    frame_put(s_cur, key, index);

    /* model to eye (the rows of clip x, y and w), then into the world */
    double e[12];
    for (int k = 0; k < 4; k++) {
        e[0 + k] = mp[k][0] / cam->p00;
        e[4 + k] = mp[k][1] / cam->p11;
        e[8 + k] = -mp[k][3];
    }
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 4; j++) {
            double v = j == 3 ? cam->c[i] : 0.0;
            for (int k = 0; k < 3; k++) v += cam->r[i * 3 + k] * e[k * 4 + j];
            s->w[i * 4 + j] = v;
        }
    }
    memcpy(s->wTick, s->w, sizeof(s->wTick));

    /* a slot filled again since the frame before: whatever held it is another thing */
    if (s_tagFresh || !view_pairs(view)) return (uint16_t)(index + 1);
    const int m = frame_find(s_prev, key);
    if (m < 0) return (uint16_t)(index + 1);
    const InterpSlot *p = &s_prev->slots[m];
    const double ticks = (double)(int32_t)(s_cur->cams[view].seq - s_prev->cams[view].seq);
    /* 8 m a tick (480 m/s) at the level's scale: far past anything that flies,
     * well short of a respawn across the map */
    if (!gevrInterpPlausible(p->w, s->w, 800.0 * cam->scale * ticks)) {
        return (uint16_t)(index + 1);
    }
    s->match = (int16_t)m;
    s_matched++;
    slot_tick(s, cam);
    return (uint16_t)(index + 1);
}

int gevrInterpView(void)
{
    return (int)s_view;
}

int gevrInterpViewProjection(int view, float out[16])
{
    if (view < 0 || view >= GEVR_INTERP_VIEWS || !s_enabled || !s_cur->cams[view].valid) return 0;
    memcpy(out, s_cur->cams[view].proj, sizeof(s_cur->cams[view].proj));
    return 1;
}

unsigned gevrInterpViewsPaired(void)
{
    unsigned mask = 0;
    if (!s_enabled || !s_cur->valid || !s_prev->valid) return 0;
    for (unsigned v = 0; v < GEVR_INTERP_VIEWS; v++) {
        if (cams_follow(&s_prev->cams[v], &s_cur->cams[v])) mask |= 1u << v;
    }
    return mask;
}

int gevrInterpViewDelta(int view, int redraw, float out[16])
{
    if (view < 0 || view >= GEVR_INTERP_VIEWS || !s_enabled || !s_cur->valid || !s_prev->valid) return 0;
    const InterpCam *c = &s_cur->cams[view], *p = &s_prev->cams[view], *q = &s_prev2->cams[view];
    if (!cams_follow(p, c)) return 0;
    const int64_t target = redraw ? s_shownTarget : s_tickTarget;
    const int64_t tp = seq_time(s_prev->seq), tc = seq_time(s_cur->seq);
    double wc[12], wp[12], b[12], inv[12], m[12];
    cam_w(c, wc);
    cam_w(p, wp);
    if (target >= tp) {
        gevrInterpBlend(wp, wc, gevrInterpAlphaAt(target, tp, tc), b);
    } else if (s_prev2->valid && cams_follow(q, p)) {
        double wq[12];
        cam_w(q, wq);
        gevrInterpBlend(wq, wp, gevrInterpAlphaAt(target, seq_time(s_prev2->seq), tp), b);
    } else {
        memcpy(b, wp, sizeof(b));
    }
    /* the game frame's eye to the shown camera's: B^-1 C */
    if (!gevrInterpInvert(b, inv)) return 0;
    gevrInterpMultiply(inv, wc, m);
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 4; j++) out[j * 4 + i] = (float)m[i * 4 + j];
        out[i * 4 + 3] = 0.0f;
    }
    out[15] = 1.0f;
    return 1;
}

/* ------------------------------------------------------------------ skins */

static const InterpSkin *skin_find(const InterpFrame *f, const InterpSlot *s, unsigned ordinal)
{
    for (int k = s->skin; k >= 0; k = f->skins[k].next) {
        if (f->skins[k].ordinal == ordinal) return &f->skins[k];
    }
    return NULL;
}

static int bone_valid(const uint32_t valid[2], unsigned b)
{
    return (valid[b >> 5] >> (b & 31)) & 1u;
}

/* a skin's bones blended between a and b (each bone valid in both) at t, into out
 * (which holds b's) */
static void bones_blend(const InterpSkin *a, const InterpSkin *b, double t, float *out)
{
    for (unsigned bone = 0; bone < GEVR_INTERP_BONES; bone++) {
        if (!bone_valid(a->valid, bone) || !bone_valid(b->valid, bone)) continue;
        double x[12], y[12], r[12];
        for (int k = 0; k < 12; k++) {
            x[k] = a->rows[bone * 12 + k];
            y[k] = b->rows[bone * 12 + k];
        }
        gevrInterpBlend(x, y, t, r);
        for (int k = 0; k < 12; k++) out[bone * 12 + k] = (float)r[k];
    }
}

/* a skin's bones at a target time, as placement() places its slot; 0 when they
 * are drawn as given (no earlier frame of it) */
static int skin_at(const InterpSlot *s, const InterpSkin *sk, int64_t target, float *out)
{
    if (s->match < 0) return 0;
    const InterpSlot *p = &s_prev->slots[s->match];
    const InterpSkin *pk = skin_find(s_prev, p, sk->ordinal);
    if (pk == NULL) return 0;
    memcpy(out, sk->rows, sizeof(sk->rows));
    const int64_t tp = seq_time(s_prev->seq), tc = seq_time(s_cur->seq);
    if (target >= tp) {
        bones_blend(pk, sk, gevrInterpAlphaAt(target, tp, tc), out);
        return 1;
    }
    /* further back: the frame before last's pose, blended from the one before */
    for (unsigned bone = 0; bone < GEVR_INTERP_BONES; bone++) {
        if (bone_valid(pk->valid, bone)) memcpy(out + bone * 12, pk->rows + bone * 12, 12 * sizeof(float));
    }
    if (p->match < 0 || !s_prev2->valid) return 1;
    const InterpSkin *qk = skin_find(s_prev2, &s_prev2->slots[p->match], sk->ordinal);
    if (qk != NULL) bones_blend(qk, pk, gevrInterpAlphaAt(target, seq_time(s_prev2->seq), tp), out);
    return 1;
}

int gevrInterpSkin(uint16_t slot, const float *rows, const uint32_t valid[2], const float **shown)
{
    *shown = NULL;
    if (!s_enabled || !slot || slot > s_cur->count) return 0;
    InterpSlot *s = &s_cur->slots[slot - 1];
    int last = -1;
    unsigned ordinal = 0;
    for (int k = s->skin; k >= 0; k = s_cur->skins[k].next, ordinal++) {
        if (memcmp(s_cur->skins[k].rows, rows, sizeof(s_cur->skins[k].rows)) == 0
            && memcmp(s_cur->skins[k].valid, valid, sizeof(s_cur->skins[k].valid)) == 0) {
            *shown = s_skinTickOn[k] ? s_skinTick[k] : NULL;   /* another run of the same skin */
            return k + 1;
        }
        last = k;
    }
    if (s_cur->skinCount >= GEVR_INTERP_SKINS || ordinal > 255) return 0;
    const int index = (int)s_cur->skinCount++;
    InterpSkin *sk = &s_cur->skins[index];
    memcpy(sk->rows, rows, sizeof(sk->rows));
    memcpy(sk->valid, valid, sizeof(sk->valid));
    sk->slot = slot;
    sk->ordinal = (uint8_t)ordinal;
    sk->next = -1;
    if (last >= 0) s_cur->skins[last].next = (int16_t)index;
    else s->skin = (int16_t)index;
    s_skinRedrawOn[index] = 0;
    s_skinTickOn[index] = (uint8_t)skin_at(s, sk, s_tickTarget, s_skinTick[index]);
    *shown = s_skinTickOn[index] ? s_skinTick[index] : NULL;
    return index + 1;
}

const float *gevrInterpRedrawSkin(int skin)
{
    if (skin <= 0 || (unsigned)skin > s_cur->skinCount) return NULL;
    return s_skinRedrawOn[skin - 1] ? s_skinRedraw[skin - 1] : NULL;
}

const float *gevrInterpTickFix(uint16_t slot)
{
    if (!slot || slot > s_cur->count) return NULL;
    const InterpSlot *s = &s_cur->slots[slot - 1];
    return s->tickMoving ? s->tickFix : NULL;
}

void gevrInterpSlotProjection(uint16_t slot, float *p00, float *p11)
{
    const InterpCam *cam = &s_cur->cams[slot && slot <= s_cur->count ? s_cur->slots[slot - 1].view : 0];
    *p00 = cam->p00;
    *p11 = cam->p11;
}

float gevrInterpTickAlpha(void)
{
    return (float)s_tickAlpha;
}

int gevrInterpRedrawPrepare(int64_t now)
{
    int moving = 0;
    if (!s_enabled || !s_cur->valid) return 0;
    const int64_t target = now - s_delay;
    s_shownTarget = target;
    s_redrawAlpha = timeline_pos(target);
    for (unsigned i = 0; i < s_cur->count; i++) {
        InterpSlot *s = &s_cur->slots[i];
        s->redrawMoving = 0;
        if (s->match < 0) continue;
        double w[12], inv[12], m[12];
        placement(s, target, w);
        if (still(w, s->wTick) || !gevrInterpInvert(s->wTick, inv)) continue;
        gevrInterpMultiply(w, inv, m);
        eye_fix(&s_cur->cams[s->view], m, s->redrawFix);
        s->redrawMoving = 1;
        moving++;
    }
    for (unsigned k = 0; k < s_cur->skinCount; k++) {
        const InterpSkin *sk = &s_cur->skins[k];
        s_skinRedrawOn[k] = (uint8_t)skin_at(&s_cur->slots[sk->slot - 1], sk, target, s_skinRedraw[k]);
        moving += s_skinRedrawOn[k];
    }
    s_moving = (unsigned)moving;   /* the stats: what the frame shown now moved */
    s_redrawMoving = moving;
    s_redrawSerial++;
    return moving;
}

const float *gevrInterpRedrawFix(uint16_t slot)
{
    if (!slot || slot > s_cur->count) return NULL;
    const InterpSlot *s = &s_cur->slots[slot - 1];
    return s->redrawMoving ? s->redrawFix : NULL;
}

float gevrInterpRedrawAlpha(void)
{
    return (float)s_redrawAlpha;
}

int64_t gevrInterpShownTime(void)
{
    return s_shownTarget;
}

int gevrInterpRedrawMoving(void)
{
    return s_redrawMoving;
}

uint32_t gevrInterpRedrawSerial(void)
{
    return s_redrawSerial;
}

unsigned gevrInterpOverflows(void)
{
    return s_overflows;
}

unsigned gevrInterpPeakSlots(void)
{
    return s_peakSlots > s_cur->count ? s_peakSlots : s_cur->count;
}

void gevrInterpStats(unsigned *slots, unsigned *matched, unsigned *moving)
{
    *slots = s_cur->count;
    *matched = s_matched;
    *moving = s_moving;
}
