/* port/src/gevr_photo.c on its own (test_photo.py builds and drives it):
 *   photo_native decode IN OUT.png   the picture as the game reads it, written back
 *   photo_native seat DIR            the line-up and the seat's file in DIR */
#include <stdarg.h>
#include <stdio.h>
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
        return seatTests() ? 1 : 0;
    }
    printf("usage: photo_native decode IN OUT | seat DIR\n");
    return 2;
}
