/*
 * Motion throw arithmetic (port/src/gevr_throw.c, #384): the release velocity
 * and the throw aim help. port/tests/test_throw_release.py builds and runs it.
 */
#include "gevr_throw.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define G 0.27777779f   /* GoldenEye's projectile gravity, units per tick squared (propobj.c) */

static int s_fail;

static void check(int ok, const char *what)
{
    if (!ok)
    {
        printf("FAIL: %s\n", what);
        s_fail = 1;
    }
}

static float deg_between(const float a[3], const float b[3])
{
    float la = sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
    float lb = sqrtf(b[0] * b[0] + b[1] * b[1] + b[2] * b[2]);
    double c = (a[0] * b[0] + a[1] * b[1] + a[2] * b[2]) / (la * lb);
    if (c > 1.0) c = 1.0;
    if (c < -1.0) c = -1.0;
    return (float)(acos(c) * 180.0 / 3.14159265358979);
}

/* a direction pitch degrees above level, toward -Z (ahead), at speed */
static void ahead(float pitch, float speed, float out[3])
{
    double p = pitch * 3.14159265358979 / 180.0;
    out[0] = 0.0f;
    out[1] = (float)(sin(p) * speed);
    out[2] = (float)(-cos(p) * speed);
}

/*
 * An overhand throw sampled at hz: the hand speeds up to 6 m/s level and
 * ahead, then (the late release) slows and curves down 40 degrees over the
 * last ticks before the grip opens. The release frame points far down; the
 * throw must leave about level.
 */
static void overhand(GevrThrowHistory *h, float hz, float *now)
{
    int n = (int)(hz * 0.30f), i, peak = (int)(hz * 0.22f);
    float t = 0.0f, v[3];

    gevrThrowReset(h);
    for (i = 0; i <= n; i++)
    {
        t = i / hz;
        if (i <= peak)
        {
            ahead(10.0f * (1.0f - (float)i / peak), 6.0f * (float)i / peak, v);
        }
        else
        {
            float k = (float)(i - peak) / (n - peak);
            ahead(-40.0f * k, 6.0f * (1.0f - 0.6f * k), v);
        }
        gevrThrowPush(h, v, t);
    }
    *now = t;
}

static void test_late_release(void)
{
    static const float rates[] = { 60.0f, 72.0f, 90.0f, 120.0f };
    float level[3], dir[3], now, speed;
    GevrThrowHistory h;
    int r;

    ahead(0.0f, 1.0f, level);
    for (r = 0; r < 4; r++)
    {
        char what[128];
        float last[3];
        float age;
        overhand(&h, rates[r], &now);
        speed = gevrThrowRelease(&h, now, GEVR_THROW_WINDOW_S, GEVR_THROW_RADIUS_S, dir, &age);
        snprintf(what, sizeof what, "%.0f Hz: the peak was ~80 ms before the release (%.0f ms)", rates[r], age * 1000.0f);
        check(fabsf(age - 0.08f) < 0.02f, what);
        snprintf(what, sizeof what, "%.0f Hz: the throw leaves within 6 deg of the peak's level line (%.1f)",
                 rates[r], deg_between(dir, level));
        check(deg_between(dir, level) < 6.0f, what);
        snprintf(what, sizeof what, "%.0f Hz: the speed is the peak's 6 m/s (%.2f)", rates[r], speed);
        check(fabsf(speed - 6.0f) < 0.05f, what);
        /* the release frame itself, what the old 60/40 blend leaned on, points well down */
        last[0] = h.s[(h.head + GEVR_THROW_SAMPLES - 1) % GEVR_THROW_SAMPLES].v[0];
        last[1] = h.s[(h.head + GEVR_THROW_SAMPLES - 1) % GEVR_THROW_SAMPLES].v[1];
        last[2] = h.s[(h.head + GEVR_THROW_SAMPLES - 1) % GEVR_THROW_SAMPLES].v[2];
        snprintf(what, sizeof what, "%.0f Hz: the scenario's release frame is >= 30 deg low", rates[r]);
        check(deg_between(last, level) >= 30.0f, what);
    }
}

static void test_window_and_noise(void)
{
    GevrThrowHistory h;
    float v[3], dir[3], level[3];
    float speed;
    int i;

    ahead(0.0f, 1.0f, level);
    /* a fast backswing long before the release is out of the window */
    gevrThrowReset(&h);
    ahead(0.0f, -9.0f, v);   /* backwards, 9 m/s */
    gevrThrowPush(&h, v, 0.0f);
    for (i = 1; i <= 10; i++)
    {
        ahead(0.0f, 4.0f, v);
        gevrThrowPush(&h, v, 0.30f + i / 60.0f);
    }
    speed = gevrThrowRelease(&h, 0.30f + 10 / 60.0f, GEVR_THROW_WINDOW_S, GEVR_THROW_RADIUS_S, dir, NULL);
    check(fabsf(speed - 4.0f) < 0.01f && deg_between(dir, level) < 0.5f, "an old backswing outside the window is ignored");

    /* one sample with a wild direction at the peak is steadied by its neighbours */
    gevrThrowReset(&h);
    for (i = 0; i < 12; i++)
    {
        if (i == 8)
        {
            v[0] = 3.0f; v[1] = 0.0f; v[2] = -6.0f;   /* 6.7 m/s, 27 deg to the side */
        }
        else
        {
            ahead(0.0f, i < 8 ? 5.0f + 0.1f * i : 5.5f, v);
        }
        gevrThrowPush(&h, v, i / 60.0f);
    }
    speed = gevrThrowRelease(&h, 11 / 60.0f, GEVR_THROW_WINDOW_S, GEVR_THROW_RADIUS_S, dir, NULL);
    check(deg_between(dir, level) < 12.0f, "a lone sideways sample at the peak is averaged with its neighbours");
    check(speed > 6.6f, "the speed is still the peak's");

    /* nothing in the window */
    gevrThrowReset(&h);
    check(gevrThrowRelease(&h, 1.0f, GEVR_THROW_WINDOW_S, GEVR_THROW_RADIUS_S, dir, NULL) == 0.0f
          && dir[0] == 0.0f && dir[1] == 0.0f && dir[2] == 0.0f, "an empty history gives no throw");

    /* the ring wraps */
    gevrThrowReset(&h);
    for (i = 0; i < GEVR_THROW_SAMPLES * 3; i++)
    {
        ahead(0.0f, (float)(i % 7), v);
        gevrThrowPush(&h, v, i / 90.0f);
    }
    check(h.count == GEVR_THROW_SAMPLES, "the ring holds GEVR_THROW_SAMPLES");
}

/* GoldenEye's flight (propobj.c): x, z explicit; y trapezoid. Where it is when
 * it has come x horizontal units, or 0 if it never gets there in 600 ticks. */
static int fly_to(const float src[3], const float vel[3], float horiz, float out[3])
{
    float p[3] = { src[0], src[1], src[2] }, vy = vel[1];
    float vh = sqrtf(vel[0] * vel[0] + vel[2] * vel[2]);
    int i;

    if (!(vh > 1e-6f))
    {
        return 0;
    }
    for (i = 0; i < 600; i++)
    {
        float next = vy - G;
        float gone = sqrtf((p[0] - src[0]) * (p[0] - src[0]) + (p[2] - src[2]) * (p[2] - src[2]));
        if (gone + vh >= horiz)
        {
            float f = (horiz - gone) / vh;   /* part of this tick */
            out[0] = p[0] + vel[0] * f;
            out[2] = p[2] + vel[2] * f;
            out[1] = p[1] + vy * f - 0.5f * G * f * f;
            return 1;
        }
        p[0] += vel[0];
        p[2] += vel[2];
        p[1] += (vy + next) * 0.5f;
        vy = next;
    }
    return 0;
}

static void test_aim_arc(void)
{
    static const float dist[] = { 200.0f, 500.0f, 900.0f, 1500.0f };
    static const float rise[] = { -150.0f, 0.0f, 120.0f };
    float src[3] = { 10.0f, 150.0f, -20.0f };
    int i, j;

    for (i = 0; i < 4; i++)
    {
        for (j = 0; j < 3; j++)
        {
            float target[3] = { src[0] + dist[i] * 0.6f, src[1] + rise[j], src[2] - dist[i] * 0.8f };
            float dir[3], vel[3], at[3];
            char what[160];
            int ok = gevrThrowAimArc(src, target, 25.0f, G, dir);   /* the trigger knife's speed */

            vel[0] = dir[0] * 25.0f; vel[1] = dir[1] * 25.0f; vel[2] = dir[2] * 25.0f;
            snprintf(what, sizeof what, "arc %.0f away, %+.0f up: reachable at 25/tick", dist[i], rise[j]);
            check(ok, what);
            snprintf(what, sizeof what, "arc %.0f away, %+.0f up: lands within 2 units", dist[i], rise[j]);
            check(fly_to(src, vel, dist[i], at) && fabsf(at[1] - target[1]) < 2.0f, what);
        }
    }
    {
        float target[3] = { 0.0f, 0.0f, -100000.0f }, dir[3];
        float o[3] = { 0.0f, 0.0f, 0.0f };
        check(!gevrThrowAimArc(o, target, 10.0f, G, dir) && fabsf(dir[1] - 0.70710678f) < 1e-4f,
              "out of reach: the 45 degree arc toward the target");
    }
}

static void test_assist(void)
{
    float src[3] = { 0.0f, 150.0f, 0.0f };
    float target[3] = { 120.0f, 140.0f, -700.0f };   /* 7 m ahead, a little right */
    float vel[3], orig[3], at[3], speed, dist;
    char what[160];

    dist = sqrtf(120.0f * 120.0f + 700.0f * 700.0f);
    /* a throw 15 degrees left of the target, level, 30 units a tick */
    {
        double yaw = atan2(120.0, 700.0) - 15.0 * 3.14159265358979 / 180.0;   /* radians right of ahead */
        orig[0] = (float)(sin(yaw) * 30.0);
        orig[1] = 0.0f;
        orig[2] = (float)(-cos(yaw) * 30.0);
    }

    vel[0] = orig[0]; vel[1] = orig[1]; vel[2] = orig[2];
    check(!gevrThrowAssist(vel, src, target, G, 0.0f) && vel[0] == orig[0] && vel[2] == orig[2],
          "strength 0 leaves the throw alone");

    vel[0] = orig[0]; vel[1] = orig[1]; vel[2] = orig[2];
    check(gevrThrowAssist(vel, src, target, G, 1.0f), "strength 1 bends a throw 15 degrees off");
    speed = sqrtf(vel[0] * vel[0] + vel[1] * vel[1] + vel[2] * vel[2]);
    check(fabsf(speed - 30.0f) < 1e-3f, "the help keeps the throw's speed (Throw power)");
    snprintf(what, sizeof what, "strength 1 lands on the point looked at");
    check(fly_to(src, vel, dist, at) && fabsf(at[0] - target[0]) < 2.0f && fabsf(at[1] - target[1]) < 2.0f
          && fabsf(at[2] - target[2]) < 2.0f, what);

    {
        float part[3] = { orig[0], orig[1], orig[2] };
        float full = deg_between(orig, vel), some;
        check(gevrThrowAssist(part, src, target, G, 0.35f), "strength 0.35 bends it too");
        some = deg_between(orig, part);
        snprintf(what, sizeof what, "0.35 turns it about a third of the way (%.1f of %.1f deg)", some, full);
        check(some > 0.30f * full && some < 0.40f * full, what);
    }

    /* looking at the sky: out of reach at this speed, no help */
    {
        float far[3] = { 0.0f, 400000.0f, -1000000.0f };
        float up[3];
        ahead(20.0f, 30.0f, up);
        orig[0] = up[0]; orig[1] = up[1]; orig[2] = up[2];
        vel[0] = up[0]; vel[1] = up[1]; vel[2] = up[2];
        check(!gevrThrowAssist(vel, src, far, G, 1.0f) && vel[1] == orig[1], "a point out of reach gets no help");
    }

    /* 40 degrees off: no help (XRI's 30 degree cone) */
    {
        double yaw = atan2(120.0, 700.0) - 40.0 * 3.14159265358979 / 180.0;
        vel[0] = (float)(sin(yaw) * 30.0); vel[1] = 0.0f; vel[2] = (float)(-cos(yaw) * 30.0);
        orig[0] = vel[0]; orig[2] = vel[2];
        check(!gevrThrowAssist(vel, src, target, G, 1.0f) && vel[0] == orig[0] && vel[2] == orig[2],
              "a throw 40 degrees off the point looked at gets no help");
    }
}

int main(void)
{
    test_late_release();
    test_window_and_noise();
    test_aim_arc();
    test_assist();
    if (s_fail)
    {
        return 1;
    }
    printf("throw release: all checks passed\n");
    return 0;
}
