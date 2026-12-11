/* port/src/gevr_house_cut.c: a piece of the level's floor never takes more than CUT_MAXV points
 * (review 2026-12-10, finding 4). A level tile beside the cut gets the cut's grid points in
 * the edges it shares (cutGrow): an edge that filled the piece let the next edge's own point
 * be written past it. And a half of a piece past CUT_MAXV points (polyHalf) read past them
 * and could lose its "too many". The house comes from a scan or from the host (NET_MSG_HOUSE):
 * any house over any level must fail cleanly (the level's floor is then not cut, logged by
 * gevr_house_level.c). The static functions are reached by including the file. */
#include "../src/gevr_house_cut.c"

#include <stdio.h>

static int s_failed;
#define CHECK(cond) do { if (!(cond)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); s_failed++; } } while (0)

static CutPt pt(int x, int y, int z)
{
    CutPt p;
    p.x = x; p.y = y; p.z = z;
    return p;
}

/* a 4-point tile whose first edge, shared with a cut tile, crosses `lines` - 1 grid lines */
static int grow(int lines, CutPoly *grown)
{
    static uint8_t blocked[256];
    CutSrc src[2];
    CutGrid g;
    memset(src, 0, sizeof(src));
    memset(&g, 0, sizeof(g));
    g.x0 = 0; g.z0 = 0; g.cell = 1; g.nx = 200; g.nz = 1; g.blocked = blocked;
    src[0].n = 4;
    src[0].p[0] = pt(0, 0, 0);
    src[0].p[1] = pt(lines, 0, 0);
    src[0].p[2] = pt(lines, 0, -10);
    src[0].p[3] = pt(0, 0, -10);
    src[0].target[0] = 1;
    src[0].target[1] = src[0].target[2] = src[0].target[3] = -1;
    src[1].affected = 1;
    memset(grown, 0, sizeof(*grown));
    return cutGrow(src, 0, &g, grown);
}

static void growCapacity(void)
{
    CutPoly grown;
    /* ten lines crossed: in, 4 + 9 points */
    CHECK(grow(10, &grown) == 1);
    CHECK(grown.n == 13);
    /* the first edge fills the piece (its point and 63 crossings): the next point does not fit */
    CHECK(grow(64, &grown) == -1);
    CHECK(grown.n <= CUT_MAXV);
    /* the most that fits: its point, 60 crossings and the other three points */
    CHECK(grow(61, &grown) == 1);
    CHECK(grown.n == CUT_MAXV);
}

/* the half of a 64-point piece below x = v where one point is past it: 63 kept and the two
 * crossings, 65 points: too many, and said so */
static void halfCapacity(void)
{
    CutSrc s;
    CutPoly in, out;
    int k;
    memset(&s, 0, sizeof(s));
    s.n = 2;
    s.p[0] = pt(0, 0, 0);
    s.p[1] = pt(300000, 0, 0);
    memset(&in, 0, sizeof(in));
    in.n = CUT_MAXV;
    for (k = 0; k < CUT_MAXV; k++) {
        /* round a circle through (0, 0) whose farthest point (k = 32) is (200000, 0) */
        const double a = 6.283185307179586 * (double)k / (double)CUT_MAXV;
        in.p[k] = pt((int)lround(100000.0 - 100000.0 * cos(a)), 0, (int)lround(100000.0 * sin(a)));
        in.on[k] = ON_EDGE;
        in.orig[k] = 0;
    }
    /* the two edges the line crosses lie on grid lines: crossed where they are (not on the
     * source's edge 0, where both crossings would be one point) */
    in.on[31] = in.on[32] = ON_LINE;
    CHECK(in.p[0].x == 0 && in.p[0].z == 0 && in.p[32].x == 200000);
    polyHalf(&s, &in, 0, 199800, -1, &out);
    CHECK(out.n > CUT_MAXV);
    if (out.n <= CUT_MAXV) fprintf(stderr, "  65 points came back as %d\n", out.n);
    /* past CUT_MAXV a point more changes nothing: no point past the array read as the last
     * one, nothing written past it */
    {
        CutPoly before;
        out.n = CUT_MAXV + 1;
        out.orig[0] = 7;
        before = out;
        polyAdd(&out, pt(0, 0, 0), ON_LINE, 3);
        CHECK(memcmp(&before, &out, sizeof(out)) == 0);
    }
}

int main(void)
{
    growCapacity();
    halfCapacity();
    if (s_failed) {
        fprintf(stderr, "house_cut_bounds_native: %d failed\n", s_failed);
        return 1;
    }
    printf("house_cut_bounds_native: a piece of the level's floor too big is refused\n");
    return 0;
}
