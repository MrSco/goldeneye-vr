/* port/src/gevr_photo.c on its own (test_photo.py builds and drives it):
 *   photo_native decode IN OUT.png   the picture as the game reads it, written back
 *   photo_native seat DIR            the line-up and the seat's file in DIR, then GE32's
 *                                    line-up: the fit, its marks, Size, Turn, Mirror, the kept
 *                                    picture and fit, the live photos */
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
    gevrPhotoCrop(&src, 200, 100, 50, half, GEVR_PHOTO_SIZE * 4);
    check("a. zoomed in: a narrower span of red", abs(half[0] - 175 * 255 / 399) <= 2 && abs(half[(GEVR_PHOTO_SIZE - 1) * 4] - 224 * 255 / 399) <= 2);

    check("b. no file: no photos", gevrPhotoSeat(1) == NULL && !gevrPhotoHas(1, GEVR_PHOTO_FRONT));
    {
        const u32 v0 = gevrPhotoVersion(1);

        gevrPhotoCrop(&src, cx, cy, span, half, GEVR_PHOTO_SIZE * 4);
        check("b. the front is set and saved", gevrPhotoSet(1, GEVR_PHOTO_FRONT, half, GEVR_PHOTO_SIZE * 4)
                                                 && exists("$S/photos/player2.png"));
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
    check("c. other seats untouched", gevrPhotoSeat(0) == NULL && !exists("$S/photos/player1.png"));
    gevrPhotoSet(1, GEVR_PHOTO_FRONT, NULL, 0);
    check("d. the front cleared, the side kept", !gevrPhotoHas(1, GEVR_PHOTO_FRONT) && gevrPhotoHas(1, GEVR_PHOTO_SIDE)
                                                   && exists("$S/photos/player2.png"));
    gevrPhotoSet(1, GEVR_PHOTO_SIDE, NULL, 0);
    check("d. both cleared: no file", gevrPhotoSeat(1) == NULL && !exists("$S/photos/player2.png"));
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
          && exists("$S/photos/player3.png") && exists("$S/photos/player3-front.jpg") && exists("$S/photos/player3-front.txt"));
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
    check("i. the photo removed: its picture and fit go too", !exists("$S/photos/player3-front.jpg")
          && !exists("$S/photos/player3-front.txt") && !exists("$S/photos/player3.png"));
    gevrImageFree(&img);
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
    printf("usage: photo_native decode IN OUT | seat DIR\n");
    return 2;
}
