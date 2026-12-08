/* port/src/gevr_house_pads.c: guards' pads and waypoint links in the scanned home
 * (docs/house-mixed-reality.md) */
#include "gevr_house_pads.h"
#include "gevr_house_nav.h"
#include "gevr_house_stairs.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int s_failed;
#define CHECK(cond) do { if (!(cond)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); s_failed++; } } while (0)

#include "house_fixture.inc.h"
#include "house_stair_mesh.inc.h"

typedef struct Built {
    GevrHouse h;
    GevrHouseTiles floors[GEVR_HOUSE_MAX_ROOMS];
    float levels[GEVR_HOUSE_MAX_ROOMS];
    int nf;
    GevrHousePads p;
} Built;

static int make(Built *b)
{
    int l;
    b->nf = gevrHouseFloorLevels(&b->h, b->levels, GEVR_HOUSE_MAX_ROOMS);
    for (l = 0; l < b->nf; l++) if (gevrHouseTilesBuild(&b->floors[l], &b->h, b->levels[l]) != 0) return -1;
    gevrHouseTilesCrossLink(b->floors, b->nf);
    return gevrHousePadsBuild(&b->p, &b->h, b->floors, b->levels, b->nf);
}

static void unmake(Built *b)
{
    int l;
    gevrHousePadsFree(&b->p);
    for (l = 0; l < b->nf; l++) gevrHouseTilesFree(&b->floors[l]);
    gevrHouseFree(&b->h);
}

/* the pads reachable from one over links: their component number in comp[] */
static int components(const GevrHousePads *p, int *comp)
{
    int *stack = (int *)malloc(sizeof(int) * (size_t)(p->count + 1)), n = 0, i;
    for (i = 0; i < p->count; i++) comp[i] = -1;
    for (i = 0; i < p->count; i++) {
        int top = 0;
        if (comp[i] >= 0) continue;
        comp[i] = n;
        stack[top++] = i;
        while (top) {
            const int c = stack[--top];
            int k;
            for (k = 0; k < p->pads[c].count; k++) {
                const int m = p->links[p->pads[c].first + k];
                if (comp[m] < 0) { comp[m] = n; stack[top++] = m; }
            }
        }
        n++;
    }
    free(stack);
    return n;
}

/* the class of rules every house's pads keep */
static void checkPads(const Built *b)
{
    const GevrHousePads *p = &b->p;
    int i, k;
    for (i = 0; i < p->count; i++) {
        const GevrHousePad *a = &p->pads[i];
        const GevrHouseTiles *t = &b->floors[a->floor];
        int box;
        CHECK(a->tri >= 0 && a->tri < t->count);
        CHECK(gevrHouseTileAt(t, a->x, a->z) >= 0);
        CHECK(fabsf(a->y - gevrHouseTileY(t, a->tri, a->x, a->z)) < 1e-3f);   /* on its triangle (a stair's too) */
        CHECK(b->h.stairCount > 0 || fabsf(a->y - b->levels[a->floor]) < 0.5f);
        CHECK(a->room == t->tris[a->tri].room);
        CHECK((a->kind == GEVR_PAD_FLOOR) == (a->opening < 0));
        /* never in furniture a guard can't stand in */
        for (box = 0; box < b->h.boxCount; box++) {
            const GevrHouseBox *x = &b->h.boxes[box];
            const float c = cosf(x->yaw), s = sinf(x->yaw), dx = a->x - x->cx, dz = a->z - x->cz;
            const float lx = dx * c + dz * s, lz = -dx * s + dz * c;
            if (x->y1 <= a->y + 0.25f || x->y0 >= a->y + 1.6f) continue;   /* a rug, a shelf up the wall */
            CHECK(!(fabsf(lx) <= x->hx && fabsf(lz) <= x->hz));
        }
        for (k = 0; k < a->count; k++) {
            const int m = p->links[a->first + k];
            CHECK(m >= 0 && m < p->count && m != i);
            CHECK(gevrHousePadsLinked(p, m, i));                         /* both ways */
            CHECK(p->pads[m].floor == a->floor || b->h.stairCount > 0);  /* up or down a stair */
        }
    }
}

static void checkJoined(const Built *b, const int *comp, const char *what);

/* the shortest link between two floors (a link across a stair's top is a cell long; a narrow
 * or winding stair has no other, owner 2026-12-07): its length, or 99 */
static float shortestCross(const Built *b)
{
    float best = 99.0f;
    int i, k;
    for (i = 0; i < b->p.count; i++)
        for (k = 0; k < b->p.pads[i].count; k++) {
            const GevrHousePad *a = &b->p.pads[i], *o = &b->p.pads[b->p.links[a->first + k]];
            const float d = sqrtf((o->x - a->x) * (o->x - a->x) + (o->z - a->z) * (o->z - a->z));
            if (o->floor != a->floor && d < best) best = d;
        }
    return best;
}

static void test_ground_floor(void)
{
    Built b;
    int *comp, i, k, door = -1, entrance = -1, living = -1, kitchen = -1, upstairs = 0;
    build(&b.h, 1);
    CHECK(make(&b) == 0);
    checkPads(&b);
    for (i = 0; i < b.p.count; i++) {
        const GevrHousePad *a = &b.p.pads[i];
        if (a->kind == GEVR_PAD_DOOR) { CHECK(door < 0); door = i; }
        if (a->kind == GEVR_PAD_ENTRANCE) { CHECK(entrance < 0); entrance = i; CHECK(a->opening == 3); }
        if (a->kind == GEVR_PAD_FLOOR && a->room == 0 && living < 0) living = i;
        if (a->kind == GEVR_PAD_FLOOR && a->room == 1 && kitchen < 0) kitchen = i;
        if (a->room == 2) upstairs++;
        CHECK(!(a->x > 5.0f && a->x < 8.0f && a->z > 4.0f));                /* nothing out of the window */
    }
    CHECK(door >= 0 && entrance >= 0 && living >= 0 && kitchen >= 0 && upstairs > 0);
    CHECK(b.p.pads[door].x > 4.9f && b.p.pads[door].x < 5.2f && b.p.pads[door].z > 1.5f && b.p.pads[door].z < 2.4f);
    printf("  fixture: %d pads, %d links\n", b.p.count, b.p.linkCount / 2);

    /* the ground floor is one walk; the bedroom upstairs is its own */
    comp = (int *)malloc(sizeof(int) * (size_t)b.p.count);
    components(&b.p, comp);
    checkJoined(&b, comp, "fixture");
    CHECK(comp[living] == comp[kitchen] && comp[living] == comp[entrance] && comp[door] == comp[living]);
    for (i = 0; i < b.p.count; i++) if (b.p.pads[i].room == 2) CHECK(comp[i] != comp[living]);

    /* no link through the wall but at the door, none over the couch */
    for (i = 0; i < b.p.count; i++)
        for (k = 0; k < b.p.pads[i].count; k++) {
            const GevrHousePad *a = &b.p.pads[i], *c = &b.p.pads[b.p.links[a->first + k]];
            if (a->y > 1.0f) continue;                                   /* the bedroom, over the living room */
            if ((a->x - 5.06f) * (c->x - 5.06f) < 0.0f) {
                const float z = a->z + (c->z - a->z) * (5.06f - a->x) / (c->x - a->x);
                CHECK(z > 1.5f + 0.1f && z < 2.4f - 0.1f);
            }
            {
                int s;
                for (s = 0; s <= 20; s++) {
                    const float x = a->x + (c->x - a->x) * (float)s / 20.0f, z = a->z + (c->z - a->z) * (float)s / 20.0f;
                    CHECK(!(fabsf(x - 1.5f) < 1.0f && fabsf(z - 3.4f) < 0.45f));
                }
            }
        }
    free(comp);
    unmake(&b);
}

static void test_no_door(void)
{
    Built b;
    int *comp, i, j;
    build(&b.h, 0);
    CHECK(make(&b) == 0);
    checkPads(&b);
    comp = (int *)malloc(sizeof(int) * (size_t)b.p.count);
    components(&b.p, comp);
    for (i = 0; i < b.p.count; i++)
        for (j = 0; j < b.p.count; j++)
            if (b.p.pads[i].room == 0 && b.p.pads[j].room == 1) CHECK(comp[i] != comp[j]);
    free(comp);
    unmake(&b);
}

/* furniture across a door: no entrance there */
static void test_blocked_door(void)
{
    Built b;
    int i;
    build(&b.h, 1);
    gevrHouseAddBox(&b.h, 0, "OTHER", 1.45f, 0.1f, 0.0f, 0.6f, 0.3f, 0.0f, 1.0f);
    CHECK(make(&b) == 0);
    checkPads(&b);
    for (i = 0; i < b.p.count; i++) CHECK(b.p.pads[i].kind != GEVR_PAD_ENTRANCE);
    unmake(&b);
}

/* a long table leaves a squeeze along the wall too tight for a pad of its own: pads go
 * along it, and the two ends of the room join */
static void test_squeeze(void)
{
    static const float hall[] = { 0, 0, 7, 0, 7, 2.2f, 0, 2.2f };
    Built b;
    int *comp, i, left = -1, right = -1;
    gevrHouseInit(&b.h);
    gevrHouseAddRoom(&b.h, 0.0f, 2.5f, hall, 4);
    gevrHouseAddBox(&b.h, 0, "TABLE", 3.5f, 1.4f, 0.0f, 2.5f, 0.8f, 0.0f, 0.75f);   /* x 1..6, z 0.6..2.2 */
    CHECK(make(&b) == 0);
    checkPads(&b);
    comp = (int *)malloc(sizeof(int) * (size_t)b.p.count);
    components(&b.p, comp);
    checkJoined(&b, comp, "squeeze");
    for (i = 0; i < b.p.count; i++) {
        if (b.p.pads[i].x < 0.9f) left = i;
        if (b.p.pads[i].x > 6.1f) right = i;
    }
    CHECK(left >= 0 && right >= 0 && comp[left] == comp[right]);
    free(comp);
    unmake(&b);
}

/* the test house's stair (house_stair_mesh.inc.h): the bedroom's pads join the ground floor's
 * up the treads, pads stand on the treads at their heights, none in the stairwell's hole.
 * clipY: the mesh's treads no higher (the scan's gap under the bedroom's floor, owner
 * 2026-12-07: the top steps missing, the stair still found and still joining both floors). */
static void test_stairs(float clipY)
{
    Built b;
    int *comp, i, k, living = -1, bedroom = -1, onStair = 0, cross = 0;
    build(&b.h, 1);
    CHECK(addStairMeshClipped(&b.h, clipY) == 0);
    CHECK(gevrHouseFindStairs(&b.h) == 1);
    if (b.h.stairCount == 1) {
        /* the walk climbs a step at a time from the living room's floor to the bedroom's */
        const GevrHouseStair *st = &b.h.stairs[0];
        float top = -1.0f, bottom = 9.0f;
        int c;
        for (c = 0; c < st->nx * st->nz; c++) {
            const float y = st->y[c];
            const int ci = c % st->nx, cj = c / st->nx;
            if (y != y) continue;
            if (y > top) top = y;
            if (y < bottom) bottom = y;
            if (ci + 1 < st->nx && st->y[c + 1] == st->y[c + 1]) CHECK(fabsf(st->y[c + 1] - y) <= 1.6f * GEVR_HOUSE_STAIR_STEP);
            if (cj + 1 < st->nz && st->y[c + st->nx] == st->y[c + st->nx]) CHECK(fabsf(st->y[c + st->nx] - y) <= 1.6f * GEVR_HOUSE_STAIR_STEP);
        }
        printf("  stairs (treads to %.1f m): the walk from %.2f to %.2f m\n", clipY, bottom, top);
        CHECK(top > 2.8f - GEVR_HOUSE_STAIR_STEP && top < 2.8f + 0.05f);
        CHECK(bottom <= GEVR_HOUSE_STAIR_JOIN);   /* the first tread joins the floor (gevr_house_tiles.c) */
        /* the bottom tread is the stair's, not the floor's under it: the walk starts a step up */
        CHECK(bottom <= GEVR_HOUSE_STAIR_STEP);
        /* the bedroom has a hole over the stairwell (z 0.7..3.3) and keeps its floor over the
         * stair's foot (the bottom tread under it, z 3.3..3.5) */
        CHECK(gevrHouseStairLeaves(&b.h, 2.8f, 4.0f, 2.0f) == 1);
        CHECK(gevrHouseStairLeaves(&b.h, 2.8f, 4.0f, 3.1f) == 1);
        CHECK(gevrHouseStairLeaves(&b.h, 2.8f, 4.0f, 3.45f) == 0);
    }
    CHECK(make(&b) == 0);
    checkPads(&b);
    comp = (int *)malloc(sizeof(int) * (size_t)b.p.count);
    components(&b.p, comp);
    checkJoined(&b, comp, "stairs");
    for (i = 0; i < b.p.count; i++) {
        const GevrHousePad *a = &b.p.pads[i];
        if (a->room == 0 && a->kind == GEVR_PAD_FLOOR && a->y < 0.01f && living < 0) living = i;
        if (a->room == 2 && bedroom < 0) bedroom = i;
        if (a->y > 0.3f && a->y < 2.5f) {
            onStair++;
            CHECK(a->x > 3.4f && a->x < 4.6f && a->z > 0.6f && a->z < 3.4f);
        }
        /* upstairs, nothing over the stairwell below the top step */
        if (a->room == 2) CHECK(!(a->x > 3.5f && a->x < 4.5f && a->z > 1.2f && a->z < 3.3f));
        for (k = 0; k < a->count; k++) cross += b.p.pads[b.p.links[a->first + k]].floor != a->floor;
    }
    printf("  stairs: %d pads, %d on the stair, %d links between the floors (the shortest %.2f m)\n", b.p.count, onStair,
           cross / 2, shortestCross(&b));
    CHECK(living >= 0 && bedroom >= 0 && onStair >= 1 && cross >= 2);
    CHECK(shortestCross(&b) <= 2.0f * GEVR_HOUSE_STAIR_CELL);   /* pads on both sides of the top */
    CHECK(comp[living] == comp[bedroom]);
    free(comp);
    unmake(&b);
}

/* A stair under the floor above (the owner's stair to the first floor, 2026-12-07): the scan has that
 * floor's top over the flight, and the room above covers only part of it (here the bedroom
 * stops at x 4.0, the flight is x 3.5..4.5). Over the rest, the floor's surface at the upper
 * height lies in a lower room only and once passed for a landing: mixed into the stair's
 * cells, it broke the walk. The treads win, the walk climbs evenly, and the floors join. */
static void test_stair_under_floor(void)
{
    Built b;
    const GevrHouseStair *st;
    int *comp, i, k, c, living = -1, bedroom = -1, cross = 0;
    build(&b.h, 1);
    b.h.rooms[2].poly[1][0] = 4.0f;   /* the bedroom: x 0..4 */
    b.h.rooms[2].poly[2][0] = 4.0f;
    CHECK(addStairMesh(&b.h) == 0);
    {
        /* the bedroom's floor over the flight, its top face as the scan has it */
        static float v[12];
        static const unsigned idx[6] = { 0, 1, 2, 0, 2, 3 };
        const float c4[4][2] = { { 3.5f, 0.9f }, { 3.5f, 3.3f }, { 4.5f, 3.3f }, { 4.5f, 0.9f } };
        float *all;
        unsigned *ai;
        const int nv = b.h.meshVertCount, ni = b.h.meshIdxCount;
        for (k = 0; k < 4; k++) { v[3 * k] = c4[k][0]; v[3 * k + 1] = 2.8f; v[3 * k + 2] = c4[k][1]; }
        all = (float *)malloc(sizeof(float) * 3 * (size_t)(nv + 4));
        ai = (unsigned *)malloc(sizeof(unsigned) * (size_t)(ni + 6));
        memcpy(all, b.h.meshVerts, sizeof(float) * 3 * (size_t)nv);
        memcpy(all + 3 * nv, v, sizeof(v));
        memcpy(ai, b.h.meshIdx, sizeof(unsigned) * (size_t)ni);
        for (k = 0; k < 6; k++) ai[ni + k] = (unsigned)nv + idx[k];
        CHECK(gevrHouseAddMesh(&b.h, all, nv + 4, ai, ni + 6) == 0);
        free(all);
        free(ai);
    }
    CHECK(gevrHouseFindStairs(&b.h) == 1);
    if (b.h.stairCount != 1) { gevrHouseFree(&b.h); return; }
    st = &b.h.stairs[0];
    /* over the flight's middle, every cell a tread's height, none the floor above's */
    for (c = 0; c < st->nx * st->nz; c++) {
        const float x = st->x0 + ((float)(c % st->nx) + 0.5f) * GEVR_HOUSE_STAIR_CELL;
        const float z = st->z0 + ((float)(c / st->nx) + 0.5f) * GEVR_HOUSE_STAIR_CELL;
        const float tread = 0.2f * floorf((3.5f - z) / 0.2f);   /* the tread over (x, z) */
        if (st->y[c] != st->y[c] || x < 3.6f || x > 4.4f || z < 1.2f || z > 3.1f) continue;
        CHECK(fabsf(st->y[c] - tread) < 0.3f);
    }
    CHECK(make(&b) == 0);
    checkPads(&b);
    comp = (int *)malloc(sizeof(int) * (size_t)b.p.count);
    components(&b.p, comp);
    for (i = 0; i < b.p.count; i++) {
        const GevrHousePad *a = &b.p.pads[i];
        if (a->room == 0 && a->kind == GEVR_PAD_FLOOR && a->y < 0.01f && living < 0) living = i;
        if (a->room == 2 && bedroom < 0) bedroom = i;
        for (k = 0; k < a->count; k++) cross += b.p.pads[b.p.links[a->first + k]].floor != a->floor;
    }
    printf("  stair under the floor: %d pads, %d links between the floors (the shortest %.2f m)\n", b.p.count, cross / 2,
           shortestCross(&b));
    CHECK(living >= 0 && bedroom >= 0 && cross >= 2);
    CHECK(shortestCross(&b) <= 2.0f * GEVR_HOUSE_STAIR_CELL);
    CHECK(living >= 0 && bedroom >= 0 && comp[living] == comp[bedroom]);
    free(comp);
    unmake(&b);
}

/* every two pads the walkable grid joins, the links join */
static void checkJoined(const Built *b, const int *comp, const char *what)
{
    int f, i, j;
    for (f = 0; f < b->nf; f++) {
        GevrNavGrid g;
        int *dist;
        if (gevrNavBuild(&g, &b->h, b->levels[f], 0.25f) != 0) continue;
        dist = (int *)malloc(sizeof(int) * (size_t)(g.nx * g.nz));
        for (i = 0; i < b->p.count; i++) {
            const int ci = gevrNavCellAt(&g, b->p.pads[i].x, b->p.pads[i].z);
            if (b->p.pads[i].floor != f || ci < 0 || !gevrNavWalkable(&g, ci)) continue;
            gevrNavReach(&g, ci, dist);
            for (j = 0; j < b->p.count; j++) {
                const int cj = gevrNavCellAt(&g, b->p.pads[j].x, b->p.pads[j].z);
                if (j == i || b->p.pads[j].floor != f || cj < 0 || dist[cj] < 0 || comp[j] == comp[i]) continue;
                fprintf(stderr, "  %s floor %.2f: pads %d (%.2f %.2f) and %d (%.2f %.2f) walkable between, not linked\n",
                        what, b->levels[f], i, b->p.pads[i].x, b->p.pads[i].z, j, b->p.pads[j].x, b->p.pads[j].z);
                s_failed++;
                break;
            }
        }
        free(dist);
        gevrNavFree(&g);
    }
}

/* The same house scanned at any angle to the play space (owner 2026-12-08: the stair to the first floor
 * joined the floors on one launch and not the next, the house turned another way each time):
 * squared as the game does (gevrHouseSquare), its stair is found and its floors' pads are one
 * walk at every angle, the top's scan gap or not */
static void test_stairs_turned(void)
{
    static const float turns[] = { 0.0f, 10.0f, 22.5f, 30.0f, 37.0f, 45.0f, 61.0f, 80.0f, 135.0f, 200.0f };
    int t, clip;
    for (clip = 0; clip < 2; clip++)
        for (t = 0; t < (int)(sizeof(turns) / sizeof(turns[0])); t++) {
            Built b;
            int *comp, nc, i, k, cross = 0;
            build(&b.h, 1);
            CHECK(addStairMeshClipped(&b.h, clip ? 2.5f : 99.0f) == 0);
            gevrHouseTurn(&b.h, turns[t]);   /* the scan, read at this angle */
            gevrHouseSquare(&b.h);
            CHECK(gevrHouseFindStairs(&b.h) == 1);
            CHECK(make(&b) == 0);
            comp = (int *)malloc(sizeof(int) * (size_t)(b.p.count + 1));
            nc = components(&b.p, comp);
            for (i = 0; i < b.p.count; i++)
                for (k = 0; k < b.p.pads[i].count; k++) cross += b.p.pads[b.p.links[b.p.pads[i].first + k]].floor != b.p.pads[i].floor;
            if (nc != 1 || cross == 0)
                fprintf(stderr, "  turned %.1f (treads to %s): %d pads, %d walks, %d links between the floors\n", turns[t],
                        clip ? "2.5 m" : "the top", b.p.count, nc, cross / 2);
            CHECK(nc == 1);
            CHECK(cross > 0);
            free(comp);
            unmake(&b);
        }
    printf("  stairs turned: one walk at every angle\n");
}

/* a real scan: whatever its floor joins, its pads join */
static void test_private_house(const char *path)
{
    Built b;
    int *comp, i, f, nc;
    gevrHouseInit(&b.h);
    if (gevrHouseLoad(&b.h, path) != 0) { fprintf(stderr, "FAIL could not read %s\n", path); s_failed++; return; }
    gevrHouseFindStairs(&b.h);   /* as the game does for a scan saved without its stairs */
    CHECK(make(&b) == 0);
    checkPads(&b);
    comp = (int *)malloc(sizeof(int) * (size_t)b.p.count);
    nc = components(&b.p, comp);
    checkJoined(&b, comp, "owner");
    for (f = 0; f < b.nf; f++) {
        int pads = 0, doors = 0, entrances = 0;
        for (i = 0; i < b.p.count; i++) {
            if (b.p.pads[i].floor != f) continue;
            pads++;
            doors += b.p.pads[i].kind == GEVR_PAD_DOOR;
            entrances += b.p.pads[i].kind == GEVR_PAD_ENTRANCE;
        }
        printf("  floor %.2f m: %d pads (%d doorway, %d entrance)\n", b.levels[f], pads, doors, entrances);
    }
    {
        int cross = 0, k;
        for (i = 0; i < b.p.count; i++)
            for (k = 0; k < b.p.pads[i].count; k++) cross += b.p.pads[b.p.links[b.p.pads[i].first + k]].floor != b.p.pads[i].floor;
        printf("  %d pads, %d links (%d between floors, %d stairs), %d separate walks\n", b.p.count, b.p.linkCount / 2,
               cross / 2, b.h.stairCount, nc);
        CHECK(b.h.stairCount == 0 || cross > 0);
    }
    free(comp);
    unmake(&b);
}

/* the scan read at every angle to the play space (the house turns another way each launch) and
 * squared as the game does: a stair it has joins its floors, the floors' pads one walk */
static void test_private_house_turned(const char *path)
{
    int t, bad = 0, stairs = 0, turns = 0;
    for (t = 0; t < 360; t += 15) {
        Built b;
        int *comp, i, s, k, cross = 0, apart = 0;
        gevrHouseInit(&b.h);
        if (gevrHouseLoad(&b.h, path) != 0) { s_failed++; return; }
        gevrHouseTurn(&b.h, (float)t + 7.0f);   /* (drops any stairs saved with it) */
        gevrHouseSquare(&b.h);
        gevrHouseFindStairs(&b.h);
        if (make(&b) != 0) { s_failed++; gevrHouseFree(&b.h); continue; }
        comp = (int *)malloc(sizeof(int) * (size_t)(b.p.count + 1));
        components(&b.p, comp);
        for (i = 0; i < b.p.count; i++)
            for (k = 0; k < b.p.pads[i].count; k++) cross += b.p.pads[b.p.links[b.p.pads[i].first + k]].floor != b.p.pads[i].floor;
        for (s = 0; s < b.h.stairCount; s++) {
            int first = -1;
            for (i = 0; i < b.p.count; i++) {
                const float y = b.levels[b.p.pads[i].floor];
                if (fabsf(y - b.h.stairs[s].lo) > 0.3f && fabsf(y - b.h.stairs[s].hi) > 0.3f) continue;
                if (first < 0) first = comp[i];
                apart += comp[i] != first;
            }
        }
        turns++;
        stairs += b.h.stairCount > 0;
        if (b.h.stairCount > 0 && (cross == 0 || apart)) {
            fprintf(stderr, "  turned %d: %d stairs, %d links between the floors, %d pads apart\n", t + 7, b.h.stairCount, cross / 2, apart);
            bad++;
        }
        free(comp);
        unmake(&b);
    }
    CHECK(bad == 0);
    CHECK(stairs == 0 || stairs == turns);   /* its stair found at every angle, or at none */
    printf("  owner turned: a stair at %d of %d angles, the floors apart at %d\n", stairs, turns, bad);
}

int main(int argc, char **argv)
{
    test_ground_floor();
    test_no_door();
    test_blocked_door();
    test_squeeze();
    test_stairs(99.0f);
    test_stairs(2.5f);
    test_stair_under_floor();
    test_stairs_turned();
    if (argc > 1) test_private_house(argv[1]);
    if (argc > 1) test_private_house_turned(argv[1]);
    if (s_failed) {
        fprintf(stderr, "house pads: %d checks failed\n", s_failed);
        return 1;
    }
    printf("house pads: all checks passed\n");
    return 0;
}
