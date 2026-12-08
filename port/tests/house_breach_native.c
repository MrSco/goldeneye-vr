/* port/src/gevr_house_breach.c: where guards blow their way into the scanned home
 * (docs/house-mixed-reality.md, step 5), on the test house (house_fixture.inc.h):
 * breaches go on outside walls only, clear of doors, windows and the furniture against
 * them, the room with no way in first; the floor tiles and pads take them as ways in, and
 * the see-through surfaces keep the wall there until one is blown open. */
#include "gevr_house_breach.h"
#include "gevr_house_nav.h"
#include "gevr_house_occlude.h"
#include "gevr_house_pads.h"
#include "gevr_house_tiles.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int s_failed;
#define CHECK(cond) do { if (!(cond)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); s_failed++; } } while (0)

#include "house_fixture.inc.h"

/* a see-through triangle stands across the segment a..b */
static int surfaceAcross(const GevrHouse *h, const float a[3], const float b[3])
{
    const int n = gevrHouseOccluders(h, NULL, 0);
    float *t = malloc(sizeof(float) * 9 * (size_t)(n > 0 ? n : 1));
    const float d[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
    int i, hit = 0;
    gevrHouseOccluders(h, t, n);
    for (i = 0; i < n && !hit; i++) {
        /* Moller-Trumbore */
        const float *p = &t[i * 9];
        const float e1[3] = { p[3] - p[0], p[4] - p[1], p[5] - p[2] }, e2[3] = { p[6] - p[0], p[7] - p[1], p[8] - p[2] };
        const float q[3] = { d[1] * e2[2] - d[2] * e2[1], d[2] * e2[0] - d[0] * e2[2], d[0] * e2[1] - d[1] * e2[0] };
        const float det = e1[0] * q[0] + e1[1] * q[1] + e1[2] * q[2];
        float s[3], r[3], u, v, w;
        if (fabsf(det) < 1e-9f) continue;
        s[0] = a[0] - p[0]; s[1] = a[1] - p[1]; s[2] = a[2] - p[2];
        u = (s[0] * q[0] + s[1] * q[1] + s[2] * q[2]) / det;
        r[0] = s[1] * e1[2] - s[2] * e1[1]; r[1] = s[2] * e1[0] - s[0] * e1[2]; r[2] = s[0] * e1[1] - s[1] * e1[0];
        v = (d[0] * r[0] + d[1] * r[1] + d[2] * r[2]) / det;
        w = (e2[0] * r[0] + e2[1] * r[1] + e2[2] * r[2]) / det;
        hit = u >= 0.0f && v >= 0.0f && u + v <= 1.0f && w >= 0.0f && w <= 1.0f;
    }
    free(t);
    return hit;
}

int main(void)
{
    GevrHouse h;
    int first, n, i, j, upstairs = -1;
    build(&h, 1);
    first = h.openingCount;
    n = gevrHouseBreachSites(&h, GEVR_HOUSE_BREACH_MAX);
    printf("house_breach_native: %d breaches\n", n);
    CHECK(n >= 3 && h.openingCount == first + n);
    for (i = first; i < h.openingCount; i++) {
        const GevrHouseOpening *o = &h.openings[i];
        const float mx = 0.5f * (o->x0 + o->x1), mz = 0.5f * (o->z0 + o->z1);
        const float len = sqrtf((o->x1 - o->x0) * (o->x1 - o->x0) + (o->z1 - o->z0) * (o->z1 - o->z0));
        float mid[3], out[2];
        printf("  breach %d: room %d at %.2f %.2f, %.2f..%.2f m\n", i, o->room, mx, mz, o->y0, o->y1);
        CHECK(o->kind == GEVR_HOUSE_BREACH && o->closed);
        CHECK(fabsf(len - GEVR_HOUSE_BREACH_WIDTH) < 1e-3f);
        CHECK(fabsf(o->y0 - h.rooms[o->room].floorY) < 1e-3f && o->y1 > o->y0 + 1.8f);
        /* outside walls only: not the wall between rooms 0 and 1 (x 5 and 5.12) */
        CHECK(fabsf(mx - 5.0f) > 0.05f && fabsf(mx - 5.12f) > 0.05f);
        /* not across the cabinet against room 1's far wall (x 8, z 1.2..2.8) */
        CHECK(!(fabsf(mx - 8.0f) < 0.05f));
        /* clear of every door and window by a frame's width */
        for (j = 0; j < first; j++) {
            const GevrHouseOpening *d = &h.openings[j];
            if (d->y1 < o->y0 + 0.1f || d->y0 > o->y1) continue;   /* another floor's */
            const float dx = 0.5f * (d->x0 + d->x1) - mx, dz = 0.5f * (d->z0 + d->z1) - mz;
            const float dlen = sqrtf((d->x1 - d->x0) * (d->x1 - d->x0) + (d->z1 - d->z0) * (d->z1 - d->z0));
            CHECK(sqrtf(dx * dx + dz * dz) >= 0.5f * (len + dlen) + GEVR_HOUSE_BREACH_FRAME - 1e-3f);
        }
        /* the way out points away from the room */
        gevrHouseOpeningFrame(&h, i, mid, out);
        CHECK(gevrHousePointInRoom(&h, o->room, mid[0] - out[0] * 0.3f, mid[2] - out[1] * 0.3f));
        CHECK(!gevrHousePointInRoom(&h, o->room, mid[0] + out[0] * 0.3f, mid[2] + out[1] * 0.3f));
        if (o->room == 2) upstairs = i;
        for (j = first; j < i; j++) {
            const GevrHouseOpening *p = &h.openings[j];
            const float dx = 0.5f * (p->x0 + p->x1) - mx, dz = 0.5f * (p->z0 + p->z1) - mz;
            /* apart on one floor; a floor above or below may lie over it in plan */
            if (fabsf(h.rooms[p->room].floorY - h.rooms[o->room].floorY) >= 0.5f) continue;
            CHECK(sqrtf(dx * dx + dz * dz) >= GEVR_HOUSE_BREACH_SPACING - 1e-3f);
        }
    }
    /* the upstairs room has no door at all: its breach comes first */
    CHECK(upstairs == first);
    /* the doors and windows that look out of the house (the level shows through them,
     * gevr_house_slice.c): the front door (z 0) and the kitchen window (z 4) do, the doorway
     * between the living room and the kitchen (x 5 and 5.12, both of its faces) does not */
    CHECK(gevrHouseOpeningOutside(&h, 3) && gevrHouseOpeningOutside(&h, 2));
    CHECK(!gevrHouseOpeningOutside(&h, 0) && !gevrHouseOpeningOutside(&h, 1));
    CHECK(gevrHouseWindowEntrance(&h, 2) && !gevrHouseWindowEntrance(&h, 3));
    CHECK(gevrHouseOpeningOutside(&h, upstairs));
    /* the couch against room 0's back wall (z 4, x 0.5..2.5) keeps a breach off that stretch */
    for (i = first; i < h.openingCount; i++) {
        const GevrHouseOpening *o = &h.openings[i];
        const float mx = 0.5f * (o->x0 + o->x1), mz = 0.5f * (o->z0 + o->z1);
        CHECK(!(o->room == 0 && fabsf(mz - 4.0f) < 0.05f && mx < 2.5f + 0.2f + 0.5f * GEVR_HOUSE_BREACH_WIDTH));
    }
    /* the same house, the same breaches in the same order */
    {
        GevrHouse again;
        build(&again, 1);
        CHECK(gevrHouseBreachSites(&again, GEVR_HOUSE_BREACH_MAX) == n);
        for (i = first; i < h.openingCount; i++)
            CHECK(fabsf(again.openings[i].x0 - h.openings[i].x0) < 1e-6f && fabsf(again.openings[i].z0 - h.openings[i].z0) < 1e-6f);
        gevrHouseFree(&again);
    }
    /* the floor's tiles reach out of each ground-floor breach; the pads put an entrance on it */
    {
        GevrHouseTiles floors[GEVR_HOUSE_MAX_ROOMS];
        float levels[GEVR_HOUSE_MAX_ROOMS];
        GevrHousePads p;
        const int nf = gevrHouseFloorLevels(&h, levels, GEVR_HOUSE_MAX_ROOMS);
        int l, ok = 1;
        for (l = 0; l < nf; l++) ok &= gevrHouseTilesBuild(&floors[l], &h, levels[l]) == 0;
        CHECK(ok);
        CHECK(gevrHousePadsBuild(&p, &h, floors, levels, nf) == 0);
        for (i = first; i < h.openingCount; i++) {
            int stub = 0, pad = 0;
            l = fabsf(h.rooms[h.openings[i].room].floorY - levels[0]) < 0.5f ? 0 : 1;
            for (j = 0; j < floors[l].count; j++) stub |= floors[l].tris[j].kind == GEVR_TRI_STUB && floors[l].tris[j].opening == i;
            for (j = 0; j < p.count; j++) {
                const GevrHouseOpening *o = &h.openings[i];
                const float mx = 0.5f * (o->x0 + o->x1), mz = 0.5f * (o->z0 + o->z1);
                const float dx = p.pads[j].x - mx, dz = p.pads[j].z - mz;
                if (p.pads[j].kind != GEVR_PAD_ENTRANCE || p.pads[j].opening != i) continue;
                pad = 1;
                /* past the breach, out of the room: a guard walks in through it (owner
                 * 2026-12-06: "the enemies just seem to appear out of nowhere") */
                CHECK(sqrtf(dx * dx + dz * dz) >= 1.5f);
                CHECK(!gevrHousePointInRoom(&h, o->room, p.pads[j].x, p.pads[j].z));
            }
            CHECK(stub);
            CHECK(pad);
        }
        gevrHousePadsFree(&p);
        for (l = 0; l < nf; l++) gevrHouseTilesFree(&floors[l]);
    }
    /* closed, the real wall stands in the see-through surfaces; blown open, it is cut out */
    for (i = first; i < h.openingCount; i++) {
        float mid[3], out[2], in[3], past[3];
        gevrHouseOpeningFrame(&h, i, mid, out);
        in[0] = mid[0] - out[0] * 0.5f; in[1] = mid[1] + 1.0f; in[2] = mid[2] - out[1] * 0.5f;
        past[0] = mid[0] + out[0] * 0.5f; past[1] = in[1]; past[2] = mid[2] + out[1] * 0.5f;
        CHECK(surfaceAcross(&h, in, past));
        h.openings[i].closed = 0;
        CHECK(!surfaceAcross(&h, in, past));
        h.openings[i].closed = 1;
    }
    /* the text form keeps them (closed) */
    {
        FILE *f = tmpfile();
        GevrHouse back;
        CHECK(f && gevrHouseWrite(&h, f) == 0);
        rewind(f);
        CHECK(gevrHouseRead(&back, f) == 0 && back.openingCount == h.openingCount);
        CHECK(back.openings[first].kind == GEVR_HOUSE_BREACH && back.openings[first].closed);
        fclose(f);
        gevrHouseFree(&back);
    }
    /* the waves open them: one in the first, one more every second wave, a boss wave one more,
     * never fewer than the wave before */
    {
        unsigned w;
        int last = 0;
        CHECK(gevrHouseBreachesForWave(0, 4) == 0 && gevrHouseBreachesForWave(1, 4) == 1);
        CHECK(gevrHouseBreachesForWave(2, 4) == 1 && gevrHouseBreachesForWave(3, 4) == 1 && gevrHouseBreachesForWave(4, 4) == 2);
        CHECK(gevrHouseBreachesForWave(10, 9) == gevrHouseBreachesForWave(9, 9) + 2);
        CHECK(gevrHouseBreachesForWave(40, 4) == 4 && gevrHouseBreachesForWave(40, 0) == 0);
        for (w = 0; w < 60; w++) {
            const int now = gevrHouseBreachesForWave(w, GEVR_HOUSE_BREACH_MAX);
            CHECK(now >= last && now <= GEVR_HOUSE_BREACH_MAX);
            last = now;
        }
    }
    /* two floors, one over the other (the owner's scan 2026-12-08: a basement under the ground
     * floor). A site or door on the other floor lies over or under one in plan, not beside it,
     * so each floor keeps its own sites; and the floor the headset stands on (y = 0) comes first,
     * though the basement's lie farther from its doors */
    {
        int under;
        for (under = 0; under < 2; under++) {
            GevrHouse two;
            const float box[8] = { 0, 0, 6, 0, 6, 4, 0, 4 };
            int r, k, onPlay = 0, below = 0;
            gevrHouseInit(&two);
            for (r = 0; r < 2; r++) {
                const float fy = r == 0 ? 0.0f : -3.3f;
                gevrHouseAddRoom(&two, fy, fy + 2.5f, box, 4);
                for (k = 0; k < 4; k++)
                    gevrHouseAddWall(&two, r, box[2 * k], box[2 * k + 1], box[(2 * k + 2) % 8], box[(2 * k + 3) % 8], fy, fy + 2.5f, 0);
                /* each floor's door in the same corner of the front wall; the ground floor's
                 * second near its back wall's middle */
                gevrHouseAddOpening(&two, r, GEVR_HOUSE_DOOR, 0.5f, 0.0f, 1.4f, 0.0f, fy, fy + 2.0f);
                if (r == 0) gevrHouseAddOpening(&two, r, GEVR_HOUSE_DOOR, 2.0f, 4.0f, 2.9f, 4.0f, fy, fy + 2.0f);
                /* the second time, a basement door under the ground floor's back right corner:
                 * no door of the ground floor's, so its right wall (farthest from its own
                 * doors) still comes first */
                else if (under) gevrHouseAddOpening(&two, r, GEVR_HOUSE_DOOR, 5.0f, 4.0f, 5.9f, 4.0f, fy, fy + 2.0f);
            }
            first = two.openingCount;
            n = gevrHouseBreachSites(&two, GEVR_HOUSE_BREACH_MAX);
            for (i = first; i < two.openingCount; i++) {
                if (two.openings[i].room == 0) onPlay++;
                else below++;
            }
            printf("  two floors%s: %d breaches, %d on the headset's floor, %d below\n",
                   under ? ", a door under one" : "", n, onPlay, below);
            CHECK(onPlay >= 2 && below >= 2);
            CHECK(n > 0 && two.openings[first].room == 0);
            if (under) CHECK(n > 0 && two.openings[first].x0 > 5.9f && two.openings[first].x1 > 5.9f);
            gevrHouseFree(&two);
        }
    }
    /* no outside wall long enough: none */
    {
        GevrHouse tiny;
        const float sq[8] = { 0, 0, 1.5f, 0, 1.5f, 1.5f, 0, 1.5f };
        gevrHouseInit(&tiny);
        gevrHouseAddRoom(&tiny, 0.0f, 2.5f, sq, 4);
        gevrHouseAddWall(&tiny, 0, 0, 0, 1.5f, 0, 0, 2.5f, 0);
        CHECK(gevrHouseBreachSites(&tiny, 4) == 0);
        gevrHouseFree(&tiny);
    }
    gevrHouseFree(&h);
    if (s_failed) return 1;
    printf("house_breach_native: ok\n");
    return 0;
}
