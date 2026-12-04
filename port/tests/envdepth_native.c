/* The room depth test's math (port/src/gevr_envdepth.c, the shader in C): a real thing in front
 * of a guard hides him, one behind him does not, nor the floor he stands on; the depth view's
 * own pose and field of view are followed. */
#include "gevr_envdepth.h"

#include <math.h>
#include <stdio.h>

static int s_failed;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); s_failed = 1; } } while (0)
#define NEAR(a, b, e) (fabsf((a) - (b)) <= (e))

/* the game's view units: 100 a metre */
static const float UNITS = 100.0f;

/* the depth view's window depth of a point at distance metres (infinite far plane) */
static float depthSample(float metres, float nearZ)
{
    return (1.0f - 2.0f * nearZ / metres) * 0.5f + 0.5f;
}

static const float IDQ[4] = { 0, 0, 0, 1 }, ORIGIN[3] = { 0, 0, 0 };
static const float TAN[4] = { -1.0f, 1.0f, -1.0f, 1.0f };

static void test_straight(void)
{
    GevrEnvDepthView v;
    float u, w, z;
    gevrEnvDepthViewMake(IDQ, ORIGIN, IDQ, ORIGIN, TAN, &v);
    CHECK(gevrEnvDepthLookup(&v, 0.0f, 0.0f, &u, &w) && NEAR(u, 0.5f, 1e-6f) && NEAR(w, 0.5f, 1e-6f));
    CHECK(gevrEnvDepthLookup(&v, -1.0f, 1.0f, &u, &w) && NEAR(u, 0.0f, 1e-6f) && NEAR(w, 1.0f, 1e-6f));
    CHECK(!gevrEnvDepthLookup(&v, 1.5f, 0.0f, &u, &w));   /* off the map */
    /* a real wall (or a person) 2 m ahead */
    z = gevrEnvDepthMetres(&v, 0.0f, 0.0f, depthSample(2.0f, 0.1f), 0.1f, 0.0f);
    CHECK(NEAR(z, 2.0f, 1e-4f));
    CHECK(gevrEnvDepthHides(z, 3.0f * UNITS, UNITS, GEVR_ENVDEPTH_MARGIN));    /* a guard 3 m away, behind it: cut */
    CHECK(!gevrEnvDepthHides(z, 1.5f * UNITS, UNITS, GEVR_ENVDEPTH_MARGIN));   /* 1.5 m away, in front: he stays */
    CHECK(!gevrEnvDepthHides(z, 2.0f * UNITS, UNITS, GEVR_ENVDEPTH_MARGIN));   /* against it (boots on the floor there): stays */
    CHECK(!gevrEnvDepthHides(z, 2.05f * UNITS, UNITS, GEVR_ENVDEPTH_MARGIN));  /* within the margin: stays */
    /* nothing measured there, or off the map: nothing hidden */
    CHECK(gevrEnvDepthMetres(&v, 0.0f, 0.0f, 1.0f, 0.1f, 0.0f) < 0.0f);
    CHECK(gevrEnvDepthMetres(&v, 2.0f, 0.0f, 0.5f, 0.1f, 0.0f) < 0.0f);
    CHECK(!gevrEnvDepthHides(-1.0f, 30.0f * UNITS, UNITS, GEVR_ENVDEPTH_MARGIN));
    /* a finite far plane reads the same distance */
    {
        const float n = 0.1f, f = 20.0f, d = 2.0f;
        const float ndc = (f + n - 2.0f * n * f / d) / (f - n);
        CHECK(NEAR(gevrEnvDepthMetres(&v, 0.0f, 0.0f, ndc * 0.5f + 0.5f, n, f), 2.0f, 1e-4f));
    }
    /* off-centre in the eye: the distance down -z, not along the ray */
    CHECK(NEAR(gevrEnvDepthMetres(&v, 0.5f, 0.0f, depthSample(2.0f, 0.1f), 0.1f, 0.0f), 2.0f, 1e-4f));
}

static void test_turned(void)
{
    /* the depth view turned 10 degrees to the left (about +y) of the eye, at the same spot, with a
     * narrower, off-centre field: a point 2.5 m ahead and to the side is found where it is */
    const float a = 10.0f * 3.14159265f / 180.0f;
    const float dq[4] = { 0.0f, sinf(a / 2), 0.0f, cosf(a / 2) };
    const float tan[4] = { -0.8f, 0.9f, -0.7f, 0.6f };
    const float p[3] = { 0.3f, 0.1f, -2.5f };   /* in the eye */
    GevrEnvDepthView v;
    float u, w, pd[3], z;
    int r;
    gevrEnvDepthViewMake(IDQ, ORIGIN, dq, ORIGIN, tan, &v);
    for (r = 0; r < 3; r++) pd[r] = v.rot[0 * 3 + r] * p[0] + v.rot[1 * 3 + r] * p[1] + v.rot[2 * 3 + r] * p[2];
    /* turned left, the depth view sees the point further to its right */
    CHECK(pd[0] / -pd[2] > p[0] / -p[2]);
    CHECK(gevrEnvDepthLookup(&v, p[0] / -p[2], p[1] / -p[2], &u, &w));
    CHECK(NEAR(u, (pd[0] / -pd[2] - tan[0]) / (tan[1] - tan[0]), 1e-5f));
    CHECK(NEAR(w, (pd[1] / -pd[2] - tan[2]) / (tan[3] - tan[2]), 1e-5f));
    z = gevrEnvDepthMetres(&v, p[0] / -p[2], p[1] / -p[2], depthSample(-pd[2], 0.1f), 0.1f, 0.0f);
    CHECK(NEAR(z, 2.5f, 1e-4f));
}

static void test_moved(void)
{
    /* the depth view 5 cm ahead of the eye (its own capture a moment before, the head since
     * stepped back): the same ray, the surface 5 cm nearer to it, the same depth to the eye */
    const float dp[3] = { 0.0f, 0.0f, -0.05f };
    GevrEnvDepthView v;
    float z;
    gevrEnvDepthViewMake(IDQ, ORIGIN, IDQ, dp, TAN, &v);
    CHECK(NEAR(v.trans[2], 0.05f, 1e-6f));
    z = gevrEnvDepthMetres(&v, 0.0f, 0.0f, depthSample(1.95f, 0.1f), 0.1f, 0.0f);
    CHECK(NEAR(z, 2.0f, 1e-4f));
}

int main(void)
{
    test_straight();
    test_turned();
    test_moved();
    if (s_failed) return 1;
    printf("envdepth_native: ok\n");
    return 0;
}
