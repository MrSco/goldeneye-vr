/*
 * A player's photos (docs/in-game-launcher.md step 6b; gevr_photo.h).
 *
 * Perfect Dark's Perfect Head (camdraw.c) took a Game Boy Camera picture, let
 * the player line the face up in a box and kept a 64x64 grey face. Ours keeps
 * colour, from any picture file the platform's picker gives: the line-up is
 * a square of the picture (move, zoom), cut to GEVR_PHOTO_SIZE, and the
 * front and side photos of a seat are one PNG in the save folder, synced with
 * the settings (Drive, iCloud) as the saves are.
 */
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#include "external/stb_image.h"
/* the JPEG the match connection carries (gevrPhotoPack); stb's, public domain */
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#define STBI_WRITE_NO_STDIO
#include "external/stb_image_write.h"
#include "gevr_photo.h"
#include "gevr_icloud.h"
#include "gevr_sync.h"
#include "fs.h"
#include "system.h"
#ifdef GEVR_WEB
#include "../web/web_platform.h"
#endif

/* ---- reading a picture ------------------------------------------------- */

static u32 rd16(const u8 *p, s32 le) { return le ? (u32)(p[0] | p[1] << 8) : (u32)(p[0] << 8 | p[1]); }
static u32 rd32(const u8 *p, s32 le)
{
    return le ? (u32)p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24
              : (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | (u32)p[3];
}

/* a JPEG's EXIF orientation (1-8; 1 when it has none): a phone keeps its
 * pictures as the sensor saw them and says how to turn them here */
static s32 exifOrientation(const u8 *d, s32 n)
{
    s32 i = 2;

    if (n < 4 || d[0] != 0xFF || d[1] != 0xD8) return 1;
    while (i + 4 <= n && d[i] == 0xFF)
    {
        const s32 marker = d[i + 1];
        const s32 len = d[i + 2] << 8 | d[i + 3];

        if (marker == 0xDA || len < 2) break;   /* the picture's data: no EXIF before it */
        if (marker == 0xE1 && i + 2 + len <= n && len >= 16 && memcmp(d + i + 4, "Exif\0\0", 6) == 0)
        {
            const u8 *t = d + i + 10;          /* the TIFF header */
            const s32 tn = len - 8;
            const s32 le = t[0] == 'I';
            u32 ifd;
            u32 count;
            u32 k;

            if (!(le ? t[0] == 'I' && t[1] == 'I' : t[0] == 'M' && t[1] == 'M')) return 1;
            ifd = rd32(t + 4, le);
            if (ifd + 2 > (u32)tn) return 1;
            count = rd16(t + ifd, le);
            for (k = 0; k < count && ifd + 2 + k * 12 + 12 <= (u32)tn; k++)
            {
                const u8 *e = t + ifd + 2 + k * 12;

                if (rd16(e, le) == 0x0112)
                {
                    const u32 v = rd16(e + 8, le);
                    return v >= 1 && v <= 8 ? (s32)v : 1;
                }
            }
            return 1;
        }
        i += 2 + len;
    }
    return 1;
}

/* turned upright: EXIF's eight (mirrors included) */
static u8 *orient(const u8 *src, s32 w, s32 h, s32 o, s32 *ow, s32 *oh)
{
    const s32 swap = o >= 5;
    const s32 nw = swap ? h : w;
    const s32 nh = swap ? w : h;
    u8 *dst = malloc((size_t)nw * nh * 4);
    s32 x;
    s32 y;

    if (!dst) return NULL;
    for (y = 0; y < nh; y++)
    {
        for (x = 0; x < nw; x++)
        {
            s32 sx;
            s32 sy;

            switch (o)
            {
                case 2: sx = w - 1 - x; sy = y; break;
                case 3: sx = w - 1 - x; sy = h - 1 - y; break;
                case 4: sx = x; sy = h - 1 - y; break;
                case 5: sx = y; sy = x; break;
                case 6: sx = y; sy = h - 1 - x; break;
                case 7: sx = w - 1 - y; sy = h - 1 - x; break;
                case 8: sx = w - 1 - y; sy = x; break;
                default: sx = x; sy = y; break;
            }
            memcpy(dst + ((size_t)y * nw + x) * 4, src + ((size_t)sy * w + sx) * 4, 4);
        }
    }
    *ow = nw;
    *oh = nh;
    return dst;
}

/* a box filter down to the long side's limit */
static u8 *shrink(const u8 *src, s32 w, s32 h, s32 *ow, s32 *oh)
{
    const s32 f = (w > h ? w : h) / GEVR_PHOTO_SOURCE_MAX + ((w > h ? w : h) % GEVR_PHOTO_SOURCE_MAX ? 1 : 0);
    const s32 nw = w / f > 0 ? w / f : 1;
    const s32 nh = h / f > 0 ? h / f : 1;
    u8 *dst = malloc((size_t)nw * nh * 4);
    s32 x;
    s32 y;

    if (!dst) return NULL;
    for (y = 0; y < nh; y++)
    {
        for (x = 0; x < nw; x++)
        {
            u32 sum[4] = { 0, 0, 0, 0 };
            s32 n = 0;
            s32 i;
            s32 j;
            s32 c;

            for (j = 0; j < f && y * f + j < h; j++)
                for (i = 0; i < f && x * f + i < w; i++, n++)
                    for (c = 0; c < 4; c++) sum[c] += src[((size_t)(y * f + j) * w + x * f + i) * 4 + c];
            for (c = 0; c < 4; c++) dst[((size_t)y * nw + x) * 4 + c] = (u8)(sum[c] / (u32)(n ? n : 1));
        }
    }
    *ow = nw;
    *oh = nh;
    return dst;
}

s32 gevrPhotoDecodeMem(const u8 *data, s32 size, GevrImage *out)
{
    s32 w;
    s32 h;
    s32 comp;
    u8 *px;
    s32 o;

    memset(out, 0, sizeof(*out));
    if (!data || size <= 0) return 0;
    px = stbi_load_from_memory(data, size, &w, &h, &comp, 4);
    if (!px || w <= 0 || h <= 0)
    {
        if (px) stbi_image_free(px);
        return 0;
    }
    o = exifOrientation(data, size);
    if (w > GEVR_PHOTO_SOURCE_MAX || h > GEVR_PHOTO_SOURCE_MAX)
    {
        s32 nw;
        s32 nh;
        u8 *small = shrink(px, w, h, &nw, &nh);

        stbi_image_free(px);
        if (!small) return 0;
        out->rgba = small;
        w = nw;
        h = nh;
    }
    else
    {
        out->rgba = malloc((size_t)w * h * 4);
        if (out->rgba) memcpy(out->rgba, px, (size_t)w * h * 4);
        stbi_image_free(px);
        if (!out->rgba) return 0;
    }
    out->w = w;
    out->h = h;
    if (o != 1)
    {
        s32 nw;
        s32 nh;
        u8 *up = orient(out->rgba, w, h, o, &nw, &nh);

        if (up)
        {
            free(out->rgba);
            out->rgba = up;
            out->w = nw;
            out->h = nh;
        }
    }
    return 1;
}

#ifdef _WIN32
#include <wchar.h>
/* kernel32's (windows.h is kept out of the game's types); the same as the ROM import's */
__declspec(dllimport) int __stdcall MultiByteToWideChar(unsigned int cp, unsigned long flags, const char *s, int n,
                                                        wchar_t *w, int wn);
#endif

/* a picker's path is UTF-8 (pc_launcher.cpp pcNarrow): Windows' fopen reads the ANSI code
 * page, where a picture in a folder named in Japanese is not found. As the ROM import
 * (gevr_romimport.c gevrRomImportReplace): UTF-8 first, else the path as fopen reads it */
static FILE *photoOpenRead(const char *path)
{
#ifdef _WIN32
    wchar_t w[1100];

    if (MultiByteToWideChar(65001 /* CP_UTF8 */, 8 /* MB_ERR_INVALID_CHARS */, path, -1, w, 1100))
    {
        FILE *f = _wfopen(w, L"rb");

        if (f) return f;
    }
#endif
    return fopen(path, "rb");
}

s32 gevrPhotoDecodeFile(const char *path, GevrImage *out)
{
    FILE *f = photoOpenRead(path);
    u8 *data;
    long size;
    s32 ok;

    memset(out, 0, sizeof(*out));
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size <= 0 || size > 64L * 1024 * 1024)
    {
        fclose(f);
        return 0;
    }
    data = malloc((size_t)size);
    ok = data && fread(data, 1, (size_t)size, f) == (size_t)size;
    fclose(f);
    ok = ok && gevrPhotoDecodeMem(data, (s32)size, out);
    free(data);
    return ok;
}

void gevrImageFree(GevrImage *img)
{
    if (!img) return;
    free(img->rgba);
    memset(img, 0, sizeof(*img));
}

/* ---- the line-up ------------------------------------------------------- */

void gevrPhotoFit(const GevrImage *src, f32 *cx, f32 *cy, f32 *span)
{
    *cx = src->w * 0.5f;
    *cy = src->h * 0.5f;
    *span = (f32)(src->w < src->h ? src->w : src->h);
}

static void sample(const GevrImage *s, f32 x, f32 y, u8 *out)
{
    s32 x0;
    s32 y0;
    f32 fx;
    f32 fy;
    s32 c;

    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x > s->w - 1) x = (f32)(s->w - 1);
    if (y > s->h - 1) y = (f32)(s->h - 1);
    x0 = (s32)x;
    y0 = (s32)y;
    fx = x - x0;
    fy = y - y0;
    for (c = 0; c < 4; c++)
    {
        const s32 x1 = x0 + 1 < s->w ? x0 + 1 : x0;
        const s32 y1 = y0 + 1 < s->h ? y0 + 1 : y0;
        const f32 a = s->rgba[((size_t)y0 * s->w + x0) * 4 + c];
        const f32 b = s->rgba[((size_t)y0 * s->w + x1) * 4 + c];
        const f32 d = s->rgba[((size_t)y1 * s->w + x0) * 4 + c];
        const f32 e = s->rgba[((size_t)y1 * s->w + x1) * 4 + c];
        const f32 v = (a * (1 - fx) + b * fx) * (1 - fy) + (d * (1 - fx) + e * fx) * fy;

        out[c] = (u8)(v + 0.5f);
    }
}

void gevrPhotoCrop(const GevrImage *src, f32 cx, f32 cy, f32 span, u8 *dst, s32 pitch)
{
    /* a box of the source's pixels per output pixel when zoomed out (no shimmer),
     * a bilinear read when zoomed in */
    const f32 step = span / GEVR_PHOTO_SIZE;
    const s32 taps = step > 1.5f ? (s32)(step + 0.5f) : 1;
    s32 x;
    s32 y;

    for (y = 0; y < GEVR_PHOTO_SIZE; y++)
    {
        for (x = 0; x < GEVR_PHOTO_SIZE; x++)
        {
            u32 sum[4] = { 0, 0, 0, 0 };
            s32 i;
            s32 j;
            s32 c;

            for (j = 0; j < taps; j++)
            {
                for (i = 0; i < taps; i++)
                {
                    u8 px[4];
                    const f32 sx = cx - span * 0.5f + (x + (i + 0.5f) / taps) * step - 0.5f;
                    const f32 sy = cy - span * 0.5f + (y + (j + 0.5f) / taps) * step - 0.5f;

                    sample(src, sx, sy, px);
                    for (c = 0; c < 4; c++) sum[c] += px[c];
                }
            }
            for (c = 0; c < 3; c++) dst[(size_t)y * pitch + x * 4 + c] = (u8)(sum[c] / (u32)(taps * taps));
            dst[(size_t)y * pitch + x * 4 + 3] = 0xFF;   /* a set half is opaque: alpha 0 means "none" */
        }
    }
}

/* ---- the seat's file --------------------------------------------------- */

static struct {
    s32 read;          /* the file was looked for */
    s32 has;           /* and found */
    u32 version;
    u8 px[GEVR_PHOTO_W * GEVR_PHOTO_H * 4];
} s_seat[GEVR_PHOTO_IDS];   /* the seats', [GEVR_PHOTO_SEATS] unused (the line-up's id), then others' */
static u32 s_versions;

static s32 photoId(s32 id)
{
    return GEVR_PHOTO_IS_SEAT(id) || GEVR_PHOTO_IS_OTHER(id);
}

const char *gevrPhotoFileName(s32 seat)
{
    static char name[GEVR_PHOTO_SEATS][32];

    if (seat < 0 || seat >= GEVR_PHOTO_SEATS) seat = 0;
    snprintf(name[seat], sizeof(name[seat]), "photos/player%d.png", seat + 1);
    return name[seat];
}

static void seatRead(s32 seat)
{
    char rel[48];
    GevrImage img;

    if (s_seat[seat].read || !GEVR_PHOTO_IS_SEAT(seat)) return;   /* others' come over the match connection */
    s_seat[seat].read = 1;
    s_seat[seat].has = 0;
    s_seat[seat].version = ++s_versions;
    snprintf(rel, sizeof(rel), "$S/%s", gevrPhotoFileName(seat));
    if (!gevrPhotoDecodeFile(fsFullPath(rel), &img)) return;
    if (img.w == GEVR_PHOTO_W && img.h == GEVR_PHOTO_H)
    {
        memcpy(s_seat[seat].px, img.rgba, sizeof(s_seat[seat].px));
        s_seat[seat].has = gevrPhotoHas(seat, GEVR_PHOTO_FRONT) || gevrPhotoHas(seat, GEVR_PHOTO_SIDE);
    }
    else sysLogPrintf(LOG_WARNING, "photo: %s is %dx%d, not %dx%d; not used", rel, img.w, img.h, GEVR_PHOTO_W, GEVR_PHOTO_H);
    gevrImageFree(&img);
}

const u8 *gevrPhotoSeat(s32 seat)
{
    if (!photoId(seat)) return NULL;
    seatRead(seat);
    return s_seat[seat].has ? s_seat[seat].px : NULL;
}

u32 gevrPhotoVersion(s32 seat)
{
    if (!photoId(seat)) return 0;
    seatRead(seat);
    return s_seat[seat].version;
}

s32 gevrPhotoHas(s32 seat, s32 half)
{
    const u8 *px;

    if (!photoId(seat) || half < 0 || half > 1) return 0;
    seatRead(seat);
    px = s_seat[seat].px;
    /* the half's middle pixel: a set half is opaque throughout */
    return px[((size_t)(GEVR_PHOTO_H / 2) * GEVR_PHOTO_W + half * GEVR_PHOTO_SIZE + GEVR_PHOTO_SIZE / 2) * 4 + 3] != 0;
}

void gevrPhotoReload(void)
{
    s32 i;

    for (i = 0; i < GEVR_PHOTO_SEATS; i++) s_seat[i].read = 0;
}

/* ---- over the match connection (step 6c) ------------------------------- */

struct packOut {
    u8 *data;
    s32 size;
    s32 cap;
};

static void packWrite(void *ctx, void *data, int size)
{
    struct packOut *o = (struct packOut *)ctx;

    if (!o->data || size <= 0) return;
    if (o->size + size > o->cap)
    {
        s32 cap = o->cap * 2;
        u8 *grown;

        while (cap < o->size + size) cap *= 2;
        grown = (u8 *)realloc(o->data, (size_t)cap);
        if (!grown)
        {
            free(o->data);
            o->data = NULL;
            return;
        }
        o->data = grown;
        o->cap = cap;
    }
    memcpy(o->data + o->size, data, (size_t)size);
    o->size += size;
}

s32 gevrPhotoPack(s32 seat, u8 **data, s32 *size, u8 *halves)
{
    static const s32 qualities[] = { 85, 70, 50, 30 };
    const u8 *px = gevrPhotoSeat(seat);
    u8 *rgb;
    u32 q;
    s32 i;

    *data = NULL;
    *size = 0;
    *halves = (u8)((gevrPhotoHas(seat, GEVR_PHOTO_FRONT) ? 1 : 0) | (gevrPhotoHas(seat, GEVR_PHOTO_SIDE) ? 2 : 0));
    if (!px || !*halves) return 0;
    rgb = (u8 *)malloc((size_t)GEVR_PHOTO_W * GEVR_PHOTO_H * 3);
    if (!rgb) return 0;
    for (i = 0; i < GEVR_PHOTO_W * GEVR_PHOTO_H; i++)
    {
        /* a half not set goes as black: its alpha does not travel, the halves byte says */
        const s32 set = px[i * 4 + 3] != 0;
        rgb[i * 3 + 0] = set ? px[i * 4 + 0] : 0;
        rgb[i * 3 + 1] = set ? px[i * 4 + 1] : 0;
        rgb[i * 3 + 2] = set ? px[i * 4 + 2] : 0;
    }
    /* the best that fits: a face is some 10 KB at 85 */
    for (q = 0; q < sizeof(qualities) / sizeof(qualities[0]); q++)
    {
        struct packOut o;

        o.cap = 16 * 1024;
        o.size = 0;
        o.data = (u8 *)malloc((size_t)o.cap);
        if (!o.data) break;
        if (stbi_write_jpg_to_func(packWrite, &o, GEVR_PHOTO_W, GEVR_PHOTO_H, 3, rgb, qualities[q]) && o.data &&
            o.size > 0 && o.size <= GEVR_PHOTO_PACK_MAX)
        {
            free(rgb);
            *data = o.data;
            *size = o.size;
            return 1;
        }
        free(o.data);
    }
    free(rgb);
    sysLogPrintf(LOG_WARNING, "photo: player %d's photos would not pack under %d bytes", seat + 1, GEVR_PHOTO_PACK_MAX);
    return 0;
}

/* a picture file (a saved face's cut, GEVR_PHOTO_W x GEVR_PHOTO_H) packed as
 * gevrPhotoPack packs a seat's: the bots in a saved face (net_core.c netBotWearFace) */
s32 gevrPhotoPackFile(const char *path, u8 **data, s32 *size, u8 *halves)
{
    static const s32 qualities[] = { 85, 70, 50, 30 };
    GevrImage img;
    u8 *rgb;
    u32 q;
    s32 i;

    *data = NULL;
    *size = 0;
    *halves = 0;
    if (!path || !gevrPhotoDecodeFile(path, &img)) return 0;
    if (img.w != GEVR_PHOTO_W || img.h != GEVR_PHOTO_H)
    {
        sysLogPrintf(LOG_WARNING, "photo: %s is %dx%d, not %dx%d; not packed", path, img.w, img.h, GEVR_PHOTO_W, GEVR_PHOTO_H);
        gevrImageFree(&img);
        return 0;
    }
    /* as gevrPhotoHas: a set half is opaque at its middle */
    for (i = 0; i < 2; i++)
        if (img.rgba[((size_t)(GEVR_PHOTO_H / 2) * GEVR_PHOTO_W + i * GEVR_PHOTO_SIZE + GEVR_PHOTO_SIZE / 2) * 4 + 3])
            *halves |= (u8)(1 << i);
    rgb = *halves ? (u8 *)malloc((size_t)GEVR_PHOTO_W * GEVR_PHOTO_H * 3) : NULL;
    if (!rgb)
    {
        gevrImageFree(&img);
        *halves = 0;
        return 0;
    }
    for (i = 0; i < GEVR_PHOTO_W * GEVR_PHOTO_H; i++)
    {
        const s32 set = img.rgba[i * 4 + 3] != 0;
        rgb[i * 3 + 0] = set ? img.rgba[i * 4 + 0] : 0;
        rgb[i * 3 + 1] = set ? img.rgba[i * 4 + 1] : 0;
        rgb[i * 3 + 2] = set ? img.rgba[i * 4 + 2] : 0;
    }
    gevrImageFree(&img);
    for (q = 0; q < sizeof(qualities) / sizeof(qualities[0]); q++)
    {
        struct packOut o;

        o.cap = 16 * 1024;
        o.size = 0;
        o.data = (u8 *)malloc((size_t)o.cap);
        if (!o.data) break;
        if (stbi_write_jpg_to_func(packWrite, &o, GEVR_PHOTO_W, GEVR_PHOTO_H, 3, rgb, qualities[q]) && o.data &&
            o.size > 0 && o.size <= GEVR_PHOTO_PACK_MAX)
        {
            free(rgb);
            *data = o.data;
            *size = o.size;
            return 1;
        }
        free(o.data);
    }
    free(rgb);
    *halves = 0;
    return 0;
}

s32 gevrPhotoPackValid(const u8 *data, s32 size, u8 halves)
{
    s32 w, h, comp;

    /* the header's size before any decoding: a peer's picture of any size would be
     * decoded whole (memory, time) only to be refused after */
    return data && size > 3 && size <= GEVR_PHOTO_PACK_MAX && halves >= 1 && halves <= 3 &&
           data[0] == 0xFF && data[1] == 0xD8 && data[2] == 0xFF &&
           stbi_info_from_memory(data, size, &w, &h, &comp) && w == GEVR_PHOTO_W && h == GEVR_PHOTO_H;
}

s32 gevrPhotoOtherSet(s32 slot, const u8 *data, s32 size, u8 halves)
{
    const s32 id = GEVR_PHOTO_OTHER(slot);
    u8 *px;
    s32 w, h, comp, y, x;

    if (slot < 0 || slot >= GEVR_PHOTO_OTHERS) return 0;
    if (!data || size <= 0 || !(halves & 3))
    {
        if (s_seat[id].has) s_seat[id].version = ++s_versions;
        s_seat[id].has = 0;
        memset(s_seat[id].px, 0, sizeof(s_seat[id].px));
        return 1;
    }
    if (!gevrPhotoPackValid(data, size, halves))
    {
        sysLogPrintf(LOG_WARNING, "photo: slot %d's photos refused (%d bytes, not a %dx%d JPEG)", slot, size,
                     GEVR_PHOTO_W, GEVR_PHOTO_H);
        return 0;
    }
    px = stbi_load_from_memory(data, size, &w, &h, &comp, 4);
    if (!px || w != GEVR_PHOTO_W || h != GEVR_PHOTO_H)
    {
        sysLogPrintf(LOG_WARNING, "photo: slot %d's photos unreadable (%d bytes%s)", slot, size, px ? ", the wrong size" : "");
        if (px) stbi_image_free(px);
        return 0;
    }
    for (y = 0; y < GEVR_PHOTO_H; y++)
        for (x = 0; x < GEVR_PHOTO_W; x++)
            px[((size_t)y * GEVR_PHOTO_W + x) * 4 + 3] = (halves & (x < GEVR_PHOTO_SIZE ? 1 : 2)) ? 0xFF : 0;
    memcpy(s_seat[id].px, px, sizeof(s_seat[id].px));
    stbi_image_free(px);
    s_seat[id].has = 1;
    s_seat[id].version = ++s_versions;
    return 1;
}

void gevrPhotoOthersClear(void)
{
    s32 slot;

    for (slot = 0; slot < GEVR_PHOTO_OTHERS; slot++) gevrPhotoOtherSet(slot, NULL, 0, 0);
}

static void pngChunk(FILE *f, const char *type, const u8 *data, u32 len)
{
    const u8 be[4] = { (u8)(len >> 24), (u8)(len >> 16), (u8)(len >> 8), (u8)len };
    uLong crc = crc32(0, (const Bytef *)type, 4);
    u8 c[4];

    fwrite(be, 1, 4, f);
    fwrite(type, 1, 4, f);
    if (len)
    {
        fwrite(data, 1, len, f);
        crc = crc32(crc, data, len);
    }
    c[0] = (u8)(crc >> 24);
    c[1] = (u8)(crc >> 16);
    c[2] = (u8)(crc >> 8);
    c[3] = (u8)crc;
    fwrite(c, 1, 4, f);
}

s32 gevrPngWrite(const char *path, const u8 *rgba, s32 w, s32 h)
{
    static const u8 sig[8] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n' };
    const size_t rowlen = (size_t)w * 4 + 1;
    u8 *raw = malloc(rowlen * h);
    uLongf zlen = compressBound((uLong)(rowlen * h));
    u8 *z = malloc(zlen);
    u8 ihdr[13];
    FILE *f;
    s32 y;
    s32 ok;

    if (!raw || !z)
    {
        free(raw);
        free(z);
        return 0;
    }
    for (y = 0; y < h; y++)
    {
        raw[y * rowlen] = 0;   /* no filter */
        memcpy(raw + y * rowlen + 1, rgba + (size_t)y * w * 4, (size_t)w * 4);
    }
    ok = compress2(z, &zlen, raw, (uLong)(rowlen * h), 9) == Z_OK;
    free(raw);
    f = ok ? fopen(path, "wb") : NULL;
    if (!f)
    {
        free(z);
        return 0;
    }
    ihdr[0] = (u8)(w >> 24); ihdr[1] = (u8)(w >> 16); ihdr[2] = (u8)(w >> 8); ihdr[3] = (u8)w;
    ihdr[4] = (u8)(h >> 24); ihdr[5] = (u8)(h >> 16); ihdr[6] = (u8)(h >> 8); ihdr[7] = (u8)h;
    ihdr[8] = 8; ihdr[9] = 6; ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0;   /* 8-bit RGBA */
    fwrite(sig, 1, 8, f);
    pngChunk(f, "IHDR", ihdr, 13);
    pngChunk(f, "IDAT", z, (u32)zlen);
    pngChunk(f, "IEND", NULL, 0);
    free(z);
    return fclose(f) == 0;
}

s32 gevrPhotoSet(s32 seat, s32 half, const u8 *pixels, s32 pitch)
{
    char rel[48];
    char path[FS_MAXPATH + 1];
    char tmp[FS_MAXPATH + 8];
    u8 *px;
    s32 y;

    if (seat < 0 || seat >= GEVR_PHOTO_SEATS || half < 0 || half > 1) return 0;
    seatRead(seat);
    px = s_seat[seat].px;
    for (y = 0; y < GEVR_PHOTO_H; y++)
    {
        u8 *row = px + ((size_t)y * GEVR_PHOTO_W + half * GEVR_PHOTO_SIZE) * 4;

        if (pixels) memcpy(row, pixels + (size_t)y * pitch, GEVR_PHOTO_SIZE * 4);
        else memset(row, 0, GEVR_PHOTO_SIZE * 4);
    }
    s_seat[seat].has = gevrPhotoHas(seat, GEVR_PHOTO_FRONT) || gevrPhotoHas(seat, GEVR_PHOTO_SIDE);
    s_seat[seat].version = ++s_versions;

    fsCreateDir("$S/photos");
    snprintf(rel, sizeof(rel), "$S/%s", gevrPhotoFileName(seat));
    strncpy(path, fsFullPath(rel), FS_MAXPATH);
    path[FS_MAXPATH] = '\0';
    if (!s_seat[seat].has)
    {
        /* nothing left: no file (a sync carries the removal as a cleared image
         * would be a file of nothing) */
        remove(path);
        gevrCloudFileSaved(path);
        gevrSyncFileSaved(path);
        sysLogPrintf(LOG_NOTE, "photo: player %d's photos removed", seat + 1);
#ifdef GEVR_WEB
        gevrWebSyncFs();
#endif
        return 1;
    }
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    if (!gevrPngWrite(tmp, px, GEVR_PHOTO_W, GEVR_PHOTO_H))
    {
        sysLogPrintf(LOG_ERROR, "photo: could not write %s: %s", tmp, strerror(errno));
        remove(tmp);
        return 0;
    }
    if (rename(tmp, path) != 0)
    {
        remove(path);   /* Windows: rename does not replace */
        if (rename(tmp, path) != 0)
        {
            sysLogPrintf(LOG_ERROR, "photo: could not replace %s: %s", path, strerror(errno));
            remove(tmp);
            return 0;
        }
    }
    gevrCloudFileSaved(path);
    gevrSyncFileSaved(path);
#ifdef GEVR_WEB
    gevrWebSyncFs();
#endif
    sysLogPrintf(LOG_NOTE, "photo: player %d's %s photo %s", seat + 1, half ? "side" : "front", pixels ? "set" : "cleared");
    return 1;
}

/* ---- the line-up page -------------------------------------------------- */

static GevrImage s_lineup;
static f32 s_lineupX;
static f32 s_lineupY;
static f32 s_lineupSpan;
static u32 s_lineupVersion;

s32 gevrPhotoLineupOpen(const char *path)
{
    GevrImage img;

    if (!gevrPhotoDecodeFile(path, &img))
    {
        sysLogPrintf(LOG_WARNING, "photo: %s is not a picture this reads", path);
        return 0;
    }
    gevrImageFree(&s_lineup);
    s_lineup = img;
    gevrPhotoFit(&s_lineup, &s_lineupX, &s_lineupY, &s_lineupSpan);
    s_lineupVersion = ++s_versions;
    sysLogPrintf(LOG_NOTE, "photo: lining up a %dx%d picture", s_lineup.w, s_lineup.h);
    return 1;
}

void gevrPhotoLineupClose(void)
{
    gevrImageFree(&s_lineup);
    s_lineupVersion = ++s_versions;
}

s32 gevrPhotoLineupActive(void)
{
    return s_lineup.rgba != NULL;
}

static void lineupClamp(void)
{
    const f32 longest = (f32)(s_lineup.w > s_lineup.h ? s_lineup.w : s_lineup.h);

    if (s_lineupSpan < 16.0f) s_lineupSpan = 16.0f;   /* 8 output pixels a source pixel at most */
    if (s_lineupSpan > longest * 2.0f) s_lineupSpan = longest * 2.0f;
    /* the box's middle stays on the picture */
    if (s_lineupX < 0) s_lineupX = 0;
    if (s_lineupY < 0) s_lineupY = 0;
    if (s_lineupX > s_lineup.w) s_lineupX = (f32)s_lineup.w;
    if (s_lineupY > s_lineup.h) s_lineupY = (f32)s_lineup.h;
}

void gevrPhotoLineupMove(f32 dx, f32 dy)
{
    if (!s_lineup.rgba) return;
    s_lineupX -= dx * s_lineupSpan;
    s_lineupY -= dy * s_lineupSpan;
    lineupClamp();
}

void gevrPhotoLineupZoom(f32 by)
{
    if (!s_lineup.rgba || by <= 0) return;
    s_lineupSpan /= by;
    lineupClamp();
}

void gevrPhotoLineupView(f32 *u0, f32 *v0, f32 *u1, f32 *v1)
{
    const f32 w = s_lineup.w > 0 ? (f32)s_lineup.w : 1.0f;
    const f32 h = s_lineup.h > 0 ? (f32)s_lineup.h : 1.0f;

    *u0 = (s_lineupX - s_lineupSpan * 0.5f) / w;
    *u1 = (s_lineupX + s_lineupSpan * 0.5f) / w;
    *v0 = (s_lineupY - s_lineupSpan * 0.5f) / h;
    *v1 = (s_lineupY + s_lineupSpan * 0.5f) / h;
}

s32 gevrPhotoLineupKeep(s32 seat, s32 half)
{
    static u8 cut[GEVR_PHOTO_SIZE * GEVR_PHOTO_SIZE * 4];

    if (!s_lineup.rgba) return 0;
    gevrPhotoCrop(&s_lineup, s_lineupX, s_lineupY, s_lineupSpan, cut, GEVR_PHOTO_SIZE * 4);
    sysLogPrintf(LOG_NOTE, "photo: kept the square at %d,%d, %d across, of a %dx%d picture", (s32)s_lineupX,
                 (s32)s_lineupY, (s32)s_lineupSpan, s_lineup.w, s_lineup.h);
    return gevrPhotoSet(seat, half, cut, GEVR_PHOTO_SIZE * 4);
}

/* ---- drawing them ------------------------------------------------------ */

static u8 s_standins[GEVR_PHOTO_IDS][16 * 16] __attribute__((aligned(8)));

const void *gevrPhotoStandin(s32 which)
{
    if (which < 0 || which >= GEVR_PHOTO_IDS) which = 0;
    return s_standins[which];
}

u32 gevrPhotoStandinVersion(s32 which)
{
    if (which == GEVR_PHOTO_STANDIN_LINEUP) return s_lineupVersion;
    return gevrPhotoVersion(which);
}

int gevrPhotoPicture(const void *addr, const u8 **rgba, int *w, int *h, u32 *version)
{
    const u8 *a = (const u8 *)addr;
    s32 which;

    if (a < s_standins[0] || a >= s_standins[0] + sizeof(s_standins)) return 0;
    which = (s32)((a - s_standins[0]) / sizeof(s_standins[0]));
    *version = gevrPhotoStandinVersion(which);
    if (which == GEVR_PHOTO_STANDIN_LINEUP)
    {
        if (!s_lineup.rgba) return 0;
        *rgba = s_lineup.rgba;
        *w = s_lineup.w;
        *h = s_lineup.h;
        return 1;
    }
    *rgba = gevrPhotoSeat(which);
    if (!*rgba) return 0;
    *w = GEVR_PHOTO_W;
    *h = GEVR_PHOTO_H;
    return 1;
}
