#ifndef GEVR_THROW_H
#define GEVR_THROW_H

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Motion throw (#384): the release velocity of a thrown knife, grenade or
 * mine from the hand's recent velocity. The game side is bondview2.c
 * gevrMotionThrowTick; this is its arithmetic, with no game state
 * (port/tests/test_throw_release.py). No atan2f/acosf here: the game's own
 * replace the C library's (see gevr_bodyslot.c).
 *
 * Players open the hand late, after the arm's fastest moment, when the hand
 * is slowing and its path curving (down for an overhand throw), so the
 * velocity at the release frame sends the throw low and wide. The throw takes
 * the fastest sample in a short window before the release instead, as
 * Perfect Dark VR does (bondgun.c vr_throw: the peak of the last 15 ticks),
 * averaged with the samples next to it in time, as the SteamVR Interaction
 * System's advanced estimation does (Hand.GetEstimatedPeakVelocities), so one
 * noisy sample cannot steer it.
 */

#define GEVR_THROW_SAMPLES 32

typedef struct
{
    float v[3];    /* velocity, any frame (the game's world), m/s */
    float speed;
    float t;       /* seconds, any clock that only goes forward */
} GevrThrowSample;

typedef struct
{
    GevrThrowSample s[GEVR_THROW_SAMPLES];
    int head;      /* the next slot written */
    int count;
} GevrThrowHistory;

void gevrThrowReset(GevrThrowHistory *h);
void gevrThrowPush(GevrThrowHistory *h, const float v[3], float t);

/*
 * The release velocity at time now: the fastest sample no older than window
 * seconds, averaged with every sample within radius seconds of it. out gets
 * the averaged velocity's direction (unit) and the function returns the
 * fastest sample's speed (what the throw's strength is scaled from), or 0
 * with out zeroed when the window holds nothing. age (may be NULL): how long
 * before now the fastest sample was, seconds (the log: how late the hand opened).
 */
float gevrThrowRelease(const GevrThrowHistory *h, float now, float window, float radius, float out[3], float *age);

#define GEVR_THROW_WINDOW_S 0.25f   /* Perfect Dark VR: 15 ticks at 60 Hz */
#define GEVR_THROW_RADIUS_S 0.02f   /* the peak and its neighbour each side at 60-90 Hz */

/*
 * Throw aim help: the Unity XR Interaction Toolkit's gaze assistance
 * (XRGazeAssistance.GetAssistedVelocityInternal): a throw within
 * GEVR_THROW_ASSIST_DEG of the point the player looks at is turned toward an
 * arc that lands there, by strength (0..1; XRI's 0.8, here 0.35 as the Quake
 * VR port's, the council's call for a one-hit-kill knife). Two departures:
 * the arc is solved at the throw's own speed (XRI solves at a 45 degree or
 * the flattest arc and blends the speed 80% toward it, which would override
 * Throw power), the low arc (a knife flies flat); a target out of reach at
 * that speed (the sky, a far wall) gets no help.
 * And no gaze tracking: the "gaze" is where the head looks, the view's centre.
 *
 * vel: the launch velocity (units per tick), changed in place. src: where it
 * leaves. target: the point looked at. gravity: units per tick squared
 * (GoldenEye's projectiles: 0.27777779). Returns 1 when it bent the throw.
 */
#define GEVR_THROW_ASSIST_DEG 30.0f
#define GEVR_THROW_ASSIST_COS 0.8660254f   /* cos 30 degrees */
int gevrThrowAssist(float vel[3], const float src[3], const float target[3], float gravity, float strength);

/*
 * The launch direction (unit) that lands a throw of the given speed on target
 * from src under gravity, the low arc; 0 (out set to the 45 degree arc toward
 * the target) when the target is out of reach at that speed.
 */
int gevrThrowAimArc(const float src[3], const float target[3], float speed, float gravity, float out[3]);

#ifdef __cplusplus
}
#endif

#endif
