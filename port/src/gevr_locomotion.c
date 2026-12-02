#include "gevr_locomotion.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

static float gevrYawDifference(float a, float b)
{
    float d = fmodf(a - b, 360.0f);
    if (d > 180.0f) d -= 360.0f;
    if (d < -180.0f) d += 360.0f;
    return d;
}

void gevrLocomotionReset(GevrLocomotionHistory *h)
{
    memset(h, 0, sizeof(*h));
}

const char *gevrLocomotionResetName(GevrLocomotionResetReason reason)
{
    static const char *names[] = {"NONE", "OTHER", "CONTEXT", "TELEPORT", "RECENTER",
        "SNAP", "PAUSE", "TANK", "TRACKING", "SESSION", "REFRESH", "GAP", "CLOCK",
        "INVALID", "SCREEN", "PHYSICAL"};
    return reason >= 0 && reason < GEVR_LOCO_RESET_COUNT ? names[reason] : "INVALID";
}

int gevrLocomotionCollision(const float step[3], const float requested[3],
    const float actual[3], float correction[3], float normal[3])
{
    float loss[3] = {requested[0] - actual[0], 0, requested[2] - actual[2]};
    memset(correction, 0, sizeof(float) * 3);
    memset(normal, 0, sizeof(float) * 3);
    for (int i = 0; i < 3; i++) if (!isfinite(step[i]) || !isfinite(loss[i])) return 0;
    const float length = sqrtf(loss[0]*loss[0] + loss[2]*loss[2]);
    if (length <= 0.01f) return 0; /* 0.1 mm: float-coordinate noise, not contact */
    normal[0] = loss[0] / length; normal[2] = loss[2] / length;
    /* Remove only physical travel toward contact, bounded by both the head
     * step and the observed collision loss. Tangential/retreat travel stays
     * current; joystick loss must not become an immediate body correction. */
    const float rejected = fminf(length, fmaxf(0, step[0]*normal[0] + step[2]*normal[2]));
    correction[0] = -normal[0] * rejected;
    correction[2] = -normal[2] * rejected;
    return 1;
}

void gevrLocomotionRebase(GevrLocomotionHistory *h, const float correction[3])
{
    /* Re-express every retained root in the new physical-collision reference.
     * Recorded render cameras keep their original reference, so the absolute
     * redraw transform includes this correction exactly once. */
    for (unsigned i = 0; i < h->count; i++)
        for (int j = 0; j < 3; j++) h->poses[i].position[j] += correction[j];
}

void gevrLocomotionClipHead(const float rotation[9], const float contactDelta[3],
    const float normal[3], float translation[3])
{
    float toward = 0;
    for (int y = 0; y < 3; y++) for (int x = 0; x < 3; x++)
        toward += normal[y] * rotation[y*3+x] * contactDelta[x];
    if (toward <= 0) return;
    for (int x = 0; x < 3; x++) for (int y = 0; y < 3; y++)
        translation[x] -= rotation[y*3+x] * normal[y] * toward;
}

int64_t gevrLocomotionDelay(int64_t period)
{
    if (period <= 0 || period > 100000000) return 16666667;
    /* Runtime periods vary by a few ns even without a refresh change. Near
     * an integer divisor, ceil() could turn two 120 Hz intervals into three
     * (25 ms). Use the exact logical tick when the nearest display multiple
     * differs by at most 1 us; otherwise cover the full normal game interval. */
    const int64_t tick = 16666667;
    const int64_t nearest = (tick + period / 2) / period;
    if (nearest >= 1 && llabs(nearest * period - tick) <= 1000) return tick;
    return ((tick + period - 1) / period) * period;
}

int gevrLocomotionSnapshot(GevrLocomotionHistory *h, const float position[3],
    const float tracking[3], float yaw, uint64_t sequence, int64_t now, int64_t period)
{
    int reset = 0;
    h->resetReason = GEVR_LOCO_RESET_NONE;
    for (int i = 0; i < 3; i++) {
        if (!isfinite(position[i]) || !isfinite(tracking[i])) {
            gevrLocomotionReset(h);
            h->resetReason = GEVR_LOCO_RESET_INVALID;
            return 0;
        }
    }
    if (!isfinite(yaw) || now <= 0 || period <= 0 || period > 100000000) {
        gevrLocomotionReset(h);
        h->resetReason = GEVR_LOCO_RESET_INVALID;
        return 0;
    }
    if (h->count && (llabs(period - h->period) > 1000 || now < h->lastDisplayTime ||
        now - h->lastDisplayTime > 100000000 || sequence < h->poses[h->count - 1].sequence ||
        sequence - h->poses[h->count - 1].sequence > 6)) {
        const GevrLocomotionResetReason reason = llabs(period - h->period) > 1000
            ? GEVR_LOCO_RESET_REFRESH : now < h->lastDisplayTime || sequence < h->poses[h->count - 1].sequence
            ? GEVR_LOCO_RESET_CLOCK : GEVR_LOCO_RESET_GAP;
        gevrLocomotionReset(h);
        h->resetReason = reason;
        reset = 1;
    }
    if (h->count && sequence == h->poses[h->count - 1].sequence) return 0;
    if (h->count) {
        const uint64_t ticks = sequence - h->anchorSequence;
        const int64_t expected = h->anchorTime + (int64_t)(ticks / 60) * 1000000000LL
            + (int64_t)(ticks % 60) * 1000000000LL / 60;
        /* A session/refresh interruption can advance predicted display time
         * without a >100 ms arrival gap or a missing simulation sequence.
         * The old anchor then stays late indefinitely. Normal 60 Hz scheduling
         * fits within the display-rounded interval plus the pump's 2 ms slack.
         * Outside that bound, explicitly re-seed instead of changing sample
         * spacing or extrapolating an empty future. */
        if (llabs(now - expected) > h->delay + 2000000) {
            gevrLocomotionReset(h);
            h->resetReason = GEVR_LOCO_RESET_CLOCK;
            reset = 1;
        } else if (now + 2000000 < expected) {
            /* The pump runs a tick at most its 2 ms slack before the tick is
             * due, so a frame earlier than that shows the clock was seeded by
             * a late frame (the first after a teleport or a load, a hitch):
             * the clock and what it has timed move back to it. Seeded late,
             * every frame showed the world up to a tick further back than the
             * delay, and the objects' blend (gevr_interp.c) ran out of frames
             * and held (docs/high-refresh.md). */
            const int64_t early = expected - 2000000 - now;
            h->anchorTime -= early;
            for (unsigned i = 0; i < h->count; i++) h->poses[i].time -= early;
        }
    }
    if (!h->count) {
        h->anchorTime = now;
        h->anchorSequence = sequence;
        h->period = period;
        h->delay = gevrLocomotionDelay(period);
    }
    if (h->count == 8) {
        memmove(h->poses, h->poses + 1, sizeof(h->poses[0]) * 7);
        h->count--;
    }
    GevrLocomotionPose *p = &h->poses[h->count++];
    for (int i = 0; i < 3; i++) p->position[i] = position[i] - tracking[i];
    p->yaw = yaw;
    p->sequence = sequence;
    const uint64_t ticks = sequence - h->anchorSequence;
    p->time = h->anchorTime + (int64_t)(ticks / 60) * 1000000000LL
        + (int64_t)(ticks % 60) * 1000000000LL / 60;
    h->lastDisplayTime = now;
    return reset ? 2 : 1;
}

int gevrLocomotionQuery(GevrLocomotionHistory *h, int64_t now, GevrLocomotionPose *p)
{
    h->clampReason = GEVR_LOCO_CLAMP_NONE;
    h->targetLead = 0;
    if (!h->count) {
        h->clampReason = GEVR_LOCO_CLAMP_MISSING;
        return 0;
    }
    const int64_t target = now - h->delay;
    *p = h->poses[h->count - 1];
    h->targetLead = target - p->time;
    /* The early tick snapshots the game frame at the display time predicted
     * before the frame's xrWaitFrame; the time that call returns can be a
     * little earlier. Held as a stall, such a frame showed the newest pose, a
     * whole game tick ahead of the delayed timeline, and the next frame
     * stepped back: some 15 judders a second while walking or turning, none
     * while only the head moved (user, 2026-10-14). Less than the delay back
     * is within the history; only a larger regression is a clock fault. */
    if (now + h->delay < h->lastDisplayTime || now - h->lastDisplayTime > 100000000) {
        h->clamps++;
        h->clampReason = GEVR_LOCO_CLAMP_STALE;
        return 1; /* a stall holds the latest confirmed position, never predicts */
    }
    if (target < h->poses[0].time) {
        *p = h->poses[0];
        if (h->poses[0].time - target > 1000) {
            h->clamps++;
            h->clampReason = GEVR_LOCO_CLAMP_EARLY;
        }
        return 1;
    }
    if (target > p->time) {
        if (target - p->time > 1000) {
            h->clamps++;
            h->clampReason = GEVR_LOCO_CLAMP_LATE;
        }
        return 1;
    }
    for (unsigned i = 1; i < h->count; i++) {
        const GevrLocomotionPose *a = &h->poses[i - 1], *b = &h->poses[i];
        if (target <= b->time) {
            const float t = (float)((double)(target - a->time) / (double)(b->time - a->time));
            for (int j = 0; j < 3; j++) p->position[j] = a->position[j] + t * (b->position[j] - a->position[j]);
            p->yaw = a->yaw + t * gevrYawDifference(b->yaw, a->yaw);
            p->time = target;
            return 1;
        }
    }
    return 1;
}

void gevrLocomotionCamera(const GevrPresentationCamera *source,
    const GevrLocomotionPose *confirmed, const GevrLocomotionPose *presented,
    const float headRotationDelta[9], const float headTranslation[3],
    GevrPresentationCamera *camera)
{
    float r[9];
    for (int y = 0; y < 3; y++) {
        camera->position[y] = source->position[y] + presented->position[y] - confirmed->position[y];
        for (int k = 0; k < 3; k++) camera->position[y] += source->rotation[y * 3 + k] * headTranslation[k];
        for (int x = 0; x < 3; x++) {
            r[y * 3 + x] = 0;
            for (int k = 0; k < 3; k++) r[y * 3 + x] += source->rotation[y * 3 + k] * headRotationDelta[k * 3 + x];
        }
    }
    /* GoldenEye body yaw rotates by -yaw about world +Y. Rotate about the
     * current eye, not the play-space origin, so turning cannot orbit it. */
    const float a = -gevrYawDifference(presented->yaw, confirmed->yaw) * 0.017453292519943295f;
    const float c = cosf(a), s = sinf(a);
    for (int x = 0; x < 3; x++) {
        camera->rotation[x] = c * r[x] + s * r[6 + x];
        camera->rotation[3 + x] = r[3 + x];
        camera->rotation[6 + x] = -s * r[x] + c * r[6 + x];
    }
}

void gevrCameraDelta(const GevrPresentationCamera *source,
    const GevrPresentationCamera *camera, float scale, float out[16])
{
    memset(out, 0, 16 * sizeof(float));
    for (int y = 0; y < 3; y++) {
        for (int x = 0; x < 3; x++) {
            for (int k = 0; k < 3; k++) out[x * 4 + y] += camera->rotation[k * 3 + y] * source->rotation[k * 3 + x];
        }
        for (int k = 0; k < 3; k++) out[12 + y] += camera->rotation[k * 3 + y] * (source->position[k] - camera->position[k]) * scale;
    }
    out[15] = 1;
}

void gevrMat4Multiply(const float a[16], const float b[16], float out[16])
{
    float m[16] = {0};
    for (int x = 0; x < 4; x++) for (int y = 0; y < 4; y++)
        for (int k = 0; k < 4; k++) m[x * 4 + y] += a[k * 4 + y] * b[x * 4 + k];
    memcpy(out, m, sizeof(m));
}

void gevrPresentationClip(const float delta[16], const float projection[16],
    const float clip[4], float out[4])
{
    const float c[4] = {clip[0] / projection[0], clip[1] / projection[5], -clip[3], 1};
    float view[4] = {0};
    for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) view[y] += delta[x * 4 + y] * c[x];
    for (int y = 0; y < 4; y++) {
        out[y] = 0;
        for (int x = 0; x < 4; x++) out[y] += projection[x * 4 + y] * view[x];
    }
}
