/*
 * The player's home as the headset scanned it: see port/include/gevr_house.h
 * and docs/house-mixed-reality.md.
 */
#include "gevr_house.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

void gevrHouseInit(GevrHouse *h)
{
    memset(h, 0, sizeof(*h));
}

void gevrHouseFree(GevrHouse *h)
{
    free(h->meshVerts);
    free(h->meshIdx);
    gevrHouseInit(h);
}

static int houseFinite(float v)
{
    return v == v && v > -1.0e6f && v < 1.0e6f;
}

int gevrHouseAddRoom(GevrHouse *h, float floorY, float ceilY, const float *xz, int corners)
{
    GevrHouseRoom *r;
    int i;
    if (h->roomCount >= GEVR_HOUSE_MAX_ROOMS || corners < 0 || corners > GEVR_HOUSE_MAX_POLY) return -1;
    if (!houseFinite(floorY)) return -1;
    r = &h->rooms[h->roomCount];
    memset(r, 0, sizeof(*r));
    r->floorY = floorY;
    r->ceilY = (houseFinite(ceilY) && ceilY > floorY + 0.5f) ? ceilY : floorY + 2.4f;
    for (i = 0; i < corners; i++) {
        if (!houseFinite(xz[i * 2]) || !houseFinite(xz[i * 2 + 1])) return -1;
        r->poly[i][0] = xz[i * 2];
        r->poly[i][1] = xz[i * 2 + 1];
    }
    r->polyCount = corners;
    return h->roomCount++;
}

static int houseRoomOk(const GevrHouse *h, int room)
{
    return room >= -1 && room < h->roomCount;   /* -1: not known to belong to a room */
}

/* The play area as a one-room house (no scan to read): a square of half `half` m about the play
 * space's origin, on its floor (y 0), walled round. The Diorama's figures land in it when the
 * headset has no Space Setup rooms, so a plucked guard still plays on his own level AI. */
int gevrHousePlayArea(GevrHouse *h, float half)
{
    float xz[8];
    int room, i;
    gevrHouseFree(h);
    if (!houseFinite(half) || half < 0.5f) return -1;
    xz[0] = -half; xz[1] = -half; xz[2] = half; xz[3] = -half;
    xz[4] = half;  xz[5] = half;  xz[6] = -half; xz[7] = half;
    room = gevrHouseAddRoom(h, 0.0f, 2.4f, xz, 4);
    if (room < 0) return -1;
    for (i = 0; i < 4; i++) {
        const int j = (i + 1) & 3;
        gevrHouseAddWall(h, room, xz[i * 2], xz[i * 2 + 1], xz[j * 2], xz[j * 2 + 1], 0.0f, 2.4f, 0);
    }
    return 0;
}

int gevrHouseAddWall(GevrHouse *h, int room, float x0, float z0, float x1, float z1,
                     float y0, float y1, int invisible)
{
    GevrHouseWall *w;
    if (h->wallCount >= GEVR_HOUSE_MAX_WALLS || !houseRoomOk(h, room)) return -1;
    if (!houseFinite(x0) || !houseFinite(z0) || !houseFinite(x1) || !houseFinite(z1)
        || !houseFinite(y0) || !houseFinite(y1)) return -1;
    w = &h->walls[h->wallCount];
    w->room = room;
    w->x0 = x0; w->z0 = z0; w->x1 = x1; w->z1 = z1;
    w->y0 = y0 < y1 ? y0 : y1;
    w->y1 = y0 < y1 ? y1 : y0;
    w->invisible = invisible ? 1 : 0;
    return h->wallCount++;
}

int gevrHouseAddOpening(GevrHouse *h, int room, int kind, float x0, float z0, float x1,
                        float z1, float y0, float y1)
{
    GevrHouseOpening *o;
    if (h->openingCount >= GEVR_HOUSE_MAX_OPENINGS || !houseRoomOk(h, room)) return -1;
    if (kind < GEVR_HOUSE_DOOR || kind > GEVR_HOUSE_BREACH) return -1;
    if (!houseFinite(x0) || !houseFinite(z0) || !houseFinite(x1) || !houseFinite(z1)
        || !houseFinite(y0) || !houseFinite(y1)) return -1;
    o = &h->openings[h->openingCount];
    o->room = room;
    o->kind = kind;
    o->x0 = x0; o->z0 = z0; o->x1 = x1; o->z1 = z1;
    o->y0 = y0 < y1 ? y0 : y1;
    o->y1 = y0 < y1 ? y1 : y0;
    o->closed = kind == GEVR_HOUSE_BREACH;
    return h->openingCount++;
}

int gevrHouseAddBox(GevrHouse *h, int room, const char *label, float cx, float cz, float yaw,
                    float hx, float hz, float y0, float y1)
{
    GevrHouseBox *b;
    int i;
    if (h->boxCount >= GEVR_HOUSE_MAX_BOXES || !houseRoomOk(h, room)) return -1;
    if (!houseFinite(cx) || !houseFinite(cz) || !houseFinite(yaw) || !houseFinite(hx)
        || !houseFinite(hz) || !houseFinite(y0) || !houseFinite(y1) || hx < 0.0f || hz < 0.0f) return -1;
    b = &h->boxes[h->boxCount];
    memset(b, 0, sizeof(*b));
    b->room = room;
    /* one word, no spaces: the text form splits on them */
    for (i = 0; label && label[i] && i < GEVR_HOUSE_LABEL - 1; i++) {
        const char c = label[i];
        b->label[i] = (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == ',') ? '_' : c;
    }
    if (i == 0) strcpy(b->label, "OTHER");
    b->cx = cx; b->cz = cz; b->yaw = yaw; b->hx = hx; b->hz = hz;
    b->y0 = y0 < y1 ? y0 : y1;
    b->y1 = y0 < y1 ? y1 : y0;
    return h->boxCount++;
}

int gevrHouseAddMesh(GevrHouse *h, const float *xyz, int verts, const unsigned *idx, int indices)
{
    float *nv;
    unsigned *ni;
    int i;
    if (verts <= 0 || indices < 3) return 0;
    indices -= indices % 3;
    for (i = 0; i < indices; i++) if (idx[i] >= (unsigned)verts) return -1;
    nv = (float *)realloc(h->meshVerts, sizeof(float) * 3 * (size_t)(h->meshVertCount + verts));
    if (!nv) return -1;
    h->meshVerts = nv;
    ni = (unsigned *)realloc(h->meshIdx, sizeof(unsigned) * (size_t)(h->meshIdxCount + indices));
    if (!ni) return -1;
    h->meshIdx = ni;
    memcpy(h->meshVerts + 3 * h->meshVertCount, xyz, sizeof(float) * 3 * (size_t)verts);
    for (i = 0; i < indices; i++) h->meshIdx[h->meshIdxCount + i] = idx[i] + (unsigned)h->meshVertCount;
    h->meshVertCount += verts;
    h->meshIdxCount += indices;
    return 0;
}

/* a stair height as every machine has it: whole millimetres (the pack's and the text form's),
 * so the host builds the same tiles as a peer from its pack (a tread at 2.7496 m under a
 * floor at 3.0 m fell on the other side of gevrHouseStairLeaves's cut once rounded) */
static float houseMm(float v)
{
    const long mm = lroundf(v * 1000.0f);
    return (float)(mm < -32767L ? -32767L : (mm > 32767L ? 32767L : mm)) / 1000.0f;
}

int gevrHouseAddStair(GevrHouse *h, float lo, float hi, float x0, float z0, int nx, int nz, const float *y)
{
    GevrHouseStair *s;
    int i;
    if (h->stairCount >= GEVR_HOUSE_MAX_STAIRS || nx <= 0 || nz <= 0 || nx * nz > GEVR_HOUSE_STAIR_CELLS
        || !houseFinite(lo) || !houseFinite(hi) || hi < lo + 0.5f || !houseFinite(x0) || !houseFinite(z0)) return -1;
    s = &h->stairs[h->stairCount];
    memset(s, 0, sizeof(*s));
    s->lo = houseMm(lo);
    s->hi = houseMm(hi);
    s->x0 = floorf(x0 / GEVR_HOUSE_STAIR_CELL + 0.5f) * GEVR_HOUSE_STAIR_CELL;
    s->z0 = floorf(z0 / GEVR_HOUSE_STAIR_CELL + 0.5f) * GEVR_HOUSE_STAIR_CELL;
    s->nx = nx;
    s->nz = nz;
    for (i = 0; i < nx * nz; i++) s->y[i] = houseFinite(y[i]) ? houseMm(y[i]) : NAN;
    return h->stairCount++;
}

float gevrHouseStairCell(const GevrHouse *h, int s, int i, int j)
{
    const GevrHouseStair *st;
    if (s < 0 || s >= h->stairCount) return NAN;
    st = &h->stairs[s];
    if (i < 0 || j < 0 || i >= st->nx || j >= st->nz) return NAN;
    return st->y[j * st->nx + i];
}

float gevrHouseStairY(const GevrHouse *h, float floorY, float x, float z)
{
    int s;
    for (s = 0; s < h->stairCount; s++) {
        const GevrHouseStair *st = &h->stairs[s];
        float v;
        if (fabsf(st->lo - floorY) >= 0.5f) continue;
        v = gevrHouseStairCell(h, s, (int)floorf(x / GEVR_HOUSE_STAIR_CELL) - (int)lroundf(st->x0 / GEVR_HOUSE_STAIR_CELL),
                               (int)floorf(z / GEVR_HOUSE_STAIR_CELL) - (int)lroundf(st->z0 / GEVR_HOUSE_STAIR_CELL));
        if (v == v) return v;
    }
    return NAN;
}

int gevrHouseStairLeaves(const GevrHouse *h, float floorY, float x, float z)
{
    int s, r;
    for (s = 0; s < h->stairCount; s++) {
        const GevrHouseStair *st = &h->stairs[s];
        const float v = gevrHouseStairCell(h, s, (int)floorf(x / GEVR_HOUSE_STAIR_CELL) - (int)lroundf(st->x0 / GEVR_HOUSE_STAIR_CELL),
                                           (int)floorf(z / GEVR_HOUSE_STAIR_CELL) - (int)lroundf(st->z0 / GEVR_HOUSE_STAIR_CELL));
        int upper = 0;
        if (v != v) continue;
        /* the upper floor's hole: over the flight, not over its foot (a tread a step off the
         * lower floor, a storey under this one: the floor above runs over it, and kept as the
         * stair's since 2026-12-08, it had taken a strip of the bedroom along the stairwell) */
        if (fabsf(st->hi - floorY) < 0.5f && v < st->hi - GEVR_HOUSE_STAIR_STEP && v > st->lo + GEVR_HOUSE_STAIR_STEP) return 1;
        if (fabsf(st->lo - floorY) >= 0.5f || v < st->hi - GEVR_HOUSE_STAIR_STEP) continue;
        for (r = 0; r < h->roomCount && !upper; r++)
            upper = fabsf(h->rooms[r].floorY - st->hi) < 0.5f && gevrHousePointInRoom(h, r, x, z);
        if (upper) return 1;
    }
    return 0;
}

int gevrHouseCopy(GevrHouse *dst, const GevrHouse *src)
{
    if (dst == src) return 0;
    gevrHouseFree(dst);
    memcpy(dst, src, sizeof(*dst));
    dst->meshVerts = NULL;
    dst->meshIdx = NULL;
    dst->meshVertCount = dst->meshIdxCount = 0;
    if (gevrHouseAddMesh(dst, src->meshVerts, src->meshVertCount, src->meshIdx, src->meshIdxCount) < 0) {
        gevrHouseFree(dst);
        return -1;
    }
    return 0;
}

/* ---- square with the axes (gevr_house.h) ----------------------------------- */

/* a direction's offset from the nearest axis, radians in [-pi/4, pi/4) */
static double squareResidual(double phi)
{
    const double q = 1.5707963267948966;
    double r = fmod(phi, q);
    if (r < 0.0) r += q;
    if (r >= 0.5 * q) r -= q;
    return r;
}

/* each wall and floor outline edge, by its length: the sums for the turn. ref NAN: of 4 phi
 * (walls a quarter turn apart agree); else the residuals within 10 degrees of ref */
static void squareSums(const GevrHouse *h, double ref, double *a, double *b)
{
    int i, k;
    *a = *b = 0.0;
    for (i = 0; i < h->wallCount + h->roomCount * GEVR_HOUSE_MAX_POLY; i++) {
        double x0, z0, x1, z1, len, phi;
        if (i < h->wallCount) {
            const GevrHouseWall *w = &h->walls[i];
            x0 = w->x0; z0 = w->z0; x1 = w->x1; z1 = w->z1;
        } else {
            const GevrHouseRoom *r = &h->rooms[(i - h->wallCount) / GEVR_HOUSE_MAX_POLY];
            k = (i - h->wallCount) % GEVR_HOUSE_MAX_POLY;
            if (k >= r->polyCount) continue;
            x0 = r->poly[k][0]; z0 = r->poly[k][1];
            x1 = r->poly[(k + 1) % r->polyCount][0]; z1 = r->poly[(k + 1) % r->polyCount][1];
        }
        len = sqrt((x1 - x0) * (x1 - x0) + (z1 - z0) * (z1 - z0));
        if (len < 0.2) continue;
        phi = atan2(z1 - z0, x1 - x0);
        if (ref != ref) {
            *a += len * sin(4.0 * phi);
            *b += len * cos(4.0 * phi);
        } else {
            const double r = squareResidual(phi - ref);
            if (fabs(r) > 0.17453292519943295) continue;
            *a += len * r;
            *b += len;
        }
    }
}

float gevrHouseSquareYaw(const GevrHouse *h)
{
    double s, c, first, sum, weight;
    squareSums(h, NAN, &s, &c);
    if (s * s + c * c < 1e-6) return 0.0f;
    first = 0.25 * atan2(s, c);
    squareSums(h, first, &sum, &weight);
    if (weight > 0.0) first += sum / weight;
    return (float)(squareResidual(first) * 57.29577951308232);
}

void gevrHouseTurn(GevrHouse *h, float deg)
{
    /* R(deg) as gevrHouseFrameApply's: +X to (cos, 0, -sin); a box's own x (cos yaw, sin yaw)
     * goes with it to yaw - deg */
    const double a = deg * 0.017453292519943295;
    const float c = (float)cos(a), s = (float)sin(a);
    int i, k;
#define HOUSE_TURN(px, pz) do { const float tx = (px), tz = (pz); (px) = c * tx + s * tz; (pz) = -s * tx + c * tz; } while (0)
    for (i = 0; i < h->roomCount; i++)
        for (k = 0; k < h->rooms[i].polyCount; k++) HOUSE_TURN(h->rooms[i].poly[k][0], h->rooms[i].poly[k][1]);
    for (i = 0; i < h->wallCount; i++) {
        HOUSE_TURN(h->walls[i].x0, h->walls[i].z0);
        HOUSE_TURN(h->walls[i].x1, h->walls[i].z1);
    }
    for (i = 0; i < h->openingCount; i++) {
        HOUSE_TURN(h->openings[i].x0, h->openings[i].z0);
        HOUSE_TURN(h->openings[i].x1, h->openings[i].z1);
    }
    for (i = 0; i < h->boxCount; i++) {
        HOUSE_TURN(h->boxes[i].cx, h->boxes[i].cz);
        h->boxes[i].yaw = (float)(h->boxes[i].yaw - a);
    }
    for (i = 0; i < h->meshVertCount; i++) HOUSE_TURN(h->meshVerts[i * 3], h->meshVerts[i * 3 + 2]);
#undef HOUSE_TURN
    h->stairCount = 0;
}

float gevrHouseSquare(GevrHouse *h)
{
    const float deg = gevrHouseSquareYaw(h);
    if (fabsf(deg) <= GEVR_HOUSE_SQUARE_DEG) return 0.0f;
    if (h->stairCount > 0 && h->meshIdxCount == 0) return 0.0f;   /* its stairs could not be found again */
    gevrHouseTurn(h, deg);
    return deg;
}

/* ---- the text form ----------------------------------------------------------
 * gevr-house 1
 * room <floorY> <ceilY> <corners> <x> <z> ...
 * wall <room> <x0> <z0> <x1> <z1> <y0> <y1> <invisible>
 * opening <room> door|window|gap <x0> <z0> <x1> <z1> <y0> <y1>
 * box <room> <label> <cx> <cz> <yaw> <hx> <hz> <y0> <y1>
 * stair <lo> <hi> <x0> <z0> <nx> <nz>, then nz "sy" lines of nx heights ("-" none)
 * mesh <vertices> <indices>, then a "v x y z" line per vertex, a "t a b c" per triangle
 */
static const char *const s_openingNames[] = { "door", "window", "gap", "breach" };

int gevrHouseWrite(const GevrHouse *h, FILE *f)
{
    int i, k;
    if (!f) return -1;
    fprintf(f, "gevr-house %d\n", GEVR_HOUSE_VERSION);
    for (i = 0; i < h->roomCount; i++) {
        const GevrHouseRoom *r = &h->rooms[i];
        fprintf(f, "room %.3f %.3f %d", r->floorY, r->ceilY, r->polyCount);
        for (k = 0; k < r->polyCount; k++) fprintf(f, " %.3f %.3f", r->poly[k][0], r->poly[k][1]);
        fputc('\n', f);
    }
    for (i = 0; i < h->wallCount; i++) {
        const GevrHouseWall *w = &h->walls[i];
        fprintf(f, "wall %d %.3f %.3f %.3f %.3f %.3f %.3f %d\n", w->room, w->x0, w->z0, w->x1, w->z1,
                w->y0, w->y1, w->invisible);
    }
    for (i = 0; i < h->openingCount; i++) {
        const GevrHouseOpening *o = &h->openings[i];
        fprintf(f, "opening %d %s %.3f %.3f %.3f %.3f %.3f %.3f\n", o->room, s_openingNames[o->kind],
                o->x0, o->z0, o->x1, o->z1, o->y0, o->y1);
    }
    for (i = 0; i < h->boxCount; i++) {
        const GevrHouseBox *b = &h->boxes[i];
        fprintf(f, "box %d %s %.3f %.3f %.4f %.3f %.3f %.3f %.3f\n", b->room, b->label, b->cx, b->cz,
                b->yaw, b->hx, b->hz, b->y0, b->y1);
    }
    for (i = 0; i < h->stairCount; i++) {
        const GevrHouseStair *s = &h->stairs[i];
        int j;
        fprintf(f, "stair %.3f %.3f %.3f %.3f %d %d\n", s->lo, s->hi, s->x0, s->z0, s->nx, s->nz);
        for (j = 0; j < s->nz; j++) {
            fputs("sy", f);
            for (k = 0; k < s->nx; k++) {
                const float v = s->y[j * s->nx + k];
                if (v == v) fprintf(f, " %.2f", v);
                else fputs(" -", f);
            }
            fputc('\n', f);
        }
    }
    if (h->meshVertCount > 0 && h->meshIdxCount >= 3) {
        fprintf(f, "mesh %d %d\n", h->meshVertCount, h->meshIdxCount);
        for (i = 0; i < h->meshVertCount; i++)
            fprintf(f, "v %.3f %.3f %.3f\n", h->meshVerts[i * 3], h->meshVerts[i * 3 + 1], h->meshVerts[i * 3 + 2]);
        for (i = 0; i + 2 < h->meshIdxCount; i += 3)
            fprintf(f, "t %u %u %u\n", h->meshIdx[i], h->meshIdx[i + 1], h->meshIdx[i + 2]);
    }
    return ferror(f) ? -1 : 0;
}

/* the next whitespace-separated word of *s, or NULL */
static char *houseWord(char **s)
{
    char *p = *s, *start;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    if (!*p) { *s = p; return NULL; }
    start = p;
    while (*p && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') p++;
    if (*p) *p++ = '\0';
    *s = p;
    return start;
}

static int houseFloats(char **s, float *out, int n)
{
    int i;
    for (i = 0; i < n; i++) {
        char *w = houseWord(s), *end;
        if (!w) return -1;
        out[i] = strtof(w, &end);
        if (*end || !houseFinite(out[i])) return -1;
    }
    return 0;
}

static int houseInt(char **s, int *out)
{
    char *w = houseWord(s), *end;
    long v;
    if (!w) return -1;
    v = strtol(w, &end, 10);
    if (*end || v < -1000000L || v > 100000000L) return -1;
    *out = (int)v;
    return 0;
}

int gevrHouseRead(GevrHouse *h, FILE *f)
{
    static char line[4096];
    int meshVerts = 0, meshIdx = 0, gotVerts = 0, gotIdx = 0, sawHeader = 0;
    int stairRows = 0;   /* "sy" lines the last stair still wants */
    static float stairY[GEVR_HOUSE_STAIR_CELLS];
    float stairHead[4] = { 0 };
    int stairNx = 0, stairNz = 0;
    float *verts = NULL;
    unsigned *idx = NULL;
    gevrHouseFree(h);
    if (!f) return -1;
    while (fgets(line, sizeof(line), f)) {
        char *s = line, *kind;
        if (!strchr(line, '\n') && !feof(f)) goto fail;   /* a line too long for us */
        kind = houseWord(&s);
        if (!kind || kind[0] == '#') continue;
        if (!sawHeader) {
            int version;
            if (strcmp(kind, "gevr-house") || houseInt(&s, &version) || version < 1 || version > GEVR_HOUSE_VERSION) goto fail;
            sawHeader = 1;
        } else if (!strcmp(kind, "room")) {
            float fy[2], xz[GEVR_HOUSE_MAX_POLY * 2];
            int n;
            if (houseFloats(&s, fy, 2) || houseInt(&s, &n) || n < 0 || n > GEVR_HOUSE_MAX_POLY
                || houseFloats(&s, xz, n * 2) || gevrHouseAddRoom(h, fy[0], fy[1], xz, n) < 0) goto fail;
        } else if (!strcmp(kind, "wall")) {
            float v[6];
            int room, inv;
            if (houseInt(&s, &room) || houseFloats(&s, v, 6) || houseInt(&s, &inv)
                || gevrHouseAddWall(h, room, v[0], v[1], v[2], v[3], v[4], v[5], inv) < 0) goto fail;
        } else if (!strcmp(kind, "opening")) {
            float v[6];
            int room, k, kindIdx = -1;
            char *name;
            if (houseInt(&s, &room) || !(name = houseWord(&s))) goto fail;
            for (k = 0; k < 4; k++) if (!strcmp(name, s_openingNames[k])) kindIdx = k;
            if (kindIdx < 0 || houseFloats(&s, v, 6)
                || gevrHouseAddOpening(h, room, kindIdx, v[0], v[1], v[2], v[3], v[4], v[5]) < 0) goto fail;
        } else if (!strcmp(kind, "box")) {
            float v[7];
            int room;
            char *label;
            if (houseInt(&s, &room) || !(label = houseWord(&s)) || houseFloats(&s, v, 7)
                || gevrHouseAddBox(h, room, label, v[0], v[1], v[2], v[3], v[4], v[5], v[6]) < 0) goto fail;
        } else if (!strcmp(kind, "stair")) {
            if (stairRows || houseFloats(&s, stairHead, 4) || houseInt(&s, &stairNx) || houseInt(&s, &stairNz)
                || stairNx <= 0 || stairNz <= 0 || stairNx * stairNz > GEVR_HOUSE_STAIR_CELLS) goto fail;
            stairRows = stairNz;
        } else if (!strcmp(kind, "sy")) {
            int k;
            if (!stairRows) goto fail;
            for (k = 0; k < stairNx; k++) {
                char *w = houseWord(&s), *end;
                float *v = &stairY[(stairNz - stairRows) * stairNx + k];
                if (!w) goto fail;
                if (!strcmp(w, "-")) { *v = NAN; continue; }
                *v = strtof(w, &end);
                if (*end || !houseFinite(*v)) goto fail;
            }
            if (--stairRows == 0
                && gevrHouseAddStair(h, stairHead[0], stairHead[1], stairHead[2], stairHead[3], stairNx, stairNz, stairY) < 0)
                goto fail;
        } else if (!strcmp(kind, "mesh")) {
            if (verts || houseInt(&s, &meshVerts) || houseInt(&s, &meshIdx) || meshVerts <= 0
                || meshIdx < 3 || meshIdx % 3 || meshVerts > 4000000 || meshIdx > 12000000) goto fail;
            verts = (float *)malloc(sizeof(float) * 3 * (size_t)meshVerts);
            idx = (unsigned *)malloc(sizeof(unsigned) * (size_t)meshIdx);
            if (!verts || !idx) goto fail;
        } else if (!strcmp(kind, "v")) {
            if (!verts || gotVerts >= meshVerts || houseFloats(&s, verts + gotVerts * 3, 3)) goto fail;
            gotVerts++;
        } else if (!strcmp(kind, "t")) {
            int k, v;
            if (!idx || gotIdx + 3 > meshIdx) goto fail;
            for (k = 0; k < 3; k++) {
                if (houseInt(&s, &v) || v < 0 || v >= meshVerts) goto fail;
                idx[gotIdx++] = (unsigned)v;
            }
        }
        /* anything else: a later version's item, skipped */
    }
    if (!sawHeader || gotVerts != meshVerts || gotIdx != meshIdx || stairRows) goto fail;
    if (verts && gevrHouseAddMesh(h, verts, meshVerts, idx, meshIdx) < 0) goto fail;
    free(verts);
    free(idx);
    return 0;
fail:
    free(verts);
    free(idx);
    gevrHouseFree(h);
    return -1;
}

int gevrHouseSave(const GevrHouse *h, const char *path)
{
    FILE *f = fopen(path, "wb");
    int rc;
    if (!f) return -1;
    rc = gevrHouseWrite(h, f);
    if (fclose(f) != 0) rc = -1;
    return rc;
}

int gevrHouseLoad(GevrHouse *h, const char *path)
{
    FILE *f = fopen(path, "rb");
    int rc;
    if (!f) { gevrHouseFree(h); return -1; }
    rc = gevrHouseRead(h, f);
    fclose(f);
    return rc;
}

/* ---- questions ------------------------------------------------------------- */

int gevrHousePointInRoom(const GevrHouse *h, int room, float x, float z)
{
    const GevrHouseRoom *r;
    int i, j, inside = 0;
    if (room < 0 || room >= h->roomCount) return 0;
    r = &h->rooms[room];
    for (i = 0, j = r->polyCount - 1; i < r->polyCount; j = i++) {
        const float xi = r->poly[i][0], zi = r->poly[i][1], xj = r->poly[j][0], zj = r->poly[j][1];
        if ((zi > z) != (zj > z) && x < (xj - xi) * (z - zi) / (zj - zi) + xi) inside = !inside;
    }
    return inside;
}

int gevrHouseRoomAt(const GevrHouse *h, float x, float y, float z)
{
    int i, best = -1;
    for (i = 0; i < h->roomCount; i++) {
        /* the floor under the point: at most 25 cm above it (a foot on it), and the highest such */
        if (h->rooms[i].floorY > y + 0.25f || !gevrHousePointInRoom(h, i, x, z)) continue;
        if (best < 0 || h->rooms[i].floorY > h->rooms[best].floorY) best = i;
    }
    return best;
}

float gevrHouseRoomArea(const GevrHouse *h, int room)
{
    const GevrHouseRoom *r;
    float a = 0.0f;
    int i, j;
    if (room < 0 || room >= h->roomCount) return 0.0f;
    r = &h->rooms[room];
    for (i = 0, j = r->polyCount - 1; i < r->polyCount; j = i++)
        a += r->poly[j][0] * r->poly[i][1] - r->poly[i][0] * r->poly[j][1];
    return fabsf(a) * 0.5f;
}

int gevrHouseUsable(const GevrHouse *h)
{
    int r;
    for (r = 0; h && r < h->roomCount; r++)
        if (h->rooms[r].polyCount >= 3 && gevrHouseRoomArea(h, r) >= GEVR_HOUSE_MIN_FLOOR) return 1;
    return 0;
}

int gevrHouseFloorLevels(const GevrHouse *h, float *levels, int max)
{
    float ys[GEVR_HOUSE_MAX_ROOMS];
    int n = 0, i, j, out = 0;
    for (i = 0; i < h->roomCount; i++) ys[n++] = h->rooms[i].floorY;
    for (i = 1; i < n; i++) {   /* insertion sort, few rooms */
        const float v = ys[i];
        for (j = i; j > 0 && ys[j - 1] > v; j--) ys[j] = ys[j - 1];
        ys[j] = v;
    }
    for (i = 0; i < n;) {
        float sum = 0.0f;
        int k = i;
        while (k < n && ys[k] - ys[i] < 0.5f) sum += ys[k++];
        if (out < max) levels[out] = sum / (float)(k - i);
        out++;
        i = k;
    }
    return out < max ? out : max;
}

void gevrHouseDescribe(const GevrHouse *h, char *out, int size)
{
    float levels[GEVR_HOUSE_MAX_ROOMS];
    int doors = 0, windows = 0, breaches = 0, i, n;
    const int floors = gevrHouseFloorLevels(h, levels, GEVR_HOUSE_MAX_ROOMS);
    for (i = 0; i < h->openingCount; i++) {
        if (h->openings[i].kind == GEVR_HOUSE_WINDOW) windows++;
        else if (h->openings[i].kind == GEVR_HOUSE_BREACH) breaches++;
        else doors++;
    }
    n = snprintf(out, (size_t)size, "%d rooms on %d floors, %d walls, %d doors, %d windows, %d furniture, %d mesh triangles",
                 h->roomCount, floors, h->wallCount, doors, windows, h->boxCount, h->meshIdxCount / 3);
    if (breaches > 0 && n >= 0 && n < size) snprintf(out + n, (size_t)(size - n), ", %d breaches", breaches);
}

/* ---- the live scan ----------------------------------------------------------- */

static GevrHouse s_live;
static unsigned s_liveRevision;
static int s_scanRequested;

const GevrHouse *gevrHouseLive(void) { return &s_live; }
unsigned gevrHouseLiveRevision(void) { return s_liveRevision; }

/* the play space's frame now, and the one the live scan was taken in */
static GevrHouseFrame s_playFrame;
static GevrHouseFrame s_liveFrame;

void gevrHouseSetLive(const GevrHouse *h) { gevrHouseSetLiveTurned(h, 0.0f); }

void gevrHouseSetLiveTurned(const GevrHouse *h, float turnDeg)
{
    if (gevrHouseCopy(&s_live, h) == 0) {
        s_liveRevision++;
        s_liveFrame = s_playFrame;
        /* a house point is R(-yaw)(p - origin) in the frame's play space; turned by R(turn),
         * it is R(turn - yaw)(p - origin): the frame's yaw less the turn */
        s_liveFrame.yaw -= turnDeg;
    }
}

static void frameRotate(float yawDeg, const float in[3], float out[3])
{
    const float a = yawDeg * 0.017453292f, c = cosf(a), s = sinf(a);
    const float x = in[0], z = in[2];
    out[0] = c * x + s * z;
    out[1] = in[1];
    out[2] = -s * x + c * z;
}

void gevrHouseFrameApply(const GevrHouseFrame *f, const float in[3], float out[3])
{
    float r[3];
    frameRotate(f->yaw, in, r);
    out[0] = f->x + r[0];
    out[1] = f->y + r[1];
    out[2] = f->z + r[2];
}

void gevrHouseFrameUnapply(const GevrHouseFrame *f, const float in[3], float out[3])
{
    const float d[3] = { in[0] - f->x, in[1] - f->y, in[2] - f->z };
    frameRotate(-f->yaw, d, out);
}

void gevrHouseFrameThen(GevrHouseFrame *f, const GevrHouseFrame *step)
{
    const float t[3] = { step->x, step->y, step->z };
    float r[3];
    frameRotate(f->yaw, t, r);
    f->x += r[0];
    f->y += r[1];
    f->z += r[2];
    f->yaw = fmodf(f->yaw + step->yaw, 360.0f);
}

void gevrHousePlaySpaceMoved(float yawDeg, float x, float y, float z)
{
    const GevrHouseFrame step = { yawDeg, x, y, z };
    gevrHouseFrameThen(&s_playFrame, &step);
}

int gevrHouseMoveTaken(int own, long long at, const long long *ownAt, int n)
{
    int i;
    if (own) return 1;
    for (i = 0; i < n; i++) if (ownAt[i] == at) return 0;
    return 1;
}

float gevrHouseYawOf(float dx, float dz)
{
    /* frameRotate(yaw) takes +X to (cos, 0, -sin). libm's double atan2: the game's own atan2f
     * replaces libm's in the linked game (src/game/math_atan2f.c, 0..2pi) */
    return (float)(atan2(-(double)dz, (double)dx) * 57.29577951308232);
}

static float frameWrap(float deg)
{
    deg = fmodf(deg, 360.0f);
    if (deg > 180.0f) deg -= 360.0f;
    if (deg < -180.0f) deg += 360.0f;
    return deg;
}

void gevrHouseFrameFromAnchor(const GevrHouseFrame *ref, const float refPos[3], float refYaw,
                              const float nowPos[3], float nowYaw, GevrHouseFrame *out)
{
    /* the anchor stays put, so a point q of the play space now is, in the play space of
     * ref's time, refPos + R(refYaw - nowYaw)(q - nowPos) */
    GevrHouseFrame step;
    float r[3];
    step.yaw = frameWrap(refYaw - nowYaw);
    frameRotate(step.yaw, nowPos, r);
    step.x = refPos[0] - r[0];
    step.y = refPos[1] - r[1];
    step.z = refPos[2] - r[2];
    *out = *ref;
    gevrHouseFrameThen(out, &step);
    out->yaw = frameWrap(out->yaw);
}

int gevrHouseFrameDiffers(const GevrHouseFrame *a, const GevrHouseFrame *b)
{
    const float dx = a->x - b->x, dy = a->y - b->y, dz = a->z - b->z;
    return fabsf(frameWrap(a->yaw - b->yaw)) > GEVR_HOUSE_FRAME_DEG
        || dx * dx + dy * dy + dz * dz > GEVR_HOUSE_FRAME_M * GEVR_HOUSE_FRAME_M;
}

void gevrHouseSetPlayFrame(const GevrHouseFrame *f) { s_playFrame = *f; }

const GevrHouseFrame *gevrHousePlayFrame(void) { return &s_playFrame; }
const GevrHouseFrame *gevrHouseLiveFrame(void) { return &s_liveFrame; }

void gevrHousePlayToScan(const GevrHouseFrame *scan, const float play[3], float house[3])
{
    float first[3];
    gevrHouseFrameApply(&s_playFrame, play, first);
    gevrHouseFrameUnapply(scan, first, house);
}

void gevrHouseScanToPlay(const GevrHouseFrame *scan, const float house[3], float play[3])
{
    float first[3];
    gevrHouseFrameApply(scan, house, first);
    gevrHouseFrameUnapply(&s_playFrame, first, play);
}

float gevrHousePlayToScanYaw(const GevrHouseFrame *scan) { return s_playFrame.yaw - scan->yaw; }

void gevrHouseRequestScan(void) { s_scanRequested = 1; }
int  gevrHouseScanRequested(void) { return s_scanRequested; }

static int s_rescanWanted, s_rescanSupported;
void gevrHouseRequestRescan(int on) { s_rescanWanted = on != 0; }
int  gevrHouseRescanPending(void) { return s_rescanWanted; }
int  gevrHouseTakeRescan(void) { const int w = s_rescanWanted; s_rescanWanted = 0; return w; }
void gevrHouseSetRescanSupported(int on) { s_rescanSupported = on != 0; }
int  gevrHouseRescanSupported(void) { return s_rescanSupported; }
