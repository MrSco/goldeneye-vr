/* port/src/gevr_house_pack.c: the house in a few bytes for the match connection
 * (docs/house-mixed-reality.md, step 8), on the test house (house_fixture.inc.h): every room,
 * wall, opening and box back as they were, not the breaches (each machine adds those), not the
 * mesh; a cut-short or foreign pack is refused and leaves the house empty. */
#include "gevr_house_pack.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int s_failed;
#define CHECK(cond) do { if (!(cond)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); s_failed++; } } while (0)

#include "house_fixture.inc.h"

static int sameOpening(const GevrHouseOpening *a, const GevrHouseOpening *b)
{
    return a->room == b->room && a->kind == b->kind && a->x0 == b->x0 && a->z0 == b->z0 && a->x1 == b->x1 &&
           a->z1 == b->z1 && a->y0 == b->y0 && a->y1 == b->y1 && a->closed == b->closed;
}

int main(int argc, char **argv)
{
    static unsigned char buf[GEVR_HOUSE_PACK_MAX];
    GevrHouse h, back;
    int size, i, k, breach, plain = 0;
    const float tri[9] = { 0, 0, 0, 1, 0, 0, 0, 0, 1 };
    const unsigned idx[3] = { 0, 1, 2 };
    build(&h, 1);
    CHECK(gevrHouseAddMesh(&h, tri, 3, idx, 3) == 0);   /* a mesh: not sent */
    breach = gevrHouseAddOpening(&h, 0, GEVR_HOUSE_BREACH, 0, 1, 0, 2.1f, 0, 2);
    CHECK(breach >= 0);
    gevrHouseInit(&back);
    size = gevrHousePack(&h, buf, (int)sizeof(buf));
    printf("house_pack_native: the fixture in %d bytes\n", size);
    CHECK(size > 12 && size < 4096);
    CHECK(gevrHouseUnpack(&back, buf, size) == 0);
    CHECK(back.roomCount == h.roomCount && back.wallCount == h.wallCount && back.boxCount == h.boxCount);
    for (i = 0; i < h.roomCount && i < back.roomCount; i++) {
        CHECK(back.rooms[i].floorY == h.rooms[i].floorY && back.rooms[i].ceilY == h.rooms[i].ceilY);
        CHECK(back.rooms[i].polyCount == h.rooms[i].polyCount);
        for (k = 0; k < h.rooms[i].polyCount; k++)
            CHECK(back.rooms[i].poly[k][0] == h.rooms[i].poly[k][0] && back.rooms[i].poly[k][1] == h.rooms[i].poly[k][1]);
    }
    for (i = 0; i < h.wallCount && i < back.wallCount; i++)
        CHECK(memcmp(&back.walls[i], &h.walls[i], sizeof(GevrHouseWall)) == 0);
    for (i = 0; i < h.openingCount; i++) {
        if (h.openings[i].kind == GEVR_HOUSE_BREACH) continue;
        CHECK(plain < back.openingCount && sameOpening(&back.openings[plain], &h.openings[i]));
        plain++;
    }
    CHECK(back.openingCount == plain && plain == h.openingCount - 1);   /* the breach stays behind */
    for (i = 0; i < h.boxCount && i < back.boxCount; i++) {
        CHECK(strcmp(back.boxes[i].label, h.boxes[i].label) == 0 && back.boxes[i].room == h.boxes[i].room);
        CHECK(back.boxes[i].cx == h.boxes[i].cx && back.boxes[i].cz == h.boxes[i].cz && back.boxes[i].yaw == h.boxes[i].yaw);
        CHECK(back.boxes[i].hx == h.boxes[i].hx && back.boxes[i].hz == h.boxes[i].hz);
        CHECK(back.boxes[i].y0 == h.boxes[i].y0 && back.boxes[i].y1 == h.boxes[i].y1);
    }
    CHECK(back.meshVerts == NULL && back.meshVertCount == 0);
    /* packed again, the same bytes */
    {
        static unsigned char again[GEVR_HOUSE_PACK_MAX];
        CHECK(gevrHousePack(&back, again, (int)sizeof(again)) == size && memcmp(again, buf, (size_t)size) == 0);
    }
    /* refused: cut short anywhere, a byte too many, another magic, another version; too small to write */
    for (k = 0; k < size; k += size / 37 + 1) {
        CHECK(gevrHouseUnpack(&back, buf, k) == -1);
        CHECK(back.roomCount == 0 && back.wallCount == 0);
    }
    buf[size] = 0;
    CHECK(gevrHouseUnpack(&back, buf, size + 1) == -1);
    buf[0] = 'X';
    CHECK(gevrHouseUnpack(&back, buf, size) == -1);
    buf[0] = 'G';
    buf[4] = 99;
    CHECK(gevrHouseUnpack(&back, buf, size) == -1);
    CHECK(gevrHousePack(&h, buf, size - 1) == -1);
    gevrHouseFree(&back);
    gevrHouseFree(&h);
    /* a stair: a peer gets the host's own heights, so every cell is owned by the same floor on
     * both (a tread a hair under the cut at hi - STEP stays under it) */
    {
        float y[4] = { 2.7496f, 2.7504f, 1.2f, 3.0f };
        int s2;
        build(&h, 1);
        CHECK(gevrHouseAddStair(&h, 0.0f, 3.0f, 3.6f, 0.6f, 2, 2, y) == 0);
        gevrHouseInit(&back);
        size = gevrHousePack(&h, buf, (int)sizeof(buf));
        CHECK(size > 0 && gevrHouseUnpack(&back, buf, size) == 0 && back.stairCount == 1);
        for (s2 = 0; s2 < 4 && back.stairCount == 1; s2++) {
            const float x = 3.6f + 0.3f * (float)(s2 % 2) + 0.15f, z = 0.6f + 0.3f * (float)(s2 / 2) + 0.15f;
            CHECK(back.stairs[0].y[s2] == h.stairs[0].y[s2]);
            CHECK(gevrHouseStairLeaves(&back, 3.0f, x, z) == gevrHouseStairLeaves(&h, 3.0f, x, z));
        }
        CHECK(back.stairs[0].lo == h.stairs[0].lo && back.stairs[0].hi == h.stairs[0].hi);
        gevrHouseFree(&back);
        gevrHouseFree(&h);
    }
    /* a value past any house (review 2026-12-10, finding 5: a room of a kilometre) is refused as
     * it arrives; one at the reach still reads */
    {
        static const float far[2] = { GEVR_HOUSE_PACK_REACH, 1000.0f };
        int f;
        for (f = 0; f < 2; f++) {
            const float xz[8] = { 0.0f, 0.0f, far[f], 0.0f, far[f], 3.0f, 0.0f, 3.0f };
            gevrHouseInit(&h);
            CHECK(gevrHouseAddRoom(&h, 0.0f, 2.5f, xz, 4) == 0);
            /* the host's own: a house past the reach is not packed, nor played in (gevrHouseInReach,
             * gevr_house_level.c houseOwnUsable), as no peer would read it */
            CHECK(gevrHouseInReach(&h) == !f);
            size = gevrHousePack(&h, buf, (int)sizeof(buf));
            CHECK(f ? size == -1 : size > 0);
            if (!f) {
                const float kilometre = 1000.0f;
                CHECK(gevrHouseUnpack(&back, buf, size) == 0 && back.roomCount == 1);
                gevrHouseFree(&back);
                /* the peers': a host's pack with the room's corner a kilometre off is refused */
                for (k = 0; k + 4 <= size; k++)
                    if (memcmp(buf + k, &far[0], 4) == 0) { memcpy(buf + k, &kilometre, 4); break; }
                CHECK(k + 4 <= size && gevrHouseUnpack(&back, buf, size) == -1 && back.roomCount == 0);
            }
            gevrHouseFree(&back);
            gevrHouseFree(&h);
        }
    }
    /* the house test rigs and the fixture play in (port/tests/house_fixture.txt) stays in reach */
    build(&h, 1);
    CHECK(gevrHouseInReach(&h));
    gevrHouseFree(&h);
    /* GEVR_HOUSE_PRIVATE (test_house.py): a real scan, read as --house reads it, is in reach */
    for (i = 1; i < argc; i++) {
        CHECK(gevrHouseLoad(&h, argv[i]) == 0 && h.roomCount > 0);
        gevrHouseSquare(&h);
        CHECK(gevrHouseInReach(&h));
        printf("house_pack_native: %s in reach (%d bytes packed)\n", argv[i], gevrHousePack(&h, buf, (int)sizeof(buf)));
        gevrHouseFree(&h);
    }
    if (s_failed) return 1;
    printf("house_pack_native: ok\n");
    return 0;
}
