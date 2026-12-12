/* port/src/gevr_photo.c on its own (test_photo.py builds and drives it):
 *   photo_native decode IN OUT.png   the picture as the game reads it, written back
 *   photo_native seat DIR            the line-up and the seat's file in DIR, then GE32's
 *                                    line-up: the fit, its marks, Size, Turn, Mirror, the kept
 *                                    picture and fit, the live photos
 *   photo_native faces DIR           the saved faces: the old seat files made faces once the
 *                                    settings are read, new, choose, rename, delete, all used */
#include <stdarg.h>
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#endif

#include "gevr_photo.h"
/* the module's decodes counted: a peer's photo is checked before any */
#include "external/stb_image.h"
static s32 s_decodes;
static stbi_uc *countedLoad(const stbi_uc *b, int n, int *w, int *h, int *c, int r)
{
    s_decodes++;
    return stbi_load_from_memory(b, n, w, h, c, r);
}
#define stbi_load_from_memory countedLoad
#include "../src/gevr_photo.c"
#undef stbi_load_from_memory
/* the decoder, as ext_tex.c builds it in the game */
#define STB_IMAGE_IMPLEMENTATION
#include "external/stb_image.h"

static char s_dir[512];
static s32 s_fails;

/* vr_settings.cpp's, as the game has them */
char VrFaceName[GEVR_FACES][GEVR_FACE_NAME];
int VrFaceChr[GEVR_FACES], VrFaceOutfit[GEVR_FACES], VrFaceHead[GEVR_FACES], VrFaceHands[GEVR_FACES];
int VrSeatFace[GEVR_PHOTO_SEATS] = { -1, -1, -1, -1 };
int VrMpChr, VrGuestChr[3] = { 1, 2, 3 };
int VrMpOutfit[4], VrMpHead[4], VrMpHands[4];
char VrPlayerName[16], VrGuestName[3][16];
static s32 s_loaded = 1;
static s32 s_saves;
int vrSettingsLoaded(void) { return s_loaded; }
void vrSettingsSave(void) { s_saves++; }

const char *fsFullPath(const char *rel)
{
    static char out[4][600];
    static s32 k;
    char *p = out[k++ & 3];

    snprintf(p, 600, "%s/%s", s_dir, strncmp(rel, "$S/", 3) == 0 ? rel + 3 : rel);
    return p;
}

s32 fsCreateDir(const char *path)
{
#ifdef _WIN32
    return _mkdir(fsFullPath(path));
#else
    return mkdir(fsFullPath(path), 0777);
#endif
}

void sysLogPrintf(s32 level, const char *fmt, ...)
{
    va_list ap;

    (void)level;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    printf("\n");
}

static void check(const char *name, s32 ok)
{
    printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    if (!ok) s_fails++;
}

static s32 exists(const char *rel)
{
    FILE *f = fopen(fsFullPath(rel), "rb");

    if (f) fclose(f);
    return f != NULL;
}

static s32 seatTests(void)
{
    GevrImage src;
    u8 half[GEVR_PHOTO_SIZE * GEVR_PHOTO_SIZE * 4];
    f32 cx;
    f32 cy;
    f32 span;
    s32 x;
    s32 y;

    /* a 400 x 200 picture: red rises left to right, green top to bottom */
    src.w = 400;
    src.h = 200;
    src.rgba = malloc(400 * 200 * 4);
    for (y = 0; y < 200; y++)
        for (x = 0; x < 400; x++)
        {
            u8 *p = src.rgba + ((size_t)y * 400 + x) * 4;
            p[0] = (u8)(x * 255 / 399);
            p[1] = (u8)(y * 255 / 199);
            p[2] = 40;
            p[3] = 255;
        }
    gevrPhotoFit(&src, &cx, &cy, &span);
    check("a. the line-up starts centred, the short side across", cx == 200 && cy == 100 && span == 200);
    gevrPhotoCrop(&src, cx, cy, span, half, GEVR_PHOTO_SIZE * 4);
    /* the middle 200 of 400: red from about 64 to 191 across, green 0 to 255 down */
    check("a. the crop is the middle square", abs(half[0] - 64) <= 3 && abs(half[(GEVR_PHOTO_SIZE - 1) * 4] - 191) <= 3
                                                  && half[1] <= 3 && half[((GEVR_PHOTO_SIZE - 1) * GEVR_PHOTO_SIZE) * 4 + 1] >= 252);
    check("a. a set photo is opaque", half[3] == 255 && half[sizeof(half) - 1] == 255);
    gevrPhotoCrop(&src, 0, 0, 100, half, GEVR_PHOTO_SIZE * 4);
    check("a. beyond the picture's edge: its edge pixels", half[0] == 0 && half[1] == 0 && half[3] == 255);
    gevrPhotoCrop(&src, NAN, NAN, 100, half, GEVR_PHOTO_SIZE * 4);
    check("a. a centre that is no number reads the picture's corner, not past it", half[0] == 0 && half[1] == 0 && half[3] == 255);
    gevrPhotoCrop(&src, 200, 100, 50, half, GEVR_PHOTO_SIZE * 4);
    check("a. zoomed in: a narrower span of red", abs(half[0] - 175 * 255 / 399) <= 2 && abs(half[(GEVR_PHOTO_SIZE - 1) * 4] - 224 * 255 / 399) <= 2);

    check("b. no file: no photos", gevrPhotoSeat(1) == NULL && !gevrPhotoHas(1, GEVR_PHOTO_FRONT));
    {
        const u32 v0 = gevrPhotoVersion(1);

        gevrPhotoCrop(&src, cx, cy, span, half, GEVR_PHOTO_SIZE * 4);
        check("b. the front is set and saved, in a new face the seat wears",
              gevrPhotoSet(1, GEVR_PHOTO_FRONT, half, GEVR_PHOTO_SIZE * 4) && exists("$S/photos/face0.png")
              && gevrFaceOfSeat(1) == 0 && strcmp(gevrFaceName(0), "Face 1") == 0);
        check("b. the version moves", gevrPhotoVersion(1) != v0);
        check("b. front, no side", gevrPhotoHas(1, GEVR_PHOTO_FRONT) && !gevrPhotoHas(1, GEVR_PHOTO_SIDE));
    }
    gevrPhotoReload();
    {
        const u8 *px = gevrPhotoSeat(1);

        check("b. read back from the file: the left half is the crop, the right clear",
              px && memcmp(px, half, GEVR_PHOTO_SIZE * 4) == 0 && px[(GEVR_PHOTO_SIZE + 5) * 4 + 3] == 0);
    }
    check("c. the side is set too", gevrPhotoSet(1, GEVR_PHOTO_SIDE, half, GEVR_PHOTO_SIZE * 4)
                                       && gevrPhotoHas(1, GEVR_PHOTO_SIDE) && gevrPhotoHas(1, GEVR_PHOTO_FRONT));
    check("c. other seats untouched", gevrPhotoSeat(0) == NULL && gevrFaceOfSeat(0) == -1 && gevrFaceCount() == 1);
    gevrPhotoSet(1, GEVR_PHOTO_FRONT, NULL, 0);
    check("d. the front cleared, the side kept", !gevrPhotoHas(1, GEVR_PHOTO_FRONT) && gevrPhotoHas(1, GEVR_PHOTO_SIDE)
                                                   && exists("$S/photos/face0.png"));
    gevrPhotoSet(1, GEVR_PHOTO_SIDE, NULL, 0);
    check("d. both cleared: no file, the face kept", gevrPhotoSeat(1) == NULL && !exists("$S/photos/face0.png")
                                                      && gevrFaceOfSeat(1) == 0);
    gevrPhotoReload();
    check("d. and none after a reread", gevrPhotoSeat(1) == NULL);
    gevrImageFree(&src);
    return s_fails;
}

/* a mark where a fit puts the cut's point t: the picture's 0..1 */
static void markAt(const GevrImage *img, f32 cx, f32 cy, f32 span, f32 turn, s32 mirror, f32 tu, f32 tv, f32 *u, f32 *v)
{
    const f32 a = turn * (3.14159265f / 180.0f);
    const f32 lx = (tu - 0.5f) * span * (mirror ? -1.0f : 1.0f);
    const f32 ly = (tv - 0.5f) * span;

    *u = (cx + cosf(a) * lx - sinf(a) * ly) / img->w;
    *v = (cy + sinf(a) * lx + cosf(a) * ly) / img->h;
}

static s32 near(f32 a, f32 b, f32 within)
{
    return a > b - within && a < b + within;
}

/* GE32's line-up (gevrPhotoFitMarks, Size, Turn, Mirror, the kept picture and fit) */
static s32 lineupTests(void)
{
    GevrImage img;
    GevrPhotoFit fit;
    GevrPhotoFit back;
    u8 half[GEVR_PHOTO_SIZE * GEVR_PHOTO_SIZE * 4];
    char text[512];
    s32 w;
    s32 h;
    u32 cut;
    s32 i;
    s32 x;
    s32 y;

    /* 400 x 300: red on the left half, blue on the right */
    img.w = 400;
    img.h = 300;
    img.rgba = malloc(400 * 300 * 4);
    for (y = 0; y < 300; y++)
        for (x = 0; x < 400; x++)
        {
            u8 *p = img.rgba + ((size_t)y * 400 + x) * 4;
            p[0] = x < 200 ? 220 : 20;
            p[1] = 20;
            p[2] = x < 200 ? 20 : 220;
            p[3] = 255;
        }

    gevrPhotoFitStart(&img, GEVR_PHOTO_FRONT, &fit);
    check("e. a picture starts at Size 100 (its height across), no turn", gevrPhotoFitSize(&img, GEVR_PHOTO_FRONT, &fit) == 100
                                                                         && fit.span == 300 && gevrPhotoFitTurn(&fit) == 0);
    gevrPhotoFitStart(&img, GEVR_PHOTO_SIDE, &fit);
    check("e. the side's Size 100 is 1.15 times its height (GE32's)", near(fit.span, 300 / 1.15f, 0.01f));
    gevrPhotoFitScale(&img, GEVR_PHOTO_SIDE, &fit, GEVR_PHOTO_SIZE_STEP);
    check("e. a step of Size is 4%", gevrPhotoFitSize(&img, GEVR_PHOTO_SIDE, &fit) == 104);
    for (i = 0; i < 200; i++) gevrPhotoFitScale(&img, GEVR_PHOTO_SIDE, &fit, GEVR_PHOTO_SIZE_STEP);
    check("e. Size stops at 800", gevrPhotoFitSize(&img, GEVR_PHOTO_SIDE, &fit) == GEVR_PHOTO_SIZE_MAX);

    /* the front's points where a fit 180 across, turned 12, would take the targets: the fit back */
    memset(&fit, 0, sizeof(fit));
    for (i = 0; i < GEVR_PHOTO_MARKS; i++)
    {
        f32 tu;
        f32 tv;

        gevrPhotoMarkTarget(GEVR_PHOTO_FRONT, i, &tu, &tv);
        markAt(&img, 210, 140, 180, 12, 0, tu, tv, &fit.mark[i][0], &fit.mark[i][1]);
    }
    fit.marks = GEVR_PHOTO_MARKS;
    check("f. the front's points fit it: where, how big, turned", gevrPhotoFitMarks(&img, GEVR_PHOTO_FRONT, &fit)
          && near(fit.cx, 210, 0.1f) && near(fit.cy, 140, 0.1f) && near(fit.span, 180, 0.1f) && near(fit.turn, 12, 0.05f)
          && !fit.mirror && gevrPhotoFitTurn(&fit) == 12);
    {
        /* the eyes clicked right one first: the same fit */
        GevrPhotoFit swapped = fit;

        swapped.mark[0][0] = fit.mark[1][0];
        swapped.mark[0][1] = fit.mark[1][1];
        swapped.mark[1][0] = fit.mark[0][0];
        swapped.mark[1][1] = fit.mark[0][1];
        check("f. the eyes in either order", gevrPhotoFitMarks(&img, GEVR_PHOTO_FRONT, &swapped)
                                             && near(swapped.turn, 12, 0.05f) && near(swapped.span, 180, 0.1f));
    }
    /* the side's looking right (the nose right of the ear): mirrored */
    memset(&fit, 0, sizeof(fit));
    for (i = 0; i < GEVR_PHOTO_MARKS_SIDE; i++)
    {
        f32 tu;
        f32 tv;

        gevrPhotoMarkTarget(GEVR_PHOTO_SIDE, i, &tu, &tv);
        markAt(&img, 200, 150, 160, -5, 1, tu, tv, &fit.mark[i][0], &fit.mark[i][1]);
    }
    fit.marks = GEVR_PHOTO_MARKS_SIDE;
    check("f. a side looking right fits mirrored", gevrPhotoFitMarks(&img, GEVR_PHOTO_SIDE, &fit) && fit.mirror
          && near(fit.cx, 200, 0.1f) && near(fit.span, 160, 0.1f) && near(fit.turn, -5, 0.05f));
    fit.marks = 1;
    check("f. too few points fit nothing", !gevrPhotoFitMarks(&img, GEVR_PHOTO_SIDE, &fit));

    /* the cut: turned half round, or mirrored, the left is the picture's right */
    gevrPhotoFitStart(&img, GEVR_PHOTO_FRONT, &fit);
    gevrPhotoCropFit(&img, &fit, half, GEVR_PHOTO_SIZE * 4, 0);
    check("g. unturned: red left, blue right", half[0] > 200 && half[(GEVR_PHOTO_SIZE - 1) * 4 + 2] > 200);
    fit.turn = 180;
    gevrPhotoCropFit(&img, &fit, half, GEVR_PHOTO_SIZE * 4, 0);
    check("g. turned 180: blue left", half[2] > 200 && half[(GEVR_PHOTO_SIZE - 1) * 4] > 200);
    fit.turn = 0;
    fit.mirror = 1;
    gevrPhotoCropFit(&img, &fit, half, GEVR_PHOTO_SIZE * 4, 1);
    check("g. mirrored: blue left", half[2] > 200 && half[(GEVR_PHOTO_SIZE - 1) * 4] > 200);

    /* the fit as text and back */
    fit.marks = 2;
    fit.mark[1][0] = 0.25f;
    fit.mark[1][1] = 0.75f;
    check("h. the fit as text and back", gevrPhotoFitWrite(&fit, 400, 300, 1234567u, text, sizeof(text))
          && gevrPhotoFitRead(text, &back, &w, &h, &cut) && w == 400 && h == 300 && cut == 1234567u
          && back.mirror == 1 && near(back.span, fit.span, 0.01f) && back.marks == 2 && near(back.mark[1][1], 0.75f, 0.0001f));
    check("h. not a fit: refused", !gevrPhotoFitRead("gevr photo fit 9\n", &back, &w, &h, &cut));
    check("h. a fit file's nan and inf refused (the crop makes them pixel indices)",
          !gevrPhotoFitRead("gevr photo fit 1\npicture 400 300\ncentre nan 10\nspan 50\nturn 0\nmirror 0\ncut 1\nmarks 0\n",
                            &back, &w, &h, &cut)
          && !gevrPhotoFitRead("gevr photo fit 1\npicture 400 300\ncentre 10 10\nspan inf\nturn 0\nmirror 0\ncut 1\nmarks 0\n",
                               &back, &w, &h, &cut)
          && !gevrPhotoFitRead("gevr photo fit 1\npicture 400 300\ncentre 10 10\nspan 50\nturn 0\nmirror 0\ncut 1\nmarks 1 nan 0.5\n",
                               &back, &w, &h, &cut));

    /* the page: a picture opened for seat 3's front, turned, kept; Line up opens it again */
    gevrPngWrite(fsFullPath("$S/pic.png"), img.rgba, img.w, img.h);
    gevrPhotoLineupFor(2, GEVR_PHOTO_FRONT);
    check("i. a picture opens for the line-up", gevrPhotoLineupOpen(fsFullPath("$S/pic.png")) && gevrPhotoLineupSize() == 100);
    {
        const s32 live = gevrPhotoLineupLive();
        const u32 v0 = gevrPhotoVersion(GEVR_PHOTO_LIVE);
        const u8 *px;

        check("j. the live photos: the seat's with the half as it stands", live == GEVR_PHOTO_LIVE
              && (px = gevrPhotoSeat(GEVR_PHOTO_LIVE)) != NULL && px[0] > 200 && px[3] == 255 && !gevrPhotoHas(GEVR_PHOTO_LIVE, GEVR_PHOTO_SIDE));
        gevrPhotoLineupTurnBy(180);
        gevrPhotoLineupLive();
        gevrPhotoLineupLive();   /* made at most every other call */
        px = gevrPhotoSeat(GEVR_PHOTO_LIVE);
        check("j. a turn makes them again (a new version)", gevrPhotoVersion(GEVR_PHOTO_LIVE) != v0 && px && px[2] > 200);
    }
    gevrPhotoLineupTurnBy(-170);
    gevrPhotoLineupZoom(GEVR_PHOTO_SIZE_STEP);
    check("i. Turn and Size as the page shows them", gevrPhotoLineupTurn() == 10 && gevrPhotoLineupSize() == 104);
    check("i. Done keeps the cut, the picture and the fit beside it", gevrPhotoLineupKeep(2, GEVR_PHOTO_FRONT)
          && exists("$S/photos/face1.png") && exists("$S/photos/face1-front.jpg") && exists("$S/photos/face1-front.txt"));
    gevrPhotoLineupClose();
    check("j. closed, no live photos", gevrPhotoSeat(GEVR_PHOTO_LIVE) == NULL);
    gevrPhotoReload();
    check("i. Line up opens the kept picture with its fit", gevrPhotoLineupOpenKept(2, GEVR_PHOTO_FRONT)
          && gevrPhotoLineupTurn() == 10 && gevrPhotoLineupSize() == 104);
    {
        s32 pw;
        s32 ph;

        gevrPhotoLineupPicture(&pw, &ph);
        check("i. its picture as it was picked", pw == 400 && ph == 300);
    }
    check("i. no side photo: nothing to line up", !gevrPhotoLineupOpenKept(2, GEVR_PHOTO_SIDE));
    gevrPhotoLineupClose();
    /* the cut changed elsewhere (a sync brought another device's): its own cut is lined up */
    memset(half, 90, sizeof(half));
    gevrPhotoSet(2, GEVR_PHOTO_FRONT, half, GEVR_PHOTO_SIZE * 4);
    {
        s32 pw;
        s32 ph;

        check("i. a cut not lined up here opens as itself", gevrPhotoLineupOpenKept(2, GEVR_PHOTO_FRONT)
              && gevrPhotoLineupSize() == 100 && gevrPhotoLineupTurn() == 0);
        gevrPhotoLineupPicture(&pw, &ph);
        check("i. the picture is the cut", pw == GEVR_PHOTO_SIZE && ph == GEVR_PHOTO_SIZE);
    }
    gevrPhotoLineupClose();
    gevrPhotoSet(2, GEVR_PHOTO_FRONT, NULL, 0);
    check("i. the photo removed: its picture and fit go too", !exists("$S/photos/face1-front.jpg")
          && !exists("$S/photos/face1-front.txt") && !exists("$S/photos/face1.png"));
    gevrImageFree(&img);
    return s_fails;
}

static void writeFile(const char *rel, const char *text)
{
    FILE *f = fopen(fsFullPath(rel), "wb");

    if (f)
    {
        fputs(text, f);
        fclose(f);
    }
}

/* a cut, the front one grey, the side clear */
static void cutWrite(const char *rel, u8 grey)
{
    static u8 px[GEVR_PHOTO_W * GEVR_PHOTO_H * 4];
    s32 y;

    memset(px, 0, sizeof(px));
    for (y = 0; y < GEVR_PHOTO_H; y++) memset(px + (size_t)y * GEVR_PHOTO_W * 4, grey, GEVR_PHOTO_SIZE * 4);
    gevrPngWrite(fsFullPath(rel), px, GEVR_PHOTO_W, GEVR_PHOTO_H);
}

static s32 faceTests(void)
{
    char path[600];
    const u8 *px;
    s32 i;

    fsCreateDir("$S/photos");
    /* a face already (another device's migration came first: its cut is player 3's) */
    snprintf(VrFaceName[0], GEVR_FACE_NAME, "Old");
    cutWrite("$S/photos/face0.png", 40);
    snprintf(VrFaceName[4], GEVR_FACE_NAME, "Same");
    cutWrite("$S/photos/face4.png", 120);
    VrFaceChr[4] = 7;
    VrFaceOutfit[4] = 9;
    VrFaceHead[4] = 0;
    VrFaceHands[4] = 3;
    /* the old seat files: player 1's with its line-up's picture and fit, player 3's */
    cutWrite("$S/photos/player1.png", 200);
    writeFile("$S/photos/player1-front.jpg", "picture");
    writeFile("$S/photos/player1-front.txt", "fit");
    cutWrite("$S/photos/player3.png", 120);
    snprintf(VrPlayerName, sizeof(VrPlayerName), "Bond");
    VrMpChr = 2;
    VrMpOutfit[0] = 3;
    VrMpHead[0] = 5;

    s_loaded = 0;
    check("k. before the settings are read: nothing made", gevrPhotoSeat(0) == NULL && exists("$S/photos/player1.png")
                                                              && gevrFaceCount() == 2 && s_saves == 0);
    s_loaded = 1;
    gevrPhotoReload();
    px = gevrPhotoSeat(0);
    check("k. then player 1's photos are a face in the first free place, the seat wearing it",
          gevrFaceOfSeat(0) == 1 && exists("$S/photos/face1.png") && !exists("$S/photos/player1.png") && px && px[0] == 200);
    check("k. named and dressed as the seat", strcmp(gevrFaceName(1), "Bond") == 0 && VrFaceChr[1] == 2
                                                 && VrFaceOutfit[1] == 3 && VrFaceHead[1] == 5);
    check("k. its line-up's picture and fit go with it", exists("$S/photos/face1-front.jpg") && exists("$S/photos/face1-front.txt")
                                                           && !exists("$S/photos/player1-front.jpg"));
    check("k. a cut some face has already is that face", gevrFaceOfSeat(2) == 4 && !exists("$S/photos/player3.png")
                                                          && gevrFaceCount() == 3);
    check("k. the settings saved", s_saves > 0);

    check("l. a face's cut path", gevrFacePath(1, path, sizeof(path)) && strstr(path, "photos/face1.png") != NULL);
    check("l. none for a free place", !gevrFacePath(2, path, sizeof(path)) && path[0] == '\0');
    {
        s32 chr;
        s32 outfit;
        s32 head;

        check("l. its look", gevrFaceLook(1, &chr, &outfit, &head) && chr == 2 && outfit == 3 && head == 5
                             && !gevrFaceLook(2, &chr, &outfit, &head));
    }

    /* a cut left in a free place (another device's face, its name not here yet) is taken last */
    cutWrite("$S/photos/face2.png", 77);
    check("m. a new face: a free place with no cut, the seat's name, no photos", gevrFaceNew(1) == 3
          && gevrFaceOfSeat(1) == 3 && strcmp(gevrFaceName(3), "Face 4") == 0 && gevrPhotoSeat(1) == NULL
          && !gevrFacePath(3, path, sizeof(path)) && exists("$S/photos/face2.png"));

    gevrFaceChoose(0, 4);
    px = gevrPhotoSeat(0);
    check("n. a face chosen: its photos and its look on the seat", gevrFaceOfSeat(0) == 4 && px && px[0] == 120
          && VrMpChr == 7 && VrMpOutfit[0] == 9 && VrMpHead[0] == 0 && VrMpHands[0] == 3 && gevrFaceHands(4) == 3);
    gevrFaceChoose(0, 6);
    check("n. a free place is no face", gevrFaceOfSeat(0) == -1 && gevrPhotoSeat(0) == NULL);
    gevrFaceChoose(0, 4);
    {
        /* couch co-op: players 1 and 3 wear face 4; player 1 lines up a new front */
        static u8 front[GEVR_PHOTO_SIZE * GEVR_PHOTO_SIZE * 4];
        u32 v3;
        const u8 *p3;

        p3 = gevrPhotoSeat(2);
        v3 = gevrPhotoVersion(2);
        memset(front, 33, sizeof(front));
        check("n2. two seats wear one face", gevrFaceOfSeat(2) == 4 && p3 && p3[0] == 120);
        gevrPhotoSet(0, GEVR_PHOTO_FRONT, front, GEVR_PHOTO_SIZE * 4);
        p3 = gevrPhotoSeat(2);
        check("n2. one seat's new photo is the other's too (no stale cached pixels)",
              p3 && p3[0] == 33 && gevrPhotoVersion(2) != v3 && gevrPhotoSeat(0) && gevrPhotoSeat(0)[0] == 33);
        gevrPhotoSet(0, GEVR_PHOTO_FRONT, NULL, 0);
        gevrPhotoSet(0, GEVR_PHOTO_SIDE, NULL, 0);
        check("n2. and its removal", gevrPhotoSeat(2) == NULL && gevrPhotoSeat(0) == NULL);
    }

    gevrFaceRename(4, "  Sam\n  ");
    check("o. renamed, its ends trimmed", strcmp(gevrFaceName(4), "Sam") == 0);
    gevrFaceRename(4, "   ");
    check("o. an empty name changes nothing", strcmp(gevrFaceName(4), "Sam") == 0);

    VrMpOutfit[0] = 12;
    VrMpHands[0] = 5;
    gevrFaceLookChanged(0);
    check("p. the look the seat changes stays on its face", VrFaceOutfit[4] == 12 && VrFaceHands[4] == 5);

    gevrFaceDelete(4);
    check("q. deleted: its cut, name and look gone, no seat wears it", !exists("$S/photos/face4.png") && !gevrFaceUsed(4)
          && !VrFaceHands[4] && !gevrFaceHands(4)
          && gevrFaceOfSeat(0) == -1 && gevrFaceOfSeat(2) == -1 && gevrPhotoSeat(0) == NULL && gevrPhotoSeat(2) == NULL);

    {
        /* a face worn by two seats, its photo read, deleted, and a new face made in its
         * place at once: the new one has no photo on either seat (none was read between) */
        static u8 front[GEVR_PHOTO_SIZE * GEVR_PHOTO_SIZE * 4];
        const s32 f = gevrFaceNew(0);
        s32 again;

        memset(front, 44, sizeof(front));
        gevrFaceChoose(2, f);
        gevrPhotoSet(0, GEVR_PHOTO_FRONT, front, GEVR_PHOTO_SIZE * 4);
        check("q2. a new face's photo on both seats wearing it", f >= 0 && gevrPhotoSeat(0) && gevrPhotoSeat(0)[0] == 44
              && gevrPhotoSeat(2) && gevrPhotoSeat(2)[0] == 44);
        gevrFaceDelete(f);
        again = gevrFaceNew(0);
        gevrFaceChoose(2, again);
        check("q2. deleted and a new face made in its place: no old photo on either seat", again == f
              && gevrPhotoSeat(0) == NULL && !gevrPhotoHas(0, GEVR_PHOTO_FRONT)
              && gevrPhotoSeat(2) == NULL && !gevrPhotoHas(2, GEVR_PHOTO_FRONT));
        gevrFaceDelete(again);
    }

    for (i = 0; gevrFaceCount() < GEVR_FACES && i < GEVR_FACES; i++) gevrFaceNew(3);
    check("r. the cut left in a free place went last", gevrFaceUsed(2) && !exists("$S/photos/face2.png"));
    {
        u8 half[GEVR_PHOTO_SIZE * GEVR_PHOTO_SIZE * 4];

        memset(half, 255, sizeof(half));
        check("r. all ten used: no new face, and no photo for a seat wearing none", gevrFaceNew(0) == -1
              && !gevrPhotoSet(0, GEVR_PHOTO_FRONT, half, GEVR_PHOTO_SIZE * 4) && gevrFaceOfSeat(0) == -1);
    }
    return s_fails;
}

int main(int argc, char **argv)
{
    if (argc == 4 && strcmp(argv[1], "decode") == 0)
    {
        GevrImage img;

        if (!gevrPhotoDecodeFile(argv[2], &img))
        {
            printf("FAIL decode %s\n", argv[2]);
            return 1;
        }
        printf("decoded %dx%d\n", img.w, img.h);
        return gevrPngWrite(argv[3], img.rgba, img.w, img.h) ? 0 : 1;
    }
    if (argc == 4 && strcmp(argv[1], "decodelist") == 0)
    {
        /* decode, the picture's path read from LIST as UTF-8 (a picker's, pcNarrow): Windows'
         * argv is the ANSI code page, where a folder named in Japanese has no spelling */
        char path[1024] = "";
        FILE *list = fopen(argv[2], "rb");
        GevrImage img;
        size_t n = list ? fread(path, 1, sizeof(path) - 1, list) : 0;

        if (list) fclose(list);
        path[n] = '\0';
        if (!gevrPhotoDecodeFile(path, &img))
        {
            printf("FAIL decode (from the list)\n");
            return 1;
        }
        printf("decoded %dx%d\n", img.w, img.h);
        return gevrPngWrite(argv[3], img.rgba, img.w, img.h) ? 0 : 1;
    }
    if (argc == 4 && strcmp(argv[1], "peer") == 0)
    {
        /* a peer's packed photo as it arrived: set (1) or refused (0), and the decodes it took */
        FILE *f = fopen(argv[2], "rb");
        static u8 data[1 << 20];
        const s32 size = f ? (s32)fread(data, 1, sizeof(data), f) : 0;
        s32 set;

        if (f) fclose(f);
        set = gevrPhotoOtherSet(2, data, size, (u8)atoi(argv[3]));
        printf("set=%d decodes=%d\n", set, s_decodes);
        return set ? 0 : 1;
    }
    if (argc == 3 && strcmp(argv[1], "seat") == 0)
    {
        snprintf(s_dir, sizeof(s_dir), "%s", argv[2]);
        return seatTests() || lineupTests() ? 1 : 0;
    }
    if (argc == 3 && strcmp(argv[1], "faces") == 0)
    {
        snprintf(s_dir, sizeof(s_dir), "%s", argv[2]);
        return faceTests() ? 1 : 0;
    }
    printf("usage: photo_native decode IN OUT | seat DIR | faces DIR\n");
    return 2;
}
