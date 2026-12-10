/* port/src/gevr_house_pads.c padsJoinTry: group[] grows for every pad a chain puts in, joined
 * or not (review 2026-12-10, finding 2). gevrHousePadsBuild sized group[] for the pads before a
 * chain's and grew it only after a join; a chain that put a pad in on its way and then stopped
 * kept it, so the next try read group[] past its end and the next round's padsGroups wrote past
 * it. A house comes from a scan or from the host (NET_MSG_HOUSE): any shape of its floor must
 * fail cleanly. The static functions are reached by including the file. */
#include "../src/gevr_house_pads.c"

#include <stdio.h>

static int s_failed;
#define CHECK(cond) do { if (!(cond)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); s_failed++; } } while (0)

static void tri(GevrHouseTri *t, float ax, float az, float bx, float bz, float cx, float cz)
{
    const float p[3][2] = { { ax, az }, { bx, bz }, { cx, cz } };
    int k;
    memset(t, 0, sizeof(*t));
    for (k = 0; k < 3; k++) {
        t->p[k][0] = p[k][0];
        t->p[k][1] = 0.0f;
        t->p[k][2] = p[k][1];
        t->link[k] = t->xfloor[k] = t->xlink[k] = -1;
    }
    t->kind = GEVR_TRI_ROOM;
    t->opening = -1;
}

static void join(GevrHouseTri *t, int a, int ea, int b, int eb)
{
    t[a].link[ea] = b;
    t[b].link[eb] = a;
}

static GevrHousePad padIn(const GevrHouseTiles *t, int i)
{
    GevrHousePad pad;
    memset(&pad, 0, sizeof(pad));
    pad.x = (t->tris[i].p[0][0] + t->tris[i].p[1][0] + t->tris[i].p[2][0]) / 3.0f;
    pad.z = (t->tris[i].p[0][2] + t->tris[i].p[1][2] + t->tris[i].p[2][2]) / 3.0f;
    pad.tri = i;
    pad.opening = -1;
    return pad;
}

/*
 * Four triangles in a row, T0 - T1 - T2 - T3, one floor. T1 and T2 share a 10 cm edge and lean
 * away from each other: the straight line between their middles leaves T1 by a wall. The start
 * pad (T0) reaches T1's middle but not T2's, so a chain puts a pad in T1; from there T2's
 * middle is out of reach too, and the way stops (0). The target pad is in T3. Two tries, both
 * from the start pad: each puts a pad in, and group[] has an entry for every pad after each.
 */
static void chainStops(void)
{
    GevrHouseTiles floor;
    GevrHousePads p;
    PadsEdges all = { NULL, 0, 0 };
    const int near[2] = { 0, 0 };
    int cap = 2, *group = (int *)calloc(2, sizeof(int)), groupN = 2, r;
    group[0] = 0;
    group[1] = 1;
    memset(&floor, 0, sizeof(floor));
    floor.count = floor.capacity = 4;
    floor.tris = (GevrHouseTri *)calloc(4, sizeof(GevrHouseTri));
    tri(&floor.tris[0], 0.0f, 0.0f, -1.0f, 5.0f, -3.0f, 1.0f);   /* T0: P -> C shared with T1 */
    tri(&floor.tris[1], 0.0f, 0.0f, 0.0f, 0.1f, -1.0f, 5.0f);    /* T1: P Q C */
    tri(&floor.tris[2], 0.0f, 0.1f, 0.0f, 0.0f, 3.0f, -5.0f);    /* T2: Q P D */
    tri(&floor.tris[3], 3.0f, -5.0f, 0.0f, 0.0f, 2.0f, -6.0f);   /* T3: D P E */
    join(floor.tris, 0, 0, 1, 2);   /* P -> C / C -> P */
    join(floor.tris, 1, 0, 2, 0);   /* P -> Q / Q -> P */
    join(floor.tris, 2, 1, 3, 0);   /* P -> D / D -> P */
    memset(&p, 0, sizeof(p));
    p.pads = (GevrHousePad *)calloc((size_t)cap, sizeof(GevrHousePad));
    p.pads[p.count++] = padIn(&floor, 0);
    p.pads[p.count++] = padIn(&floor, 3);
    /* the geometry is as described: T1's middle in reach of the start, T2's not, from either */
    {
        GevrHousePad m1 = padsAtTri(&floor, 0, 1), m2 = padsAtTri(&floor, 0, 2);
        CHECK(padsCrossLine(&floor, 1, &p.pads[0], &m1, PADS_CHAIN_BODY));
        CHECK(!padsCrossLine(&floor, 1, &p.pads[0], &m2, PADS_CHAIN_BODY));
        CHECK(!padsCrossLine(&floor, 1, &m1, &m2, PADS_CHAIN_BODY));
    }
    r = padsJoinTry(&p, &cap, &floor, 1, near, 2, &group, &groupN, 0, 1, &all);
    CHECK(r == 0);
    CHECK(p.count == 4);   /* a pad in T1 from each try */
    /* group[] covers every pad, the chains' in the start's group */
    CHECK(groupN == p.count);
    if (groupN != p.count) {
        fprintf(stderr, "  %d pads, group[] has %d\n", p.count, groupN);
    } else {
        CHECK(group[2] == 0 && group[3] == 0);
        /* and the next round's padsGroups writes it whole */
        padsGroups(&p, &all, group);
        CHECK(group[2] == group[0] && group[3] == group[0] && group[1] != group[0]);
    }
    free(group);
    free(all.e);
    gevrHousePadsFree(&p);
    gevrHouseTilesFree(&floor);
}

/* the first two with the target in T1: joined straight, one link, no pad added */
static void chainJoins(void)
{
    GevrHouseTiles floor;
    GevrHousePads p;
    PadsEdges all = { NULL, 0, 0 };
    int cap = 2, group[2] = { 0, 1 };
    memset(&floor, 0, sizeof(floor));
    floor.count = floor.capacity = 2;
    floor.tris = (GevrHouseTri *)calloc(2, sizeof(GevrHouseTri));
    tri(&floor.tris[0], 0.0f, 0.0f, -1.0f, 5.0f, -3.0f, 1.0f);
    tri(&floor.tris[1], 0.0f, 0.0f, 0.0f, 0.1f, -1.0f, 5.0f);
    join(floor.tris, 0, 0, 1, 2);
    memset(&p, 0, sizeof(p));
    p.pads = (GevrHousePad *)calloc((size_t)cap, sizeof(GevrHousePad));
    p.pads[p.count++] = padIn(&floor, 0);
    p.pads[p.count++] = padIn(&floor, 1);
    CHECK(padsChain(&p, &cap, &floor, 1, 0, group, 1, &all) == 1);
    CHECK(p.count == 2 && all.count == 1 && all.e[0][0] == 0 && all.e[0][1] == 1);
    free(all.e);
    gevrHousePadsFree(&p);
    gevrHouseTilesFree(&floor);
}

int main(void)
{
    chainStops();
    chainJoins();
    if (s_failed) {
        fprintf(stderr, "house_pads_chain_native: %d failed\n", s_failed);
        return 1;
    }
    printf("house_pads_chain_native: group[] has every pad a way along the tiles puts in\n");
    return 0;
}
