#include "gevr_throw.h"
#include <math.h>

void gevrThrowReset(GevrThrowHistory *h)
{
    h->head = 0;
    h->count = 0;
}

void gevrThrowPush(GevrThrowHistory *h, const float v[3], float t)
{
    GevrThrowSample *s = &h->s[h->head];

    s->v[0] = v[0];
    s->v[1] = v[1];
    s->v[2] = v[2];
    s->speed = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    s->t = t;
    h->head = (h->head + 1) % GEVR_THROW_SAMPLES;
    if (h->count < GEVR_THROW_SAMPLES)
    {
        h->count++;
    }
}

float gevrThrowRelease(const GevrThrowHistory *h, float now, float window, float radius, float out[3], float *age)
{
    const GevrThrowSample *peak = 0;
    float sum[3] = { 0.0f, 0.0f, 0.0f };
    float len;
    int i;

    out[0] = out[1] = out[2] = 0.0f;
    if (age)
    {
        *age = 0.0f;
    }
    for (i = 0; i < h->count; i++)
    {
        const GevrThrowSample *s = &h->s[(h->head - 1 - i + 2 * GEVR_THROW_SAMPLES) % GEVR_THROW_SAMPLES];

        if (now - s->t > window)
        {
            break;   /* newest first: the rest are older still */
        }
        if (peak == 0 || s->speed > peak->speed)
        {
            peak = s;
        }
    }
    if (peak == 0 || !(peak->speed > 0.0f))
    {
        return 0.0f;
    }
    for (i = 0; i < h->count; i++)
    {
        const GevrThrowSample *s = &h->s[(h->head - 1 - i + 2 * GEVR_THROW_SAMPLES) % GEVR_THROW_SAMPLES];
        float d = s->t - peak->t;

        if (now - s->t > window)
        {
            break;
        }
        if (d <= radius && d >= -radius)
        {
            sum[0] += s->v[0];
            sum[1] += s->v[1];
            sum[2] += s->v[2];
        }
    }
    len = sqrtf(sum[0] * sum[0] + sum[1] * sum[1] + sum[2] * sum[2]);
    if (!(len > 1e-6f))
    {
        len = peak->speed;
        sum[0] = peak->v[0];
        sum[1] = peak->v[1];
        sum[2] = peak->v[2];
    }
    out[0] = sum[0] / len;
    out[1] = sum[1] / len;
    out[2] = sum[2] / len;
    if (age)
    {
        *age = now - peak->t;
    }
    return peak->speed;
}

int gevrThrowAimArc(const float src[3], const float target[3], float speed, float gravity, float out[3])
{
    float d[3] = { target[0] - src[0], target[1] - src[1], target[2] - src[2] };
    float x = sqrtf(d[0] * d[0] + d[2] * d[2]);
    float y = d[1];
    float hx, hz, v2, disc, c, s, len;

    if (x < 1e-4f || !(gravity > 0.0f) || !(speed > 0.0f))
    {
        /* straight up or down, or no gravity: at the target */
        len = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (!(len > 1e-6f))
        {
            out[0] = out[1] = out[2] = 0.0f;
            return 0;
        }
        out[0] = d[0] / len;
        out[1] = d[1] / len;
        out[2] = d[2] / len;
        return 1;
    }
    hx = d[0] / x;
    hz = d[2] / x;
    v2 = speed * speed;
    disc = v2 * v2 - gravity * (gravity * x * x + 2.0f * y * v2);
    if (disc < 0.0f)
    {
        /* out of reach: the 45 degree arc, the farthest this speed goes */
        out[0] = hx * 0.70710678f;
        out[1] = 0.70710678f;
        out[2] = hz * 0.70710678f;
        return 0;
    }
    /* tan(theta) = (v^2 - sqrt(disc)) / (g x), the low arc, as a direction */
    c = gravity * x;
    s = v2 - sqrtf(disc);
    len = sqrtf(c * c + s * s);
    out[0] = hx * c / len;
    out[1] = s / len;
    out[2] = hz * c / len;
    return 1;
}

int gevrThrowAssist(float vel[3], const float src[3], const float target[3], float gravity, float strength)
{
    float speed = sqrtf(vel[0] * vel[0] + vel[1] * vel[1] + vel[2] * vel[2]);
    float to[3] = { target[0] - src[0], target[1] - src[1], target[2] - src[2] };
    float tolen = sqrtf(to[0] * to[0] + to[1] * to[1] + to[2] * to[2]);
    float d0[3], d1[3], dot, w0, w1, len;
    double ang, sn;
    int k;

    if (!(strength > 0.0f) || !(speed > 1e-4f) || !(tolen > 1e-4f))
    {
        return 0;
    }
    if (strength > 1.0f)
    {
        strength = 1.0f;
    }
    for (k = 0; k < 3; k++)
    {
        d0[k] = vel[k] / speed;
    }
    /* XRI: no help for a throw more than 30 degrees off the point looked at */
    if ((d0[0] * to[0] + d0[1] * to[1] + d0[2] * to[2]) / tolen < GEVR_THROW_ASSIST_COS)
    {
        return 0;
    }
    /* out of reach at this speed (the sky, a far wall): no help; it keeps Throw power */
    if (!gevrThrowAimArc(src, target, speed, gravity, d1))
    {
        return 0;
    }
    /* slerp(d0, d1, strength), at the throw's own speed (double: the game's acosf is a table) */
    dot = d0[0] * d1[0] + d0[1] * d1[1] + d0[2] * d1[2];
    if (dot > 1.0f) dot = 1.0f;
    if (dot < -1.0f) dot = -1.0f;
    ang = acos((double)dot);
    sn = sin(ang);
    if (sn < 1e-6)
    {
        w0 = 1.0f - strength;
        w1 = strength;
    }
    else
    {
        w0 = (float)(sin((1.0 - strength) * ang) / sn);
        w1 = (float)(sin(strength * ang) / sn);
    }
    for (k = 0; k < 3; k++)
    {
        vel[k] = d0[k] * w0 + d1[k] * w1;
    }
    len = sqrtf(vel[0] * vel[0] + vel[1] * vel[1] + vel[2] * vel[2]);
    if (!(len > 1e-6f))
    {
        for (k = 0; k < 3; k++) vel[k] = d0[k] * speed;
        return 0;
    }
    for (k = 0; k < 3; k++)
    {
        vel[k] *= speed / len;
    }
    return 1;
}
