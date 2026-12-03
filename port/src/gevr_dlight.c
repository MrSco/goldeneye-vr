/*
 * Dynamic lights (issue #386): emitter envelopes, per-view selection and the
 * staged sets the renderer draws with. See gevr_dlight.h.
 */
#include "gevr_dlight.h"

#include <math.h>
#include <string.h>

extern int VrDynamicLights;   /* vr_settings: Graphics -> Dynamic lights (GEVR_DL_MODE_*) */

/*
 * The looks. Radii are world units (centimetres): a rifle's flash lights the floor
 * and walls a few metres round it, as a muzzle flash does in a dark room;
 * gains are what the shader adds, scaled by the surface's own colour, before
 * the pixel cap. A flash holds a moment and fades fast; another shot of the
 * same gun inside sustainSec keeps sustainFloor of the peak, so automatic fire
 * (whose flash model blinks on alternate frames) reads as a steady flicker-free
 * glow rather than a strobe (#386: "too much strobing").
 */
static const GevrDlightStyle s_styles[GEVR_DL_KIND_COUNT] = {
    /* radius  colour               peak  hold    fade    sustain floor  priority */
    { 450.0f, { 1.00f, 0.74f, 0.40f }, 0.75f, 0.035f, 0.070f, 0.16f, 0.60f, 2.0f },   /* MUZZLE */
    { 220.0f, { 1.00f, 0.78f, 0.48f }, 0.30f, 0.030f, 0.060f, 0.16f, 0.50f, 1.0f },   /* MUZZLE_SOFT */
    { 600.0f, { 1.00f, 0.70f, 0.34f }, 0.95f, 0.045f, 0.090f, 0.20f, 0.55f, 2.5f },   /* MUZZLE_HEAVY */
    { 260.0f, { 0.40f, 0.80f, 1.00f }, 0.40f, 0.060f, 0.120f, 0.25f, 1.00f, 1.5f },   /* LASER */
    { 160.0f, { 1.00f, 0.80f, 0.45f }, 0.35f, 0.000f, 0.065f, 0.00f, 0.00f, 0.5f },   /* SPARK */
    { 600.0f, { 1.00f, 0.62f, 0.25f }, 1.10f, 0.000f, 0.080f, 0.00f, 0.00f, 3.0f },   /* EXPLOSION */
};

typedef struct GevrDlightEmitter {
    uint8_t used;
    uint8_t kind;
    uint8_t steady;      /* gain given each frame (explosions), not an envelope */
    uint8_t refreshed;   /* steady: set since the last tick */
    uint32_t key;
    float pos[3];
    int16_t room;
    float gain;          /* 0..1 of the style's peak (steady: absolute) */
    float hold;          /* seconds of full brightness left */
    float sinceFlash;    /* seconds since the last flash */
    float radius;        /* steady: given */
    float color[3];      /* steady: given */
} GevrDlightEmitter;

static GevrDlightEmitter s_emitters[GEVR_DL_MAX_EMITTERS];
static GevrDlightSet s_sets[GEVR_DL_SET_RING];
static uint32_t s_setNext;
static uint32_t s_setGen;

const GevrDlightStyle *gevrDlightStyle(int kind)
{
    return (kind >= 0 && kind < GEVR_DL_KIND_COUNT) ? &s_styles[kind] : NULL;
}

void gevrDlightReset(void)
{
    memset(s_emitters, 0, sizeof(s_emitters));
}

int gevrDlightMode(void)
{
    return VrDynamicLights;
}

void gevrDlightSetMode(int mode)
{
    VrDynamicLights = mode < GEVR_DL_MODE_OFF ? GEVR_DL_MODE_OFF : (mode > GEVR_DL_MODE_ALL ? GEVR_DL_MODE_ALL : mode);
    if (VrDynamicLights == GEVR_DL_MODE_OFF) gevrDlightReset();
}

int gevrDlightKindEnabled(int kind)
{
    const int mode = VrDynamicLights;
    if (mode == GEVR_DL_MODE_ALL) return kind >= 0 && kind < GEVR_DL_KIND_COUNT;
    if (mode == GEVR_DL_MODE_EXPLOSIONS) return kind == GEVR_DL_KIND_EXPLOSION;
    return 0;
}

static GevrDlightEmitter *findEmitter(int kind, uint32_t key, int create)
{
    GevrDlightEmitter *free = NULL, *dimmest = NULL;
    int i;
    for (i = 0; i < GEVR_DL_MAX_EMITTERS; i++) {
        GevrDlightEmitter *e = &s_emitters[i];
        if (!e->used) {
            if (!free) free = e;
            continue;
        }
        if (e->kind == kind && e->key == key) return e;
        if (!dimmest || e->gain * s_styles[e->kind].priority < dimmest->gain * s_styles[dimmest->kind].priority) {
            dimmest = e;
        }
    }
    if (!create) return NULL;
    if (!free) {
        /* full: the dimmest goes, unless it outranks the newcomer */
        if (!dimmest || dimmest->gain * s_styles[dimmest->kind].priority > s_styles[kind].priority) return NULL;
        free = dimmest;
    }
    memset(free, 0, sizeof(*free));
    free->used = 1;
    free->kind = (uint8_t)kind;
    free->key = key;
    free->sinceFlash = 1000.0f;
    return free;
}

void gevrDlightFlash(int kind, uint32_t key, const float pos[3], int room)
{
    GevrDlightEmitter *e;
    if (!gevrDlightKindEnabled(kind) || kind == GEVR_DL_KIND_EXPLOSION) return;
    if (!(pos[0] == pos[0]) || !(pos[1] == pos[1]) || !(pos[2] == pos[2])) return;   /* NaN */
    e = findEmitter(kind, key, 1);
    if (!e) return;
    e->pos[0] = pos[0];
    e->pos[1] = pos[1];
    e->pos[2] = pos[2];
    e->room = (int16_t)room;
    e->gain = 1.0f;
    e->hold = s_styles[kind].holdSec;
    e->sinceFlash = 0.0f;
}

void gevrDlightSetSteady(int kind, uint32_t key, const float pos[3], int room, float radius, float gain,
                         const float color[3])
{
    GevrDlightEmitter *e;
    if (!gevrDlightKindEnabled(kind)) return;
    if (!(gain > 0.002f) || !(radius > 1.0f)) return;
    e = findEmitter(kind, key, 1);
    if (!e) return;
    e->steady = 1;
    e->refreshed = 1;
    e->pos[0] = pos[0];
    e->pos[1] = pos[1];
    e->pos[2] = pos[2];
    e->room = (int16_t)room;
    e->radius = radius;
    e->gain = gain;
    e->color[0] = color[0];
    e->color[1] = color[1];
    e->color[2] = color[2];
}

void gevrDlightTick(float dt)
{
    int i;
    if (!(dt > 0.0f)) return;
    if (dt > 0.25f) dt = 0.25f;
    for (i = 0; i < GEVR_DL_MAX_EMITTERS; i++) {
        GevrDlightEmitter *e = &s_emitters[i];
        const GevrDlightStyle *st;
        if (!e->used) continue;
        if (!gevrDlightKindEnabled(e->kind)) {
            e->used = 0;
            continue;
        }
        st = &s_styles[e->kind];
        if (e->steady) {
            /* not set again since the last tick: its fireball is gone; fade, don't cut */
            if (!e->refreshed) {
                e->gain *= expf(-dt / st->fadeSec);
                if (e->gain < 0.01f) e->used = 0;
            }
            e->refreshed = 0;
            continue;
        }
        float fadeDt = dt;
        e->sinceFlash += dt;
        if (e->hold > 0.0f) {
            e->hold -= dt;
            if (e->hold >= 0.0f) continue;
            fadeDt = -e->hold;   /* the rest of the step fades */
            e->hold = 0.0f;
        }
        e->gain *= expf(-fadeDt / st->fadeSec);
        if (e->sinceFlash < st->sustainSec && e->gain < st->sustainFloor) {
            e->gain = st->sustainFloor;
        }
        if (e->gain < 0.01f) e->used = 0;
    }
}

int gevrDlightCollect(GevrDlightSource *out, int max, const float camPos[3])
{
    int n = 0, i, j;
    if (max <= 0) return 0;
    for (i = 0; i < GEVR_DL_MAX_EMITTERS; i++) {
        const GevrDlightEmitter *e = &s_emitters[i];
        const GevrDlightStyle *st;
        GevrDlightSource s;
        float dx, dy, dz, dist, radius, gain;
        if (!e->used || !gevrDlightKindEnabled(e->kind)) continue;
        st = &s_styles[e->kind];
        radius = e->steady ? e->radius : st->radius;
        gain = e->steady ? e->gain : e->gain * st->peak;
        if (!(gain > 0.005f)) continue;
        dx = e->pos[0] - camPos[0];
        dy = e->pos[1] - camPos[1];
        dz = e->pos[2] - camPos[2];
        dist = sqrtf(dx * dx + dy * dy + dz * dz);
        s.pos[0] = e->pos[0];
        s.pos[1] = e->pos[1];
        s.pos[2] = e->pos[2];
        s.radius = radius;
        for (j = 0; j < 3; j++) s.color[j] = (e->steady ? e->color[j] : st->color[j]) * gain;
        s.room = e->room;
        s.kind = e->kind;
        /* bright, big and near first; the key breaks ties so the pick is stable frame to frame */
        s.weight = st->priority * gain * radius / (dist + 100.0f) + (float)(e->key & 0xFF) * 1e-7f;
        /* insertion into the sorted output, keeping the best max */
        if (n < max) {
            out[n++] = s;
        } else if (s.weight > out[n - 1].weight) {
            out[n - 1] = s;
        } else {
            continue;
        }
        for (j = n - 1; j > 0 && out[j].weight > out[j - 1].weight; j--) {
            GevrDlightSource t = out[j];
            out[j] = out[j - 1];
            out[j - 1] = t;
        }
    }
    return n;
}

int gevrDlightPushSet(const GevrDlightSet *set)
{
    const uint32_t id = s_setNext;
    s_setNext = (s_setNext + 1) % GEVR_DL_SET_RING;
    s_sets[id] = *set;
    if (s_sets[id].count > GEVR_DL_MAX_VIEW_LIGHTS) s_sets[id].count = GEVR_DL_MAX_VIEW_LIGHTS;
    s_sets[id].gen = ++s_setGen;
    if (s_sets[id].gen == 0) s_sets[id].gen = ++s_setGen;   /* 0 means none to the renderer */
    return (int)id;
}

const GevrDlightSet *gevrDlightGetSet(int id)
{
    if (id < 0 || id >= GEVR_DL_SET_RING) return NULL;
    return &s_sets[id];
}

uint32_t gevrDlightActiveCount(void)
{
    uint32_t n = 0;
    int i;
    for (i = 0; i < GEVR_DL_MAX_EMITTERS; i++) n += s_emitters[i].used;
    return n;
}

float gevrDlightEmitterGain(int kind, uint32_t key)
{
    const GevrDlightEmitter *e = findEmitter(kind, key, 0);
    return e ? e->gain : 0.0f;
}
