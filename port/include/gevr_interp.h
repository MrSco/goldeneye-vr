#ifndef GEVR_INTERP_H
#define GEVR_INTERP_H

/*
 * Frames between game ticks (docs/high-refresh.md). The game ticks at 60 Hz;
 * every refresh shows the world between its last two game frames, on the
 * same one-tick-delayed timeline the local camera's walk already uses
 * (gevr_locomotion.c). What moves on its own is named by the game with G_NOOP
 * tags, so the renderer pairs each thing with itself one tick earlier and
 * never with a look-alike; untagged geometry is still in the world.
 *
 * No game state lives here: it is a record of what the last two game frames
 * drew, and where.
 */

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* G_NOOP words (gDPNoOpTag): the draws that follow belong to... */
#define GEVR_INTERP_TAG_PREFIX 0x56680000u
#define GEVR_INTERP_TAG_MASK   0xFFFF0000u
/* ...nothing that moves on its own (closes a prop's tag: it must not leak) */
#define GEVR_INTERP_TAG_NONE   0x56680000u
/* ...g_Props[index], in its opaque (0) or alpha (1) pass */
#define GEVR_INTERP_TAG_PROP(index, pass) \
    (0x56680000u | 0x4000u | ((((uint32_t)(index)) & 0x1FFFu) << 1) | (((uint32_t)(pass)) & 1u))
/* ...the view of player n (split screen, spectators): set at each view's start */
#define GEVR_INTERP_TAG_VIEW(view) (0x56680000u | 0x8000u | (((uint32_t)(view)) & 0xFFu))

#define GEVR_INTERP_VIEWS 8
#define GEVR_INTERP_SLOTS 4096
#define GEVR_INTERP_TICK_NS 16666667LL

/* The game, each tick, for every view this screen draws: where its camera is
 * (world units, as bondviewUpdateCameraMatrices takes it), the world scale
 * the matrices carry (D_800364CC), the view's projection scales (P00, P11)
 * and the retrace sequence of the tick. cut: a jump (a level start, a
 * teleport, a respawn, a camera switch): nothing blends across it. */
void gevrInterpCamera(int view, const float position[3], const float look[3], const float up[3],
                      float scale, float p00, float p11, uint32_t sequence, int cut);

/* fast3d, building a game frame's picture. now: the renderer's present clock,
 * period: the display's refresh period (ns). enabled: frames between ticks are
 * wanted at all; off, nothing is recorded and every slot is 0. */
void gevrInterpFrameBegin(int64_t now, int64_t period, int enabled);
/* Before gevrInterpFrameBegin: put the ticks on the local camera's timeline
 * (its locomotion history's anchor), so what walks beside the player and the
 * player's own walk are shown at the same moment. */
void gevrInterpAlign(int64_t anchorTime, uint32_t anchorSequence);
int gevrInterpEnabled(void);
void gevrInterpTag(uint32_t tag);
/* segment 3 (a model's matrices) was set: the next model of the tagged prop */
void gevrInterpModelSegment(void);
/* A modelview matrix load while a prop is tagged. mp: fast3d's model x
 * projection (row vectors, as rsp.MP_matrix), joint: its index in the model's
 * segment 3 block, or -1. Returns the slot (0: still). */
uint16_t gevrInterpMatrix(const float mp[4][4], int joint);
/* The correction of a slot for the frame being drawn now, in its view's eye
 * space (column-major 4x4), or NULL when it stays as the game placed it. */
const float *gevrInterpTickFix(uint16_t slot);
/* Its view's projection scales (P00, P11) */
void gevrInterpSlotProjection(uint16_t slot, float *p00, float *p11);
/* Where the frame drawn now shows things: 0 the frame before last, 1 the last,
 * below 0 further back (-1 the one before that) */
float gevrInterpTickAlpha(void);

/* A refresh redrawing the last game frame: each slot's move from how that frame
 * drew it to where it is now. Returns the number of slots that move. */
int gevrInterpRedrawPrepare(int64_t now);
const float *gevrInterpRedrawFix(uint16_t slot);
float gevrInterpRedrawAlpha(void);

/* the time on the timeline the frame drawn last shows (the present clock, ns) */
int64_t gevrInterpShownTime(void);
/* stats for Show stats / logs: slots this frame, matched, blended */
void gevrInterpStats(unsigned *slots, unsigned *matched, unsigned *moving);

/* The arithmetic, for the tests. W: an affine placement, 3 rows of 4
 * (x' = A x + t, row-major). */
void gevrInterpBlend(const double a[12], const double b[12], double t, double out[12]);
int gevrInterpPlausible(const double a[12], const double b[12], double limit);
int gevrInterpInvert(const double w[12], double out[12]);
void gevrInterpMultiply(const double a[12], const double b[12], double out[12]);
double gevrInterpAlphaAt(int64_t target, int64_t prevTime, int64_t curTime);

#ifdef __cplusplus
}
#endif

#endif
