#ifndef GEVR_FLAT_DIORAMA_H
#define GEVR_FLAT_DIORAMA_H
/*
 * Playing in the Diorama on a flat screen (docs/mixed-reality.md, "On a flat screen"): the
 * headset's Diorama, its twin stick, aim and shots (bondview2.c, vr_mr.cpp), seen by the
 * spectator's virtual head. This is what a flat screen adds: the devices' input (port/src/input.c)
 * and the crosshair on the picture.
 */
#include <math.h>

typedef struct {
    float look[2];     /* the mouse or a finger this frame, degrees of look: right, down */
    float stick[2];    /* the look stick (or keys), -1..1: right, up */
    int   turn;        /* Aim held, or Shift: look and the stick turn and tilt the table */
    int   zoom;        /* Ctrl, or Aim and Alt aim held (a headset's two grips): they zoom it */
    float roof;        /* with those two held: the move stick up (+) or down, for the ceilings' cut */
    int   roofs;       /* ...A pressed: the next kind of roofs */
    int   reset;       /* ...B pressed: the table as it first was */
    int   wheel;       /* wheel notches while that is held, up positive */
    int   pointer;     /* a free mouse over the picture: 1 there, 2 moved */
    float at[2];       /* ...where, 0..1 across and down */
    int   pad;         /* the pad was the last device used */
} GevrDioInput;

/* the crosshair, -1..1 across and up the picture, moved by a mouse's look (degrees: right, down).
 * At the default speed a count of the mouse is a pixel of a 1080-line picture. */
#define GEVR_DIO_CURSOR_PER_DEG 0.0185f
static inline void gevrDioCursorMove(float cur[2], const float look[2], float aspect)
{
    int i;
    cur[0] += look[0] * GEVR_DIO_CURSOR_PER_DEG / (aspect > 0.1f ? aspect : 1.0f);
    cur[1] -= look[1] * GEVR_DIO_CURSOR_PER_DEG;
    for (i = 0; i < 2; i++) cur[i] = cur[i] < -0.98f ? -0.98f : cur[i] > 0.98f ? 0.98f : cur[i];
}

/* the camera: where, ahead, right and up (unit), and the projection's two scales */
typedef struct { float at[3], fwd[3], right[3], up[3], p00, p11; } GevrDioCam;

static inline int gevrDioCamSet(GevrDioCam *c, const float at[3], const float look[3], const float up[3], float p00, float p11)
{
    const float lf = sqrtf(look[0] * look[0] + look[1] * look[1] + look[2] * look[2]);
    float r[3], lr;
    int i;
    if (lf < 1e-6f || p00 < 1e-4f || p11 < 1e-4f) return 0;
    for (i = 0; i < 3; i++) { c->at[i] = at[i]; c->fwd[i] = look[i] / lf; }
    /* GoldenEye's screen right is look x up */
    r[0] = c->fwd[1] * up[2] - c->fwd[2] * up[1];
    r[1] = c->fwd[2] * up[0] - c->fwd[0] * up[2];
    r[2] = c->fwd[0] * up[1] - c->fwd[1] * up[0];
    lr = sqrtf(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]);
    if (lr < 1e-6f) return 0;
    for (i = 0; i < 3; i++) c->right[i] = r[i] / lr;
    c->up[0] = c->right[1] * c->fwd[2] - c->right[2] * c->fwd[1];
    c->up[1] = c->right[2] * c->fwd[0] - c->right[0] * c->fwd[2];
    c->up[2] = c->right[0] * c->fwd[1] - c->right[1] * c->fwd[0];
    c->p00 = p00;
    c->p11 = p11;
    return 1;
}

/* a world point on the picture (-1..1 across and up); its depth, or 0 behind the camera */
static inline float gevrDioToScreen(const GevrDioCam *c, const float p[3], float out[2])
{
    const float d[3] = { p[0] - c->at[0], p[1] - c->at[1], p[2] - c->at[2] };
    const float z = d[0] * c->fwd[0] + d[1] * c->fwd[1] + d[2] * c->fwd[2];
    if (z < 1.0f) return 0.0f;
    out[0] = (d[0] * c->right[0] + d[1] * c->right[1] + d[2] * c->right[2]) * c->p00 / z;
    out[1] = (d[0] * c->up[0] + d[1] * c->up[1] + d[2] * c->up[2]) * c->p11 / z;
    return z;
}

/* where the picture's point meets the level plane at height y: 0 at or over the horizon */
static inline int gevrDioToPlane(const GevrDioCam *c, const float cur[2], float y, float out[3])
{
    float d[3], t;
    int i;
    for (i = 0; i < 3; i++) d[i] = c->fwd[i] + c->right[i] * cur[0] / c->p00 + c->up[i] * cur[1] / c->p11;
    if (d[1] > -1e-3f) return 0;
    t = (y - c->at[1]) / d[1];
    if (t <= 0.0f) return 0;
    for (i = 0; i < 3; i++) out[i] = c->at[i] + d[i] * t;
    return 1;
}

/* how near a body the crosshair takes it: its own size on the picture, never less than a
 * finger's reach; the distance, or -1 out of it */
static inline float gevrDioPick(const GevrDioCam *c, const float cur[2], const float body[3])
{
    float at[2], dx, dy, d, z = gevrDioToScreen(c, body, at), reach;
    if (z <= 0.0f) return -1.0f;
    dx = (at[0] - cur[0]) * c->p11 / c->p00;   /* across, in the picture's half heights */
    dy = at[1] - cur[1];
    d = sqrtf(dx * dx + dy * dy);
    reach = 75.0f * c->p11 / z;
    if (reach < 0.045f) reach = 0.045f;
    return d < reach ? d : -1.0f;
}

#ifdef __cplusplus
extern "C" {
#endif
void inputFlatDioRead(GevrDioInput *in);   /* port/src/input.c: this frame's, for this machine's player */
const char *inputFlatDioHint(void);        /* ...how the table is worked with what is in the hands */
extern int g_gevrFlatDiorama;              /* bondview2.c: this machine's player plays in it now */
#ifdef __cplusplus
}
#endif
#endif
