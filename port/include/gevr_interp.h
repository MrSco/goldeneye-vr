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
/* ...a part of an effect that is no prop of its own, past g_Props' 1600
 * indices (explosion.c): a flare of explosion e (40 parts each, 100 explosions),
 * a puff of smoke s (10 parts each, 100 smokes), a flying fleck of debris (200) */
#define GEVR_INTERP_FLARE_BASE 1600u
#define GEVR_INTERP_PUFF_BASE 5600u
#define GEVR_INTERP_FLECK_BASE 6600u
#define GEVR_INTERP_FLECK_END 6800u
/* ...a bullet spark (glass2.c: 100 where they hit, then 50 that fly) */
#define GEVR_INTERP_SPARK_BASE 6800u
#define GEVR_INTERP_SPARK_END 6950u
#define GEVR_INTERP_TAG_EFFECT(index) GEVR_INTERP_TAG_PROP((uint32_t)(index), 0)
/* ...a shard of broken glass (glass.c, 200 at most): past g_Props' indices */
#define GEVR_INTERP_SHARD_BASE 7680u
#define GEVR_INTERP_TAG_SHARD(piece) GEVR_INTERP_TAG_PROP(GEVR_INTERP_SHARD_BASE + (uint32_t)(piece), 0)
/* ...a body that is no prop (a ragdoll, gevr_ragdoll.c): past g_Props' indices */
#define GEVR_INTERP_BODY_BASE 7936u
#define GEVR_INTERP_TAG_BODY(body) GEVR_INTERP_TAG_PROP(GEVR_INTERP_BODY_BASE + (uint32_t)(body), 0)
/* ...the view of player n (split screen, spectators): set at each view's start */
#define GEVR_INTERP_TAG_VIEW(view) (0x56680000u | 0x8000u | (((uint32_t)(view)) & 0xFFu))
/* ...within the open prop, the model whose matrices (segment 3) are set next:
 * an id of its own (objecthandler.c, from the model instance), so its joints
 * pair whatever order the prop's models are drawn in, and whichever of them
 * this frame leaves out (a muzzle flash, a dropped gun). Untagged models are
 * counted in drawing order. */
#define GEVR_INTERP_TAG_MODEL(id) (0x56680000u | 0x2000u | (((uint32_t)(id)) & 0x1FFFu))
/* a model's id for its tag: from the model instance, the same every frame while
 * it lives (objecthandler.c drawjointlist). Two of one prop's models sharing an
 * id (1 in 8192 a pair) are told apart by drawing order, as untagged ones are. */
static inline uint32_t gevrInterpModelId(const void *model)
{
    return (uint32_t)((((uintptr_t)model >> 4) * 2654435761u) >> 19) & 0x1FFFu;
}

/* ...the open tag's matrices drawn for the first time since its slot was filled
 * (a pooled spark, fleck, shard or body taken again, a prop slot taken by a new
 * prop): kept, so the frame after pairs with them, but never paired with what
 * held the slot a tick before, even close by. Sent after the tag it marks. */
#define GEVR_INTERP_TAG_FRESH 0x56681000u

#define GEVR_INTERP_VIEWS 8
#define GEVR_INTERP_SLOTS 4096
/* A prop is kept whole or not at all: one opened with fewer slots left than this
 * is drawn as the game placed it (gevrInterpOverflows), never some parts moved
 * and the rest not. Past every prop's matrices measured (docs/high-refresh.md). */
#define GEVR_INTERP_PROP_RESERVE 256
#define GEVR_INTERP_SKINS 64   /* skinned meshes a frame keeps the bones of */
#define GEVR_INTERP_BONES 64   /* gevr_skin_mesh.h GEVR_SKIN_BONES */
#define GEVR_INTERP_TICK_NS 16666667LL

/* For the game's pools: the views (and passes) a slot's thing has been drawn in
 * since the slot was filled; the pool clears *shown when it fills the slot.
 * Returns 1 on its first draw in this view and pass: send GEVR_INTERP_TAG_FRESH.
 * view: the view the game draws now (g_gevrInterpDrawView, lv.c); one past the
 * screen's neither counts nor marks. */
static inline int gevrInterpFirstShow(uint16_t *shown, uint32_t view, uint32_t pass)
{
    uint16_t bit;
    int fresh;
    if (view >= GEVR_INTERP_VIEWS) return 0;
    bit = (uint16_t)(1u << (view * 2u + (pass & 1u)));
    fresh = !(*shown & bit);
    *shown |= bit;
    return fresh;
}
/* lv.c: the player whose view the game is drawing (GEVR_INTERP_TAG_VIEW's) */
extern uint32_t g_gevrInterpDrawView;

/* The game, each tick, for every view this screen draws: where its camera is
 * (world units, as bondviewUpdateCameraMatrices takes it), the world scale
 * the matrices carry (D_800364CC), the view's projection (g_viProjectionMatrixF,
 * row vectors) and the retrace sequence of the tick. cut: a jump (a level
 * start, a teleport, a respawn, a camera switch): nothing blends across it. */
void gevrInterpCamera(int view, const float position[3], const float look[3], const float up[3],
                      float scale, const float proj[16], uint32_t sequence, int cut);

/* fast3d, building a game frame's picture. now: the renderer's present clock,
 * period: the display's refresh period (ns). enabled: frames between ticks are
 * wanted at all; off, nothing is recorded and every slot is 0. */
void gevrInterpFrameBegin(int64_t now, int64_t period, int enabled);
/* Before gevrInterpFrameBegin: put the ticks on the local camera's timeline
 * (its locomotion history's anchor), so what walks beside the player and the
 * player's own walk are shown at the same moment. */
void gevrInterpAlign(int64_t anchorTime, uint32_t anchorSequence);
/* The same, only from a history that took this tick's camera: newestSequence,
 * its newest pose's, is the newest camera handed over (gevrInterpCamera). A
 * history left from an earlier view (one player's walk, then split screen)
 * would hold the clock to an anchor nothing updates any more. */
void gevrInterpAlignFresh(int64_t anchorTime, uint32_t anchorSequence, uint32_t newestSequence);
/* The same, from the walk's newest pose: the tick of the newest camera handed
 * over (gevrInterpCamera) was at time. For a history that counts its own ticks
 * (the headset's, by game frame). */
void gevrInterpAlignLatest(int64_t time);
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

/* Views (split screen, spectators, third person, cutscenes): the view whose
 * draws the renderer is taking now (the last view tag; 0 before any, 8 and up
 * a pass that is not shown), its projection as the game gave it (row vectors;
 * 0 when the view has no camera this frame), and which views' cameras moved
 * on from the frame before (a bit each), so the frames between ticks can move
 * each view's camera as well as what it sees. */
int gevrInterpView(void);
int gevrInterpViewProjection(int view, float out[16]);
unsigned gevrInterpViewsPaired(void);
/* A view's camera move from the game frame's to where the delayed timeline has
 * it, in the game frame's eye space (column-major 4x4: a point as that frame's
 * camera saw it, as the shown camera sees it). redraw 0: the frame drawn now
 * (gevrInterpFrameBegin's target), 1: the refresh gevrInterpRedrawPrepare set
 * up. 0 when the view's camera did not move on (a cut, no camera). */
int gevrInterpViewDelta(int view, int redraw, float out[16]);
/* Where the frame drawn now shows things: 0 the frame before last, 1 the last,
 * below 0 further back (-1 the one before that) */
float gevrInterpTickAlpha(void);

/* A skinned mesh drawn at a slot (Bean's GPU skins): its bones, GEVR_INTERP_BONES
 * rows of a 3x4 affine (row-major) relative to the slot's placement, and which are
 * valid (a bit each). The bones are blended on the same timeline as the slot, so
 * a body's pose moves between ticks as well as the body. Returns 1 + the skin's
 * entry (0: not kept) and sets *shown to the rows the frame drawn now shows, or to
 * NULL when they are drawn as given. The same rows again at a slot are the same
 * skin (another run of its mesh). */
int gevrInterpSkin(uint16_t slot, const float *rows, const uint32_t valid[2], const float **shown);
/* the rows for the refresh gevrInterpRedrawPrepare set up, or NULL as kept */
const float *gevrInterpRedrawSkin(int skin);

/* A refresh redrawing the last game frame: each slot's move from how that frame
 * drew it to where it is now. Returns the number of slots that move. */
int gevrInterpRedrawPrepare(int64_t now);
const float *gevrInterpRedrawFix(uint16_t slot);
/* how many slots and skins the last gevrInterpRedrawPrepare moved (0 after a new
 * game frame begins), and a number that changes with each prepare and each frame
 * begun, so a renderer writes a refresh's moved vertices once however many passes
 * draw it (an emulated multiview's two eyes) */
int gevrInterpRedrawMoving(void);
uint32_t gevrInterpRedrawSerial(void);
float gevrInterpRedrawAlpha(void);

/* the time on the timeline the frame drawn last shows (the present clock, ns) */
int64_t gevrInterpShownTime(void);
/* stats for Show stats / logs: slots this frame, matched, blended */
void gevrInterpStats(unsigned *slots, unsigned *matched, unsigned *moving);
/* props refused for want of slots since the start (GEVR_INTERP_PROP_RESERVE), and
 * the most slots a frame has kept */
unsigned gevrInterpOverflows(void);
unsigned gevrInterpPeakSlots(void);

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
