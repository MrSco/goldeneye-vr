/* port/src/gevr_house.c: the scanned home's model and its text form (docs/house-mixed-reality.md) */
#include "gevr_house.h"
#include "gevr_house_eye.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int s_failed;
#define CHECK(cond) do { if (!(cond)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); s_failed++; } } while (0)
#define NEAR(a, b) (fabsf((float)(a) - (float)(b)) < 0.002f)

/* Two rooms on the ground floor joined by a door, a bedroom 3 m up, furniture, a window. */
static void build(GevrHouse *h)
{
    static const float living[] = { 0, 0, 5, 0, 5, 4, 0, 4 };              /* 5 x 4 m */
    static const float kitchen[] = { 5, 0, 8, 0, 8, 4, 5, 4 };             /* 3 x 4 m, beside it */
    static const float bedroom[] = { 0, 0, 4, 0, 4, 4, 0, 4 };             /* over the living room */
    gevrHouseInit(h);
    CHECK(gevrHouseAddRoom(h, 0.0f, 2.5f, living, 4) == 0);
    CHECK(gevrHouseAddRoom(h, 0.02f, 2.5f, kitchen, 4) == 1);
    CHECK(gevrHouseAddRoom(h, 3.0f, 5.4f, bedroom, 4) == 2);
    CHECK(gevrHouseAddWall(h, 0, 0, 0, 5, 0, 0, 2.5f, 0) == 0);
    CHECK(gevrHouseAddWall(h, 0, 5, 0, 5, 4, 2.5f, 0, 0) == 1);            /* y given upside down */
    CHECK(gevrHouseAddWall(h, 1, 8, 0, 8, 4, 0, 2.5f, 1) == 2);
    CHECK(gevrHouseAddOpening(h, 0, GEVR_HOUSE_DOOR, 5, 1.5f, 5, 2.4f, 0, 2.0f) == 0);
    CHECK(gevrHouseAddOpening(h, 1, GEVR_HOUSE_WINDOW, 6, 4, 7.5f, 4, 0.9f, 2.1f) == 1);
    CHECK(gevrHouseAddBox(h, 0, "COUCH", 1.5f, 3.4f, 0.0f, 1.0f, 0.45f, 0.0f, 0.85f) == 0);
    CHECK(gevrHouseAddBox(h, 1, "kitchen table", 6.5f, 2.0f, 0.5f, 0.6f, 0.4f, 0.0f, 0.76f) == 1);
}

static void test_build_and_questions(void)
{
    GevrHouse h;
    float levels[8];
    build(&h);
    CHECK(h.roomCount == 3 && h.wallCount == 3 && h.openingCount == 2 && h.boxCount == 2);
    CHECK(h.walls[1].y0 == 0.0f && h.walls[1].y1 == 2.5f);
    CHECK(h.walls[2].invisible == 1);
    CHECK(strcmp(h.boxes[1].label, "kitchen_table") == 0);       /* one word in the text form */
    CHECK(NEAR(gevrHouseRoomArea(&h, 0), 20.0f));
    CHECK(NEAR(gevrHouseRoomArea(&h, 1), 12.0f));
    CHECK(gevrHouseUsable(&h));
    {
        /* rooms whose floors failed to load (no outline, or a sliver): no house */
        static const float sliver[] = { 0, 0, 4, 0, 4, 0.05f };
        GevrHouse bare;
        gevrHouseInit(&bare);
        CHECK(!gevrHouseUsable(&bare));
        CHECK(gevrHouseAddRoom(&bare, 0.0f, 2.5f, NULL, 0) == 0);
        CHECK(gevrHouseAddRoom(&bare, 0.0f, 2.5f, sliver, 3) == 1);
        CHECK(bare.roomCount == 2 && !gevrHouseUsable(&bare));
        gevrHouseFree(&bare);
    }
    /* standing in each room; the head (1.7 m up) is still in the room below the bedroom */
    CHECK(gevrHouseRoomAt(&h, 2.0f, 0.0f, 2.0f) == 0);
    CHECK(gevrHouseRoomAt(&h, 2.0f, 1.7f, 2.0f) == 0);
    CHECK(gevrHouseRoomAt(&h, 6.0f, 0.0f, 1.0f) == 1);
    CHECK(gevrHouseRoomAt(&h, 2.0f, 3.0f, 2.0f) == 2);
    CHECK(gevrHouseRoomAt(&h, 2.0f, 4.6f, 2.0f) == 2);
    CHECK(gevrHouseRoomAt(&h, 9.0f, 0.0f, 2.0f) == -1);          /* outside */
    CHECK(gevrHouseRoomAt(&h, 2.0f, -1.0f, 2.0f) == -1);         /* under every floor */
    /* the two ground-floor rooms (2 cm apart) are one floor */
    CHECK(gevrHouseFloorLevels(&h, levels, 8) == 2);
    CHECK(NEAR(levels[0], 0.01f) && NEAR(levels[1], 3.0f));
    gevrHouseFree(&h);
}

static void test_rejects(void)
{
    GevrHouse h;
    float many[(GEVR_HOUSE_MAX_POLY + 1) * 2] = { 0 };
    const float nanv = nanf("");
    int i;
    build(&h);
    CHECK(gevrHouseAddWall(&h, 5, 0, 0, 1, 1, 0, 2, 0) == -1);   /* no room 5 */
    CHECK(gevrHouseAddWall(&h, -1, 0, 0, 1, 1, 0, 2, 0) >= 0);   /* -1: no room known, kept */
    CHECK(gevrHouseAddWall(&h, 0, nanv, 0, 1, 1, 0, 2, 0) == -1);
    CHECK(gevrHouseAddOpening(&h, 0, 7, 0, 0, 1, 0, 0, 2) == -1);
    CHECK(gevrHouseAddBox(&h, 0, "X", 0, 0, 0, -1.0f, 1, 0, 1) == -1);
    CHECK(gevrHouseAddRoom(&h, 0, 2.5f, many, GEVR_HOUSE_MAX_POLY + 1) == -1);
    CHECK(gevrHouseAddRoom(&h, 1.0f, 0.5f, many, 3) >= 0);        /* a ceiling under the floor: 2.4 m */
    CHECK(NEAR(h.rooms[h.roomCount - 1].ceilY, 3.4f));
    while (h.roomCount < GEVR_HOUSE_MAX_ROOMS) gevrHouseAddRoom(&h, 0, 2.5f, many, 3);
    CHECK(gevrHouseAddRoom(&h, 0, 2.5f, many, 3) == -1);
    for (i = h.boxCount; i < GEVR_HOUSE_MAX_BOXES; i++) gevrHouseAddBox(&h, 0, "OTHER", 0, 0, 0, 1, 1, 0, 1);
    CHECK(gevrHouseAddBox(&h, 0, "OTHER", 0, 0, 0, 1, 1, 0, 1) == -1);
    gevrHouseFree(&h);
}

static void test_mesh(void)
{
    GevrHouse h;
    static const float a[] = { 0, 0, 0, 1, 0, 0, 0, 0, 1 };
    static const unsigned ai[] = { 0, 1, 2 };
    static const unsigned bad[] = { 0, 1, 3 };
    build(&h);
    CHECK(gevrHouseAddMesh(&h, a, 3, bad, 3) == -1);              /* index past the vertices */
    CHECK(h.meshVertCount == 0);
    CHECK(gevrHouseAddMesh(&h, a, 3, ai, 3) == 0);
    CHECK(gevrHouseAddMesh(&h, a, 3, ai, 3) == 0);                /* a second room's mesh appends */
    CHECK(h.meshVertCount == 6 && h.meshIdxCount == 6);
    CHECK(h.meshIdx[3] == 3 && h.meshIdx[5] == 5);                /* its indices moved past the first's */
    gevrHouseFree(&h);
    CHECK(h.meshVerts == NULL && h.meshVertCount == 0 && h.roomCount == 0);
}

static void same(const GevrHouse *a, const GevrHouse *b)
{
    int i, k;
    CHECK(a->roomCount == b->roomCount && a->wallCount == b->wallCount);
    CHECK(a->openingCount == b->openingCount && a->boxCount == b->boxCount);
    CHECK(a->meshVertCount == b->meshVertCount && a->meshIdxCount == b->meshIdxCount);
    for (i = 0; i < a->roomCount && i < b->roomCount; i++) {
        CHECK(NEAR(a->rooms[i].floorY, b->rooms[i].floorY) && NEAR(a->rooms[i].ceilY, b->rooms[i].ceilY));
        CHECK(a->rooms[i].polyCount == b->rooms[i].polyCount);
        for (k = 0; k < a->rooms[i].polyCount; k++)
            CHECK(NEAR(a->rooms[i].poly[k][0], b->rooms[i].poly[k][0]) && NEAR(a->rooms[i].poly[k][1], b->rooms[i].poly[k][1]));
    }
    for (i = 0; i < a->wallCount && i < b->wallCount; i++)
        CHECK(a->walls[i].room == b->walls[i].room && NEAR(a->walls[i].x1, b->walls[i].x1) && NEAR(a->walls[i].y1, b->walls[i].y1)
              && a->walls[i].invisible == b->walls[i].invisible);
    for (i = 0; i < a->openingCount && i < b->openingCount; i++)
        CHECK(a->openings[i].kind == b->openings[i].kind && NEAR(a->openings[i].z1, b->openings[i].z1));
    for (i = 0; i < a->boxCount && i < b->boxCount; i++)
        CHECK(!strcmp(a->boxes[i].label, b->boxes[i].label) && NEAR(a->boxes[i].yaw, b->boxes[i].yaw)
              && NEAR(a->boxes[i].y1, b->boxes[i].y1));
    for (i = 0; i < a->meshVertCount * 3 && i < b->meshVertCount * 3; i++) CHECK(NEAR(a->meshVerts[i], b->meshVerts[i]));
    for (i = 0; i < a->meshIdxCount && i < b->meshIdxCount; i++) CHECK(a->meshIdx[i] == b->meshIdx[i]);
}

static void test_text_roundtrip(const char *dir)
{
    GevrHouse h, back, copy;
    static const float a[] = { 0, 0, 0, 1, 0.5f, 0, 0, 0, 1, 2, 2, 2 };
    static const unsigned ai[] = { 0, 1, 2, 1, 3, 2 };
    char path[512];
    snprintf(path, sizeof(path), "%s/house.txt", dir);
    build(&h);
    CHECK(gevrHouseAddMesh(&h, a, 4, ai, 6) == 0);
    CHECK(gevrHouseSave(&h, path) == 0);
    gevrHouseInit(&back);
    CHECK(gevrHouseLoad(&back, path) == 0);
    same(&h, &back);
    gevrHouseInit(&copy);
    CHECK(gevrHouseCopy(&copy, &h) == 0);
    same(&h, &copy);
    CHECK(copy.meshVerts != h.meshVerts);   /* its own mesh */
    /* the live scan: a copy, the revision moves */
    {
        const unsigned rev = gevrHouseLiveRevision();
        gevrHouseSetLive(&h);
        CHECK(gevrHouseLiveRevision() == rev + 1);
        same(&h, gevrHouseLive());
    }
    gevrHouseFree(&h);
    gevrHouseFree(&back);
    gevrHouseFree(&copy);
}

/* bad files: each leaves the house empty */
static void test_bad_text(const char *dir)
{
    static const char *const bad[] = {
        "room 0 2.5 3 0 0 1 0 1 1\n",                                   /* no header */
        "gevr-house 99\n",                                              /* a future version */
        "gevr-house 1\nroom 0 2.5 4 0 0 1 0 1 1\n",                     /* 4 corners, 3 given */
        "gevr-house 1\nwall 3 0 0 1 1 0 2 0\n",                         /* no room 3 */
        "gevr-house 1\nopening -1 hatch 0 0 1 1 0 2\n",                 /* no such opening */
        "gevr-house 1\nbox -1 OTHER 0 0 0 1 nan 0 1\n",                 /* not a number */
        "gevr-house 1\nmesh 3 3\nv 0 0 0\nv 1 0 0\nt 0 1 2\n",          /* a vertex short */
        "gevr-house 1\nmesh 3 3\nv 0 0 0\nv 1 0 0\nv 0 0 1\nt 0 1 3\n", /* an index past them */
        "gevr-house 1\nv 0 0 0\n",                                      /* a vertex with no mesh */
    };
    char path[512];
    size_t i;
    snprintf(path, sizeof(path), "%s/bad.txt", dir);
    for (i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        GevrHouse h;
        FILE *f = fopen(path, "wb");
        fputs(bad[i], f);
        fclose(f);
        build(&h);
        if (gevrHouseLoad(&h, path) != -1) { fprintf(stderr, "bad file %d was read\n", (int)i); s_failed++; }
        CHECK(h.roomCount == 0 && h.wallCount == 0 && h.meshVerts == NULL);
    }
    /* comments, blank lines, CRLF and a later version's items are fine */
    {
        GevrHouse h;
        FILE *f = fopen(path, "wb");
        fputs("# a comment\r\ngevr-house 1\r\n\r\nroom 0 2.5 3 0 0 1 0 1 1\r\nstairs 0 1 2\r\n", f);
        fclose(f);
        gevrHouseInit(&h);
        CHECK(gevrHouseLoad(&h, path) == 0);
        CHECK(h.roomCount == 1 && h.rooms[0].polyCount == 3);
        gevrHouseFree(&h);
    }
}

static void test_describe(void)
{
    GevrHouse h;
    char line[256];
    build(&h);
    gevrHouseDescribe(&h, line, (int)sizeof(line));
    CHECK(strcmp(line, "3 rooms on 2 floors, 3 walls, 1 doors, 1 windows, 2 furniture, 0 mesh triangles") == 0);
    gevrHouseFree(&h);
}

/* A recentre moves the play space (the reference-space-change event, with the new origin's
 * pose in the old space). A point fixed in the room keeps its house metres, through two moves,
 * for a scan taken before them and one taken between them, and a fixed direction keeps its
 * heading: the house stays on the room (bondview2.c's head lock, gevr_house_setup.c). */
static void frameStep(const GevrHouseFrame *step, const float old[3], float now[3])
{
    gevrHouseFrameUnapply(step, old, now);   /* the same point in the moved space */
}

static void test_play_space_moves(void)
{
    GevrHouse h;
    const GevrHouseFrame first = *gevrHousePlayFrame();
    const GevrHouseFrame move1 = { 30.0f, 0.5f, 0.0f, -1.0f }, move2 = { -75.0f, -2.0f, 0.1f, 0.7f };
    const float lamp[3] = { 1.0f, 1.4f, -2.0f };         /* in the first play space, so the first scan */
    const float ahead[3] = { 0.0f, 0.0f, -1.0f };        /* a direction there: -Z */
    float p1[3], p2[3], got[3], second[3], d1[3], d2[3];
    GevrHouseFrame scan2, dir1 = move1, dir2 = move2;
    CHECK(NEAR(first.yaw, 0) && NEAR(first.x, 0) && NEAR(first.z, 0));

    /* the rotation's sense: +90 turns -Z toward -X, as OpenXR's yaw does */
    {
        const GevrHouseFrame quarter = { 90.0f, 0, 0, 0 };
        gevrHouseFrameApply(&quarter, ahead, got);
        CHECK(NEAR(got[0], -1) && NEAR(got[1], 0) && NEAR(got[2], 0));
    }

    gevrHousePlayToScan(&first, lamp, got);
    CHECK(NEAR(got[0], lamp[0]) && NEAR(got[1], lamp[1]) && NEAR(got[2], lamp[2]));

    gevrHousePlaySpaceMoved(move1.yaw, move1.x, move1.y, move1.z);
    frameStep(&move1, lamp, p1);
    CHECK(!NEAR(p1[0], lamp[0]) || !NEAR(p1[2], lamp[2]));
    gevrHousePlayToScan(&first, p1, got);
    CHECK(NEAR(got[0], lamp[0]) && NEAR(got[1], lamp[1]) && NEAR(got[2], lamp[2]));
    CHECK(NEAR(gevrHousePlayToScanYaw(&first), 30.0f));

    /* a scan read now holds the lamp where this play space has it */
    build(&h);
    gevrHouseSetLive(&h);
    scan2 = *gevrHouseLiveFrame();
    CHECK(NEAR(scan2.yaw, 30.0f));
    second[0] = p1[0]; second[1] = p1[1]; second[2] = p1[2];

    gevrHousePlaySpaceMoved(move2.yaw, move2.x, move2.y, move2.z);
    frameStep(&move2, p1, p2);
    gevrHousePlayToScan(&first, p2, got);
    CHECK(NEAR(got[0], lamp[0]) && NEAR(got[1], lamp[1]) && NEAR(got[2], lamp[2]));
    gevrHousePlayToScan(&scan2, p2, got);
    CHECK(NEAR(got[0], second[0]) && NEAR(got[1], second[1]) && NEAR(got[2], second[2]));
    CHECK(NEAR(gevrHousePlayToScanYaw(&first), -45.0f));
    CHECK(NEAR(gevrHousePlayToScanYaw(&scan2), -75.0f));

    /* a direction: seen in the moved space, turned by the yaw from play, it is the first one */
    dir1.x = dir1.y = dir1.z = 0.0f; dir2.x = dir2.y = dir2.z = 0.0f;
    frameStep(&dir1, ahead, d1);
    frameStep(&dir2, d1, d2);
    {
        const GevrHouseFrame back = { gevrHousePlayToScanYaw(&first), 0, 0, 0 };
        gevrHouseFrameApply(&back, d2, got);
        CHECK(NEAR(got[0], ahead[0]) && NEAR(got[1], ahead[1]) && NEAR(got[2], ahead[2]));
    }
    gevrHouseFree(&h);
}

/* one recenter, two events (LOCAL and LOCAL_FLOOR, owner 2026-12-07): the house moves once */
static void test_recenter_once(void)
{
    const long long none[1] = { 0 };
    const long long floorQueued[2] = { 0, 500 };
    const long long floorTaken[1] = { 500 };
    CHECK(gevrHouseMoveTaken(1, 500, none, 1));             /* the play space's own: taken */
    CHECK(!gevrHouseMoveTaken(0, 500, floorQueued, 2));     /* LOCAL beside it, either order */
    CHECK(!gevrHouseMoveTaken(0, 500, floorTaken, 1));      /* LOCAL after it was taken */
    CHECK(gevrHouseMoveTaken(0, 900, floorTaken, 1));       /* LOCAL alone, a later change: taken */
}

/* a recenter seen by the scan's anchor (owner 2026-12-07, again): the anchor stays in the
 * room, the play space moves under it; the frame read from the anchor puts every point of
 * the room where it was, with no event at all, and a turn through +-180 degrees too */
static void test_anchor_frame(void)
{
    const GevrHouseFrame steps[3] = { { 30.0f, 0.5f, 0.0f, -1.0f }, { -150.0f, -2.0f, 0.05f, 0.7f }, { 0.0f, 0.0f, 0.0f, 0.0f } };
    const GevrHouseFrame ref = { 170.0f, 0.4f, 0.0f, -0.3f };   /* the play frame at the scan */
    const float anchor[3] = { 1.5f, 0.0f, -2.5f };              /* the floor's origin then */
    const float axis[3] = { -0.6f, 0.0f, 0.8f };                /* its level X axis then */
    const float lamp[3] = { -1.0f, 1.4f, -3.0f };               /* a point of the room then */
    int i;
    for (i = 0; i < 3; i++) {
        const GevrHouseFrame turn = { steps[i].yaw, 0, 0, 0 };
        GevrHouseFrame out, viaEvent = ref;
        float nowAnchor[3], nowAxis[3], nowLamp[3], before[3], after[3];
        gevrHouseFrameUnapply(&steps[i], anchor, nowAnchor);   /* the same spot in the moved space */
        gevrHouseFrameUnapply(&turn, axis, nowAxis);
        gevrHouseFrameUnapply(&steps[i], lamp, nowLamp);
        gevrHouseFrameFromAnchor(&ref, anchor, gevrHouseYawOf(axis[0], axis[2]),
                                 nowAnchor, gevrHouseYawOf(nowAxis[0], nowAxis[2]), &out);
        gevrHouseFrameApply(&ref, lamp, before);
        gevrHouseFrameApply(&out, nowLamp, after);
        CHECK(NEAR(before[0], after[0]) && NEAR(before[1], after[1]) && NEAR(before[2], after[2]));
        gevrHouseFrameThen(&viaEvent, &steps[i]);   /* what a right event would have made */
        CHECK(!gevrHouseFrameDiffers(&out, &viaEvent));
        CHECK(gevrHouseFrameDiffers(&out, &ref) == (i < 2));
    }
    /* tracking's own centimetre is no recenter */
    {
        const float jitter[3] = { anchor[0] + 0.01f, anchor[1], anchor[2] - 0.01f };
        const float yaw = gevrHouseYawOf(axis[0], axis[2]);
        GevrHouseFrame out;
        gevrHouseFrameFromAnchor(&ref, anchor, yaw, jitter, yaw + 0.3f, &out);
        CHECK(!gevrHouseFrameDiffers(&out, &ref));
    }
    /* the setter is what the play space's users read */
    {
        const GevrHouseFrame keep = *gevrHousePlayFrame();
        gevrHouseSetPlayFrame(&ref);
        CHECK(NEAR(gevrHousePlayFrame()->yaw, ref.yaw) && NEAR(gevrHousePlayFrame()->z, ref.z));
        gevrHouseSetPlayFrame(&keep);
    }
}

/* A scan comes at whatever angle the house stands to the play space (owner 2026-12-08: its
 * stair joined the floors at one angle and not another). Squared, its walls lie on the axes
 * again, and the frame the turn goes in keeps every point on the same spot of the room. */
static void test_square(void)
{
    static const float turns[] = { 23.0f, -37.5f, 44.0f, 90.0f + 12.0f, 0.2f };
    const GevrHouseFrame keep = *gevrHousePlayFrame(), play = { 40.0f, 1.0f, 0.0f, -2.0f };
    const float lamp[3] = { 1.2f, 1.4f, 3.1f };   /* a house point, before any turn */
    const float tri[9] = { 1.2f, 1.4f, 3.1f, 1.5f, 1.4f, 3.1f, 1.2f, 1.4f, 3.4f };   /* the lamp's top, first */
    static const unsigned triIdx[3] = { 0, 1, 2 };
    GevrHouse h, orig;
    int t, i;
    build(&orig);
    CHECK(gevrHouseAddMesh(&orig, tri, 3, triIdx, 3) == 0);
    CHECK(NEAR(gevrHouseSquareYaw(&orig), 0.0f));
    CHECK(gevrHouseSquare(&orig) == 0.0f);   /* square already: left as it is */
    for (t = 0; t < (int)(sizeof(turns) / sizeof(turns[0])); t++) {
        float want = -turns[t], got, q0[3], q1[3], lampNow[3];
        while (want > 45.0f) want -= 90.0f;
        while (want <= -45.0f) want += 90.0f;
        gevrHouseInit(&h);
        CHECK(gevrHouseCopy(&h, &orig) == 0);
        gevrHouseTurn(&h, turns[t]);   /* the scan, read at this angle to the play space */
        CHECK(NEAR(h.walls[0].x1 - h.walls[0].x0, 5.0f * cosf(turns[t] * 0.017453292f)));
        /* a box turns with the house: its centre, and its own x along the turned house's */
        CHECK(NEAR(h.boxes[1].cx, cosf(turns[t] * 0.017453292f) * 6.5f + sinf(turns[t] * 0.017453292f) * 2.0f));
        CHECK(NEAR(h.boxes[1].yaw, orig.boxes[1].yaw - turns[t] * 0.017453292f));
        if (fabsf(turns[t]) <= GEVR_HOUSE_SQUARE_DEG) {
            CHECK(gevrHouseSquare(&h) == 0.0f);
            gevrHouseFree(&h);
            continue;
        }
        CHECK(NEAR(gevrHouseSquareYaw(&h), want));
        got = gevrHouseSquare(&h);
        CHECK(NEAR(got, want));
        /* squared: every wall and outline edge on an axis, the house as built (a quarter turn
         * at most from it), the boxes turned with it */
        for (i = 0; i < h.wallCount; i++)
            CHECK(fabsf(h.walls[i].x1 - h.walls[i].x0) < 0.002f || fabsf(h.walls[i].z1 - h.walls[i].z0) < 0.002f);
        for (i = 0; i < h.rooms[0].polyCount; i++) {
            const int k = (i + 1) % h.rooms[0].polyCount;
            CHECK(fabsf(h.rooms[0].poly[k][0] - h.rooms[0].poly[i][0]) < 0.002f
                  || fabsf(h.rooms[0].poly[k][1] - h.rooms[0].poly[i][1]) < 0.002f);
        }
        if (fabsf(turns[t] + got) < 1.0f) {   /* turned straight back */
            CHECK(NEAR(h.walls[0].x0, orig.walls[0].x0) && NEAR(h.walls[0].z1, orig.walls[0].z1));
            CHECK(NEAR(h.boxes[1].cx, orig.boxes[1].cx) && NEAR(h.boxes[1].cz, orig.boxes[1].cz));
            CHECK(NEAR(h.boxes[1].yaw, orig.boxes[1].yaw));
            CHECK(NEAR(h.meshVerts[0], lamp[0]) && NEAR(h.meshVerts[2], lamp[2]));
        }
        /* the play space: the lamp where the scan at that angle had it */
        gevrHouseSetPlayFrame(&play);
        {
            GevrHouse read;
            gevrHouseInit(&read);
            CHECK(gevrHouseCopy(&read, &orig) == 0);
            gevrHouseTurn(&read, turns[t]);
            lampNow[0] = read.meshVerts[0]; lampNow[1] = read.meshVerts[1]; lampNow[2] = read.meshVerts[2];
            gevrHouseSetLive(&read);
            gevrHouseScanToPlay(gevrHouseLiveFrame(), lampNow, q0);
            gevrHouseFree(&read);
        }
        gevrHouseSetLiveTurned(&h, got);
        gevrHouseScanToPlay(gevrHouseLiveFrame(), h.meshVerts, q1);
        CHECK(NEAR(q0[0], q1[0]) && NEAR(q0[1], q1[1]) && NEAR(q0[2], q1[2]));
        gevrHousePlayToScan(gevrHouseLiveFrame(), q0, q1);
        CHECK(NEAR(q1[0], h.meshVerts[0]) && NEAR(q1[2], h.meshVerts[2]));
        gevrHouseFree(&h);
    }
    /* a stair goes (its grid does not turn), found again from the mesh; none without one */
    {
        const float y[4] = { 0.5f, 0.7f, 0.9f, 1.1f };
        gevrHouseInit(&h);
        CHECK(gevrHouseCopy(&h, &orig) == 0);
        CHECK(gevrHouseAddStair(&h, 0.0f, 3.0f, 0.0f, 0.0f, 2, 2, y) == 0);
        gevrHouseTurn(&h, 20.0f);
        CHECK(h.stairCount == 0);
        gevrHouseFree(&h);
        build(&h);
        gevrHouseTurn(&h, 20.0f);
        CHECK(gevrHouseAddStair(&h, 0.0f, 3.0f, 0.0f, 0.0f, 2, 2, y) == 0);
        CHECK(gevrHouseSquare(&h) == 0.0f && h.stairCount == 1);   /* no mesh to find it in: kept, not squared */
        gevrHouseFree(&h);
    }
    gevrHouseSetPlayFrame(&keep);
    gevrHouseFree(&orig);
}

/* where a headset's eye is drawn from in Your House (bondview2.c, gevr_house_eye.h): owner
 * 2026-12-09, paused, "the windows and objects kind of float and move around with me" */
static void test_eye_is_head(void)
{
    CHECK(!gevrHouseEyeIsHead(1, 1, 0));   /* playing: Bond is the head already */
    CHECK(gevrHouseEyeIsHead(1, 0, 0));    /* down or dead: the real head */
    CHECK(gevrHouseEyeIsHead(1, 1, 1));    /* paused, up: the real head, not the stopped body */
    CHECK(gevrHouseEyeIsHead(1, 0, 1));    /* paused and down */
    CHECK(!gevrHouseEyeIsHead(0, 0, 1));   /* not Your House (or not this headset's player) */
    CHECK(!gevrHouseEyeIsHead(0, 1, 0));
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : ".";
    test_build_and_questions();
    test_rejects();
    test_mesh();
    test_text_roundtrip(dir);
    test_bad_text(dir);
    test_describe();
    test_play_space_moves();
    test_recenter_once();
    test_anchor_frame();
    test_square();
    test_eye_is_head();
    if (s_failed) {
        fprintf(stderr, "house: %d checks failed\n", s_failed);
        return 1;
    }
    printf("house: all checks passed\n");
    return 0;
}
