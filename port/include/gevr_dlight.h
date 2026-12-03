/*
 * Dynamic lights (issue #386): muzzle flashes, explosions, sparks and the
 * watch laser light the world round them, per pixel.
 *
 * The game (src/game) reports what is giving off light; this module keeps a
 * small pool of emitters with smoothed envelopes (no strobing: a shot holds,
 * then fades; sustained fire keeps a floor between rounds), and once per
 * player view picks the brightest few and stages them in the game camera's
 * view space for the renderer (port/fast3d). Each room drawn carries a mask
 * of the staged lights that may reach it (the source room and the rooms
 * behind open portals the light touches), so light does not pass walls.
 *
 * Plain C so the game sources, the Fast3D renderer and native tests share it.
 */
#ifndef GEVR_DLIGHT_H
#define GEVR_DLIGHT_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* gDPNoOpTag: the room mask of the draws that follow (low 8 bits), and the
 * view's staged light set (low 16 bits: gevrDlightGetSet's id) */
#define GEVR_DL_TAG_MASK_PREFIX 0x56650000u
#define GEVR_DL_TAG_SET_PREFIX  0x56660000u
#define GEVR_DL_TAG_PREFIX_MASK 0xFFFF0000u

#define GEVR_DL_MAX_VIEW_LIGHTS 8
#define GEVR_DL_MAX_EMITTERS    48
#define GEVR_DL_SET_RING        32

/* Graphics -> Dynamic lights (VrDynamicLights) */
#define GEVR_DL_MODE_OFF        0
#define GEVR_DL_MODE_EXPLOSIONS 1
#define GEVR_DL_MODE_ALL        2

enum GevrDlightKind {
    GEVR_DL_KIND_MUZZLE = 0,    /* a gun's flash: the player's, a guard's, a remote player's */
    GEVR_DL_KIND_MUZZLE_SOFT,   /* a silenced gun's */
    GEVR_DL_KIND_MUZZLE_HEAVY,  /* shotgun, magnum, rocket/grenade launcher, tank */
    GEVR_DL_KIND_LASER,         /* the watch laser and the Moonraker laser: a steady glow */
    GEVR_DL_KIND_SPARK,         /* a bullet's spark off a wall or an object */
    GEVR_DL_KIND_EXPLOSION,     /* a fireball: set every frame it burns */
    GEVR_DL_KIND_COUNT
};

/* One emitter's look: radius in world units, colour, peak gain, envelope. */
typedef struct GevrDlightStyle {
    float radius;
    float color[3];
    float peak;
    float holdSec;     /* full brightness after a flash */
    float fadeSec;     /* time constant of the fade after the hold */
    float sustainSec;  /* another flash within this keeps the floor */
    float sustainFloor;/* fraction of peak held between rounds of sustained fire */
    float priority;
} GevrDlightStyle;

const GevrDlightStyle *gevrDlightStyle(int kind);

/* A light for one view, in world space (gevrDlightCollect) */
typedef struct GevrDlightSource {
    float pos[3];
    float radius;
    float color[3];     /* colour times the envelope's gain */
    float weight;       /* selection score */
    int16_t room;       /* the room it is in, -1 unknown */
    uint8_t kind;
} GevrDlightSource;

/* A view's staged lights in the game camera's view space, for the renderer */
typedef struct GevrDlightSet {
    float posInvR[GEVR_DL_MAX_VIEW_LIGHTS][4]; /* xyz view position, w = 1 / radius */
    float color[GEVR_DL_MAX_VIEW_LIGHTS][4];   /* rgb gain, a unused */
    float headP[2];                            /* the projection's P00 and P11 */
    uint32_t count;
    uint32_t gen;                              /* unique per staged set (renderer caches by it) */
} GevrDlightSet;

/* Level start and end: no emitters */
void gevrDlightReset(void);

/* VrDynamicLights, read through here so tests can set it */
int gevrDlightMode(void);
void gevrDlightSetMode(int mode);
/* whether a kind is wanted under the current mode */
int gevrDlightKindEnabled(int kind);

/*
 * A source is giving off light this frame. key identifies the emitter
 * (a hand of a player, a guard, an explosion slot) so repeated flashes of
 * the same gun share one envelope. For a flash kind this (re)triggers the
 * envelope; an explosion's gain is given directly (its fireball's life) and
 * it goes out when not refreshed.
 */
void gevrDlightFlash(int kind, uint32_t key, const float pos[3], int room);
void gevrDlightSetSteady(int kind, uint32_t key, const float pos[3], int room, float radius, float gain,
                         const float color[3]);

/* Advance the envelopes by dt seconds (game time, once per game frame) */
void gevrDlightTick(float dt);

/*
 * The lights worth drawing near camPos, brightest first, at most max.
 * Returns the count.
 */
int gevrDlightCollect(GevrDlightSource *out, int max, const float camPos[3]);

/* Staging for the renderer (a ring: a set lives a few frames, long enough for its replays) */
int gevrDlightPushSet(const GevrDlightSet *set);
const GevrDlightSet *gevrDlightGetSet(int id);

/* Envelope helpers exposed for tests */
uint32_t gevrDlightActiveCount(void);
float gevrDlightEmitterGain(int kind, uint32_t key);

/* the summed gain cap a pixel takes (the shader's, for tests and the docs) */
#define GEVR_DL_PIXEL_CAP 1.2f

#ifdef __cplusplus
}
#endif

#endif /* GEVR_DLIGHT_H */
