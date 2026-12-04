/* Marks on the real house: gevr_house_decal.h. */
#include "gevr_house_decal.h"

#include <math.h>
#include <string.h>

int gevrHouseRayTris(const float *tris, int n, const float o[3], const float d[3], float maxT,
                     float *t, float normal[3])
{
    float best = maxT;
    int i, found = -1;
    if (!tris || n <= 0 || !(maxT > 0.0f)) return 0;
    for (i = 0; i < n; i++) {
        /* Moller-Trumbore, both faces */
        const float *a = tris + i * 9, *b = a + 3, *c = a + 6;
        const float e1[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
        const float e2[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };
        const float p[3] = { d[1] * e2[2] - d[2] * e2[1], d[2] * e2[0] - d[0] * e2[2], d[0] * e2[1] - d[1] * e2[0] };
        const float det = e1[0] * p[0] + e1[1] * p[1] + e1[2] * p[2];
        float inv, s[3], q[3], u, v, at;
        if (fabsf(det) < 1e-12f) continue;
        inv = 1.0f / det;
        s[0] = o[0] - a[0]; s[1] = o[1] - a[1]; s[2] = o[2] - a[2];
        u = (s[0] * p[0] + s[1] * p[1] + s[2] * p[2]) * inv;
        if (u < 0.0f || u > 1.0f) continue;
        q[0] = s[1] * e1[2] - s[2] * e1[1]; q[1] = s[2] * e1[0] - s[0] * e1[2]; q[2] = s[0] * e1[1] - s[1] * e1[0];
        v = (d[0] * q[0] + d[1] * q[1] + d[2] * q[2]) * inv;
        if (v < 0.0f || u + v > 1.0f) continue;
        at = (e2[0] * q[0] + e2[1] * q[1] + e2[2] * q[2]) * inv;
        if (at <= 0.0f || at > best) continue;
        best = at;
        found = i;
    }
    if (found < 0) return 0;
    {
        const float *a = tris + found * 9, *b = a + 3, *c = a + 6;
        const float e1[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
        const float e2[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };
        float m[3] = { e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0] };
        float len = sqrtf(m[0] * m[0] + m[1] * m[1] + m[2] * m[2]);
        if (len <= 0.0f) return 0;
        if (m[0] * d[0] + m[1] * d[1] + m[2] * d[2] > 0.0f) len = -len;   /* toward the ray's start */
        if (normal) { normal[0] = m[0] / len; normal[1] = m[1] / len; normal[2] = m[2] / len; }
        if (t) *t = best;
    }
    return 1;
}

void gevrHouseDecalsClear(GevrHouseDecals *ds)
{
    memset(ds, 0, sizeof(*ds));
}

int gevrHouseDecalAdd(GevrHouseDecals *ds, const float p[3], const float n[3], float w, float h,
                      float spin, int kind, int type, const unsigned char rgba[4])
{
    const float len = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    GevrHouseDecal *d;
    int slot;
    if (!(len > 1e-6f) || !(w > 0.0f) || !(h > 0.0f) || !isfinite(p[0] + p[1] + p[2])) return -1;
    slot = ds->next;
    ds->next = (ds->next + 1) % GEVR_HOUSE_DECALS;
    d = &ds->d[slot];
    memset(d, 0, sizeof(*d));
    memcpy(d->p, p, sizeof(d->p));
    d->n[0] = n[0] / len; d->n[1] = n[1] / len; d->n[2] = n[2] / len;
    d->w = w;
    d->h = h;
    d->spin = spin;
    d->kind = kind;
    d->type = type;
    if (rgba) memcpy(d->rgba, rgba, 4);
    else d->rgba[0] = d->rgba[1] = d->rgba[2] = d->rgba[3] = 0xff;
    d->serial = ++ds->serial ? ds->serial : ++ds->serial;
    return slot;
}

int gevrHouseDecalCount(const GevrHouseDecals *ds)
{
    int i, c = 0;
    for (i = 0; i < GEVR_HOUSE_DECALS; i++) c += ds->d[i].serial != 0;
    return c;
}

void gevrHouseDecalCorners(const GevrHouseDecal *d, float lift, float corners[4][3])
{
    /* across: level on a wall (as explosion.c's holes); on a floor or ceiling, along x */
    float a[3] = { d->n[2], 0.0f, -d->n[0] }, u[3], a2[3], u2[3], c, s, len;
    int k;
    len = sqrtf(a[0] * a[0] + a[2] * a[2]);
    if (len < 0.2f) { a[0] = 1.0f; a[1] = 0.0f; a[2] = 0.0f; len = 1.0f; }
    a[0] /= len; a[1] /= len; a[2] /= len;
    /* the plane's other axis: normal x across, so a wall's points up */
    u[0] = d->n[1] * a[2] - d->n[2] * a[1];
    u[1] = d->n[2] * a[0] - d->n[0] * a[2];
    u[2] = d->n[0] * a[1] - d->n[1] * a[0];
    len = sqrtf(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);
    for (k = 0; k < 3; k++) u[k] /= len;
    if (u[1] < -1e-3f) for (k = 0; k < 3; k++) u[k] = -u[k], a[k] = -a[k];
    c = cosf(d->spin);
    s = sinf(d->spin);
    for (k = 0; k < 3; k++) {
        a2[k] = a[k] * c + u[k] * s;
        u2[k] = u[k] * c - a[k] * s;
    }
    for (k = 0; k < 3; k++) {
        const float base = d->p[k] + d->n[k] * lift;
        corners[0][k] = base - d->w * a2[k] - d->h * u2[k];
        corners[1][k] = base - d->w * a2[k] + d->h * u2[k];
        corners[2][k] = base + d->w * a2[k] + d->h * u2[k];
        corners[3][k] = base + d->w * a2[k] - d->h * u2[k];
    }
}
