/* The headset's depth of the real room hiding the game: gevr_envdepth.h. */
#include "gevr_envdepth.h"

#include <math.h>

/* a unit quaternion (x, y, z, w) as a rotation matrix, row-major m[r][c] */
static void quatToMat(const float q[4], float m[3][3])
{
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    m[0][0] = 1 - 2 * (y * y + z * z); m[0][1] = 2 * (x * y - z * w);     m[0][2] = 2 * (x * z + y * w);
    m[1][0] = 2 * (x * y + z * w);     m[1][1] = 1 - 2 * (x * x + z * z); m[1][2] = 2 * (y * z - x * w);
    m[2][0] = 2 * (x * z - y * w);     m[2][1] = 2 * (y * z + x * w);     m[2][2] = 1 - 2 * (x * x + y * y);
}

void gevrEnvDepthViewMake(const float eyeQ[4], const float eyeP[3], const float depthQ[4], const float depthP[3],
                          const float depthTan[4], GevrEnvDepthView *out)
{
    float re[3][3], rd[3][3];
    int r, c, k;
    quatToMat(eyeQ, re);
    quatToMat(depthQ, rd);
    /* a point e in the eye goes to space as re e + eyeP, and into the depth view as
     * rd^T (that - depthP): rot = rd^T re, trans = rd^T (eyeP - depthP) */
    for (r = 0; r < 3; r++) {
        for (c = 0; c < 3; c++) {
            float s = 0.0f;
            for (k = 0; k < 3; k++) s += rd[k][r] * re[k][c];
            out->rot[c * 3 + r] = s;   /* column-major */
        }
        out->trans[r] = 0.0f;
        for (k = 0; k < 3; k++) out->trans[r] += rd[k][r] * (eyeP[k] - depthP[k]);
    }
    /* tangents l..r and d..u across the texture */
    out->uv[0] = 1.0f / (depthTan[1] - depthTan[0]);
    out->uv[1] = -depthTan[0] * out->uv[0];
    out->uv[2] = 1.0f / (depthTan[3] - depthTan[2]);
    out->uv[3] = -depthTan[2] * out->uv[2];
}

/* d = R e, the column-major rot */
static void rotate(const float *rot, const float e[3], float d[3])
{
    int r;
    for (r = 0; r < 3; r++) d[r] = rot[0 * 3 + r] * e[0] + rot[1 * 3 + r] * e[1] + rot[2 * 3 + r] * e[2];
}

int gevrEnvDepthLookup(const GevrEnvDepthView *v, float tx, float ty, float *u, float *vv)
{
    const float e[3] = { tx, ty, -1.0f };
    float d[3];
    rotate(v->rot, e, d);
    *u = *vv = 0.0f;
    if (d[2] > -1e-4f) return 0;   /* the ray does not go into the depth view's front */
    *u = (d[0] / -d[2]) * v->uv[0] + v->uv[1];
    *vv = (d[1] / -d[2]) * v->uv[2] + v->uv[3];
    return *u >= 0.0f && *u <= 1.0f && *vv >= 0.0f && *vv <= 1.0f;
}

float gevrEnvDepthMetres(const GevrEnvDepthView *v, float tx, float ty, float sample, float nearZ, float farZ)
{
    const float e[3] = { tx, ty, -1.0f };
    float d[3], u, vv, ndc, lin, pd[3], pez;
    int r;
    if (!gevrEnvDepthLookup(v, tx, ty, &u, &vv) || !(sample < 1.0f) || !(nearZ > 0.0f)) return -1.0f;
    rotate(v->rot, e, d);
    /* the depth view's window depth to its distance down -z */
    ndc = sample * 2.0f - 1.0f;
    lin = (farZ <= 0.0f || isinf(farZ)) ? 2.0f * nearZ / (1.0f - ndc)
                                        : 2.0f * nearZ * farZ / (farZ + nearZ - ndc * (farZ - nearZ));
    /* the real surface on the depth view's ray, back in the eye: rot^T (pd - trans), its z */
    for (r = 0; r < 3; r++) pd[r] = d[r] / -d[2] * lin - v->trans[r];
    pez = v->rot[2 * 3 + 0] * pd[0] + v->rot[2 * 3 + 1] * pd[1] + v->rot[2 * 3 + 2] * pd[2];
    return pez < 0.0f ? -pez : -1.0f;
}

int gevrEnvDepthHides(float realMetres, float depth, float unitsPerMetre, float margin)
{
    return realMetres >= 0.0f && (realMetres + margin) * unitsPerMetre < depth;
}
