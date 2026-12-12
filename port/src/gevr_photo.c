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
            /* the file's offset, any 32 bits: ifd + 2 would wrap past the segment's end */
            if (ifd > (u32)tn || (u32)tn - ifd < 2) return 1;
            count = rd16(t + ifd, le);
            for (k = 0; k < count && k < ((u32)tn - ifd - 2) / 12; k++)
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

    if (!(x >= 0)) x = 0;   /* NaN too: (s32)NaN is no index */
    if (!(y >= 0)) y = 0;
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

/* ---- the fit: marks, Size, Turn, Mirror (GE32's LINE UP page) ---------- */

/*
 * Where the cut puts each mark, in the head's frame (gevr_photohead.c phPhotoAt:
 * the front's chin nine tenths down and its eyes on the two-fifths line, a cut some
 * 22 cm across on a real head; the side's the same heights a tenth lower, the nose's
 * tip at its front edge, facing left; the edge's points a little inside, so their
 * crosses show). GE32's points in its order (its targets are
 * places on each head's own texture; ours, from a face's proportions): the eyes
 * 6.3 cm apart, the nose's tip 4 cm under them, the mouth 7; on the side, the ear's
 * hole 10 cm behind the nose's tip and 2 under the eyes, the chin 11 under the eyes
 * and 3 behind the nose.
 */
static const f32 s_markFront[GEVR_PHOTO_MARKS][2] = { { 0.36f, 0.40f }, { 0.64f, 0.40f }, { 0.5f, 0.58f }, { 0.5f, 0.71f } };
static const f32 s_markSide[GEVR_PHOTO_MARKS_SIDE][2] = { { 0.42f, 0.58f }, { 0.03f, 0.68f }, { 0.15f, 0.97f } };

s32 gevrPhotoMarkCount(s32 half)
{
    return half == GEVR_PHOTO_SIDE ? GEVR_PHOTO_MARKS_SIDE : GEVR_PHOTO_MARKS;
}

const char *gevrPhotoMarkName(s32 half, s32 i)
{
    static const char *const front[GEVR_PHOTO_MARKS] = { "the eye on the left", "the eye on the right", "the nose", "the mouth" };
    static const char *const side[GEVR_PHOTO_MARKS_SIDE] = { "the ear", "the nose tip", "the chin" };

    if (i < 0 || i >= gevrPhotoMarkCount(half)) return "";
    return half == GEVR_PHOTO_SIDE ? side[i] : front[i];
}

void gevrPhotoMarkTarget(s32 half, s32 i, f32 *u, f32 *v)
{
    if (i < 0 || i >= gevrPhotoMarkCount(half)) i = 0;
    *u = half == GEVR_PHOTO_SIDE ? s_markSide[i][0] : s_markFront[i][0];
    *v = half == GEVR_PHOTO_SIDE ? s_markSide[i][1] : s_markFront[i][1];
}

/* Size 100: the picture's height across the cut (the side's 1.15 times, GE32's) */
static f32 fitBase(const GevrImage *src, s32 half)
{
    return (src->h > 0 ? (f32)src->h : 1.0f) / (half == GEVR_PHOTO_SIDE ? 1.15f : 1.0f);
}

void gevrPhotoFitStart(const GevrImage *src, s32 half, GevrPhotoFit *fit)
{
    memset(fit, 0, sizeof(*fit));
    fit->cx = src->w * 0.5f;
    fit->cy = src->h * 0.5f;
    fit->span = fitBase(src, half);
}

void gevrPhotoFitWhole(const GevrImage *src, GevrPhotoFit *fit)
{
    memset(fit, 0, sizeof(*fit));
    fit->cx = src->w * 0.5f;
    fit->cy = src->h * 0.5f;
    fit->span = (f32)(src->w > src->h ? src->w : src->h);
}

static void fitClamp(const GevrImage *src, s32 half, GevrPhotoFit *fit)
{
    const f32 base = fitBase(src, half);

    /* Size 20 to 800 */
    if (fit->span > base * 100.0f / GEVR_PHOTO_SIZE_MIN) fit->span = base * 100.0f / GEVR_PHOTO_SIZE_MIN;
    if (fit->span < base * 100.0f / GEVR_PHOTO_SIZE_MAX) fit->span = base * 100.0f / GEVR_PHOTO_SIZE_MAX;
    /* the cut's middle within a cut of the picture */
    if (fit->cx < -fit->span) fit->cx = -fit->span;
    if (fit->cy < -fit->span) fit->cy = -fit->span;
    if (fit->cx > src->w + fit->span) fit->cx = src->w + fit->span;
    if (fit->cy > src->h + fit->span) fit->cy = src->h + fit->span;
    while (fit->turn > 180.0f) fit->turn -= 360.0f;
    while (fit->turn <= -180.0f) fit->turn += 360.0f;
}

/*
 * The marks to the fit: the turn, scale and place (a similarity, least squares over
 * the points) that takes the cut's targets onto the points marked on the picture.
 * The front's eyes go to the targets in the order they are across the picture; the
 * side looks left on the head: a nose marked right of the ear mirrors it.
 */
s32 gevrPhotoFitMarks(const GevrImage *src, s32 half, GevrPhotoFit *fit)
{
    const s32 n = gevrPhotoMarkCount(half);
    f32 p[GEVR_PHOTO_MARKS][2];
    f32 q[GEVR_PHOTO_MARKS][2];
    f32 pm[2] = { 0, 0 };
    f32 qm[2] = { 0, 0 };
    f32 a = 0;
    f32 b = 0;
    f32 qq = 0;
    f32 span;
    s32 mirror = fit->mirror;
    s32 i;

    if (fit->marks < n || src->w <= 0 || src->h <= 0) return 0;
    for (i = 0; i < n; i++)
    {
        p[i][0] = fit->mark[i][0] * src->w;
        p[i][1] = fit->mark[i][1] * src->h;
        gevrPhotoMarkTarget(half, i, &q[i][0], &q[i][1]);
    }
    if (half == GEVR_PHOTO_SIDE) mirror = p[1][0] > p[0][0];   /* the nose's tip right of the ear: it looks right */
    else if (p[0][0] > p[1][0])
    {
        /* the eye on the picture's left to the cut's left */
        const f32 t0 = p[0][0];
        const f32 t1 = p[0][1];

        p[0][0] = p[1][0];
        p[0][1] = p[1][1];
        p[1][0] = t0;
        p[1][1] = t1;
    }
    for (i = 0; i < n; i++)
    {
        /* the cut's frame about its middle, mirrored as the crop reads it */
        q[i][0] = (q[i][0] - 0.5f) * (mirror ? -1.0f : 1.0f);
        q[i][1] = q[i][1] - 0.5f;
        pm[0] += p[i][0] / n;
        pm[1] += p[i][1] / n;
        qm[0] += q[i][0] / n;
        qm[1] += q[i][1] / n;
    }
    for (i = 0; i < n; i++)
    {
        const f32 px = p[i][0] - pm[0];
        const f32 py = p[i][1] - pm[1];
        const f32 qx = q[i][0] - qm[0];
        const f32 qy = q[i][1] - qm[1];

        a += qx * px + qy * py;
        b += qx * py - qy * px;
        qq += qx * qx + qy * qy;
    }
    if (qq <= 0) return 0;
    a /= qq;
    b /= qq;
    span = sqrtf(a * a + b * b);
    if (span < 8.0f) return 0;   /* the points on top of each other */
    fit->span = span;
    fit->turn = atan2f(b, a) * (180.0f / 3.14159265f);
    fit->mirror = mirror;
    fit->cx = pm[0] - (a * qm[0] - b * qm[1]);
    fit->cy = pm[1] - (b * qm[0] + a * qm[1]);
    fitClamp(src, half, fit);
    return 1;
}

void gevrPhotoCropFit(const GevrImage *src, const GevrPhotoFit *fit, u8 *dst, s32 pitch, s32 quick)
{
    const f32 rad = fit->turn * (3.14159265f / 180.0f);
    const f32 step = fit->span / GEVR_PHOTO_SIZE;
    const f32 c = cosf(rad) * step;
    const f32 s = sinf(rad) * step;
    const f32 m = fit->mirror ? -1.0f : 1.0f;
    const s32 taps = quick ? 1 : step > 1.5f ? (s32)(step + 0.5f) : 1;
    s32 x;
    s32 y;

    for (y = 0; y < GEVR_PHOTO_SIZE; y++)
    {
        for (x = 0; x < GEVR_PHOTO_SIZE; x++)
        {
            u32 sum[4] = { 0, 0, 0, 0 };
            s32 i;
            s32 j;
            s32 k;

            for (j = 0; j < taps; j++)
            {
                for (i = 0; i < taps; i++)
                {
                    u8 px[4];
                    /* the cut's pixel about its middle, in cut pixels, mirrored, then turned
                     * and scaled onto the picture (its pixels' middles at +0.5) */
                    const f32 lx = (x + (i + 0.5f) / taps - GEVR_PHOTO_SIZE * 0.5f) * m;
                    const f32 ly = y + (j + 0.5f) / taps - GEVR_PHOTO_SIZE * 0.5f;

                    sample(src, fit->cx + c * lx - s * ly - 0.5f, fit->cy + s * lx + c * ly - 0.5f, px);
                    for (k = 0; k < 4; k++) sum[k] += px[k];
                }
            }
            for (k = 0; k < 3; k++) dst[(size_t)y * pitch + x * 4 + k] = (u8)(sum[k] / (u32)(taps * taps));
            dst[(size_t)y * pitch + x * 4 + 3] = 0xFF;   /* a set half is opaque */
        }
    }
}

s32 gevrPhotoFitSize(const GevrImage *src, s32 half, const GevrPhotoFit *fit)
{
    return fit->span > 0 ? (s32)floorf(100.0f * fitBase(src, half) / fit->span + 0.5f) : 100;
}

void gevrPhotoFitScale(const GevrImage *src, s32 half, GevrPhotoFit *fit, f32 by)
{
    if (by > 0) fit->span /= by;
    fitClamp(src, half, fit);
}

s32 gevrPhotoFitTurn(const GevrPhotoFit *fit)
{
    const s32 t = (s32)floorf(fit->turn + 0.5f);

    return t > 180 ? t - 360 : t <= -180 ? t + 360 : t;
}

s32 gevrPhotoFitWrite(const GevrPhotoFit *fit, s32 w, s32 h, u32 cut, char *out, s32 size)
{
    s32 n = snprintf(out, (size_t)size, "gevr photo fit 1\npicture %d %d\ncentre %.2f %.2f\nspan %.2f\nturn %.2f\nmirror %d\ncut %u\nmarks %d",
                     (int)w, (int)h, fit->cx, fit->cy, fit->span, fit->turn, (int)(fit->mirror != 0), (unsigned)cut,
                     (int)fit->marks);
    s32 i;

    for (i = 0; i < fit->marks && i < GEVR_PHOTO_MARKS && n > 0 && n < size; i++)
        n += snprintf(out + n, (size_t)(size - n), " %.4f %.4f", fit->mark[i][0], fit->mark[i][1]);
    if (n > 0 && n < size) n += snprintf(out + n, (size_t)(size - n), "\n");
    return n > 0 && n < size;
}

s32 gevrPhotoFitRead(const char *text, GevrPhotoFit *fit, s32 *w, s32 *h, u32 *cut)
{
    const char *m;
    int pw = 0;
    int ph = 0;
    int mirror = 0;
    int marks = 0;
    unsigned c = 0;
    s32 i;

    memset(fit, 0, sizeof(*fit));
    if (strncmp(text, "gevr photo fit 1\n", 17) != 0) return 0;
    if (sscanf(text + 17, "picture %d %d\ncentre %f %f\nspan %f\nturn %f\nmirror %d\ncut %u\nmarks %d", &pw, &ph, &fit->cx,
               &fit->cy, &fit->span, &fit->turn, &mirror, &c, &marks) != 9)
        return 0;
    /* the file's numbers, "nan" and "inf" too: the crop turns them into pixel indices */
    if (pw <= 0 || ph <= 0 || !(fit->span > 0) || !isfinite(fit->span) || !isfinite(fit->cx) || !isfinite(fit->cy)
        || !isfinite(fit->turn) || marks < 0 || marks > GEVR_PHOTO_MARKS)
        return 0;
    fit->mirror = mirror != 0;
    m = strstr(text, "\nmarks ");
    m = m ? strchr(m + 7, ' ') : NULL;
    for (i = 0; i < marks; i++)
    {
        f32 u;
        f32 v;
        int used = 0;

        if (!m || sscanf(m, " %f %f%n", &u, &v, &used) != 2 || !isfinite(u) || !isfinite(v)) return 0;
        fit->mark[i][0] = u;
        fit->mark[i][1] = v;
        m += used;
    }
    fit->marks = marks;
    *w = pw;
    *h = ph;
    *cut = c;
    return 1;
}

/* ---- the seat's file --------------------------------------------------- */

static struct {
    s32 read;          /* the file was looked for */
    s32 face;          /* the face's it was (a seat's) */
    s32 has;           /* and found */
    u32 version;
    u8 px[GEVR_PHOTO_W * GEVR_PHOTO_H * 4];
} s_seat[GEVR_PHOTO_IDS];   /* the seats', [GEVR_PHOTO_SEATS] unused (the line-up's id), others', the live ones */
static u32 s_versions;

static s32 photoId(s32 id)
{
    return GEVR_PHOTO_IS_SEAT(id) || GEVR_PHOTO_IS_OTHER(id) || id == GEVR_PHOTO_LIVE;
}

/* ---- the saved faces (owner, 2026-12-05) -------------------------------- */

/*
 * Up to GEVR_FACES saved faces: face i's cut is $S/photos/face<i>.png, its line-ups'
 * pictures and fits beside it (face<i>-front.jpg and .txt, -side), its name and look the
 * ini's Face<i>Name, Chr, Outfit and Head (an empty name: a free place). A seat wears one
 * (MpFace, Guest2Face..Guest4Face; -1 none): its photos are the face's cut, and the look
 * it changes stays on the face. GE32 keeps one face, "My face" (data/faces/me.ge32face):
 * the library is ours. The sync carries the cuts (gevr_sync_core.cpp isPhotoName,
 * ios_icloud.mm isPhotoFile) and the keys, never the pictures; a match the worn cut (6c).
 */
extern char VrFaceName[GEVR_FACES][GEVR_FACE_NAME];
extern int VrFaceChr[GEVR_FACES], VrFaceOutfit[GEVR_FACES], VrFaceHead[GEVR_FACES], VrFaceHands[GEVR_FACES];
extern int VrSeatFace[GEVR_PHOTO_SEATS];
extern int VrMpChr, VrGuestChr[3];
extern int VrMpOutfit[4], VrMpHead[4], VrMpHands[4];
extern char VrPlayerName[16], VrGuestName[3][16];
extern void vrSettingsSave(void);
extern int vrSettingsLoaded(void);

static const char *const s_faceKept[] = { "-front.jpg", "-front.txt", "-side.jpg", "-side.txt" };

static void faceMigrate(void);

s32 gevrFaceUsed(s32 face)
{
    return face >= 0 && face < GEVR_FACES && VrFaceName[face][0] != '\0';
}

const char *gevrFaceName(s32 face)
{
    return gevrFaceUsed(face) ? VrFaceName[face] : "";
}

s32 gevrFaceLook(s32 face, s32 *chr, s32 *outfit, s32 *head)
{
    if (!gevrFaceUsed(face)) return 0;
    if (chr) *chr = VrFaceChr[face];
    if (outfit) *outfit = VrFaceOutfit[face];
    if (head) *head = VrFaceHead[face];
    return 1;
}

s32 gevrFaceHands(s32 face)
{
    return gevrFaceUsed(face) ? VrFaceHands[face] : 0;
}

/* "$S/photos/face<i><rest>", the full path (fsFullPath's buffer: copy it) */
static const char *facePath(s32 face, const char *rest)
{
    char rel[48];

    snprintf(rel, sizeof(rel), "$S/photos/face%d%s", face, rest);
    return fsFullPath(rel);
}

static s32 fileThere(const char *path)
{
    FILE *f = fopen(path, "rb");

    if (f) fclose(f);
    return f != NULL;
}

/* a whole file, malloc'd (NULL: none, or empty) */
static u8 *fileBytes(const char *path, long *size)
{
    FILE *f = fopen(path, "rb");
    u8 *data = NULL;

    *size = 0;
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) == 0 && (*size = ftell(f)) > 0 && fseek(f, 0, SEEK_SET) == 0
        && (data = (u8 *)malloc((size_t)*size)) != NULL && fread(data, 1, (size_t)*size, f) != (size_t)*size)
    {
        free(data);
        data = NULL;
    }
    fclose(f);
    return data;
}

s32 gevrFacePath(s32 face, char *out, s32 size)
{
    if (!out || size <= 0) return 0;
    out[0] = '\0';
    if (!gevrFaceUsed(face)) return 0;
    snprintf(out, (size_t)size, "%s", facePath(face, ".png"));
    if (fileThere(out)) return 1;
    out[0] = '\0';
    return 0;
}

s32 gevrFaceCount(void)
{
    s32 n = 0;
    s32 i;

    faceMigrate();
    for (i = 0; i < GEVR_FACES; i++) n += gevrFaceUsed(i);
    return n;
}

static s32 seatFace(s32 seat)
{
    if (seat < 0 || seat >= GEVR_PHOTO_SEATS) return -1;
    faceMigrate();
    return gevrFaceUsed(VrSeatFace[seat]) ? VrSeatFace[seat] : -1;
}

s32 gevrFaceOfSeat(s32 seat)
{
    return seatFace(seat);
}

/* the seat's look onto the face */
static void faceKeepLook(s32 face, s32 seat)
{
    VrFaceChr[face] = seat == 0 ? VrMpChr : VrGuestChr[seat - 1];
    VrFaceOutfit[face] = VrMpOutfit[seat];
    VrFaceHead[face] = VrMpHead[seat];
    VrFaceHands[face] = VrMpHands[seat];
}

/* a free place: one with no cut first (a cut there may be another device's face on its
 * way, its name not yet), -1 none */
static s32 faceFree(void)
{
    s32 any = -1;
    s32 i;

    for (i = 0; i < GEVR_FACES; i++)
    {
        if (gevrFaceUsed(i)) continue;
        if (!fileThere(facePath(i, ".png"))) return i;
        if (any < 0) any = i;
    }
    return any;
}

/* a face's line-ups' pictures and fits gone, and its cut (the sync carries that) */
static void faceFilesRemove(s32 face, s32 cut)
{
    char path[FS_MAXPATH + 1];
    s32 i;

    for (i = 0; i < 4; i++) remove(facePath(face, s_faceKept[i]));
    /* a seat that wore the face keeps its pixels while its face number stays: a new face
     * made in the place (or the face deleted and the place reused) would show them */
    for (i = 0; i < GEVR_PHOTO_SEATS; i++)
    {
        if (s_seat[i].face == face) s_seat[i].read = 0;
    }
    snprintf(path, sizeof(path), "%s", facePath(face, ".png"));
    if (cut && fileThere(path))
    {
        remove(path);
        gevrCloudFileSaved(path);
        gevrSyncFileSaved(path);
    }
#ifdef GEVR_WEB
    gevrWebSyncFs();
#endif
}

/* a new face's name: the seat's player's when no face has it, else "Face <n>" */
static void faceDefaultName(s32 face, s32 seat, char *out, s32 size)
{
    const char *name = seat == 0 ? VrPlayerName : VrGuestName[seat - 1];
    s32 i;

    for (i = 0; name[0] && i < GEVR_FACES; i++)
    {
        if (i != face && gevrFaceUsed(i) && strcmp(VrFaceName[i], name) == 0) name = "";
    }
    if (name[0]) snprintf(out, (size_t)size, "%s", name);
    else snprintf(out, (size_t)size, "Face %d", face + 1);
}

s32 gevrFaceNew(s32 seat)
{
    s32 face;

    if (seat < 0 || seat >= GEVR_PHOTO_SEATS) return -1;
    faceMigrate();
    if ((face = faceFree()) < 0)
    {
        sysLogPrintf(LOG_NOTE, "face: all %d places are used", GEVR_FACES);
        return -1;
    }
    faceFilesRemove(face, 1);   /* a cut left in a free place is no one's now */
    faceDefaultName(face, seat, VrFaceName[face], GEVR_FACE_NAME);
    faceKeepLook(face, seat);
    VrSeatFace[seat] = face;
    vrSettingsSave();
    sysLogPrintf(LOG_NOTE, "face: made face %d, \"%s\", for player %d", face, VrFaceName[face], seat + 1);
    return face;
}

void gevrFaceChoose(s32 seat, s32 face)
{
    if (seat < 0 || seat >= GEVR_PHOTO_SEATS) return;
    faceMigrate();
    if (!gevrFaceUsed(face)) face = -1;
    VrSeatFace[seat] = face;
    if (face >= 0)
    {
        if (seat == 0) VrMpChr = VrFaceChr[face];
        else VrGuestChr[seat - 1] = VrFaceChr[face];
        VrMpOutfit[seat] = VrFaceOutfit[face];
        VrMpHead[seat] = VrFaceHead[face];
        VrMpHands[seat] = VrFaceHands[face];
        sysLogPrintf(LOG_NOTE, "face: player %d wears face %d, \"%s\"", seat + 1, face, VrFaceName[face]);
    }
    else sysLogPrintf(LOG_NOTE, "face: player %d wears no face", seat + 1);
    vrSettingsSave();
}

void gevrFaceRename(s32 face, const char *name)
{
    char clean[GEVR_FACE_NAME];
    s32 n = 0;

    if (!gevrFaceUsed(face) || !name) return;
    while (*name == ' ') name++;
    for (; *name && n < GEVR_FACE_NAME - 1; name++)
    {
        if ((u8)*name >= 0x20) clean[n++] = *name;   /* no line ends in the ini */
    }
    while (n > 0 && clean[n - 1] == ' ') n--;
    clean[n] = '\0';
    if (!n) return;
    snprintf(VrFaceName[face], GEVR_FACE_NAME, "%s", clean);
    vrSettingsSave();
    sysLogPrintf(LOG_NOTE, "face: face %d is \"%s\"", face, VrFaceName[face]);
}

void gevrFaceDelete(s32 face)
{
    s32 i;

    if (!gevrFaceUsed(face)) return;
    faceFilesRemove(face, 1);
    sysLogPrintf(LOG_NOTE, "face: face %d, \"%s\", deleted", face, VrFaceName[face]);
    VrFaceName[face][0] = '\0';
    VrFaceChr[face] = VrFaceOutfit[face] = VrFaceHead[face] = VrFaceHands[face] = 0;
    for (i = 0; i < GEVR_PHOTO_SEATS; i++)
    {
        if (VrSeatFace[i] == face) VrSeatFace[i] = -1;
    }
    vrSettingsSave();
}

void gevrFaceLookChanged(s32 seat)
{
    const s32 face = seatFace(seat);

    if (face >= 0) faceKeepLook(face, seat);
}

/*
 * Before the library a seat's photos were $S/photos/player<N>.png (their line-ups'
 * player<N>-front.jpg...): each becomes a face, named and dressed as its seat, which the
 * seat wears; a cut some face has already is that face (another device's migration came
 * first). Once, after the settings are read (before, a face made here would be lost).
 */
static void faceMigrate(void)
{
    static s32 done;
    s32 changed = 0;
    s32 seat;

    if (done || !vrSettingsLoaded()) return;
    done = 1;
    for (seat = 0; seat < GEVR_PHOTO_SEATS; seat++)
    {
        char rel[48];
        char from[FS_MAXPATH + 1];
        char to[FS_MAXPATH + 1];
        long size;
        long other;
        u8 *data;
        u8 *cmp;
        s32 face = -1;
        s32 i;

        snprintf(rel, sizeof(rel), "$S/photos/player%d.png", seat + 1);
        snprintf(from, sizeof(from), "%s", fsFullPath(rel));
        if ((data = fileBytes(from, &size)) == NULL) continue;
        for (i = 0; i < GEVR_FACES && face < 0; i++)
        {
            if (!gevrFaceUsed(i) || (cmp = fileBytes(facePath(i, ".png"), &other)) == NULL) continue;
            if (other == size && memcmp(cmp, data, (size_t)size) == 0) face = i;
            free(cmp);
        }
        free(data);
        if (face < 0)
        {
            if ((face = faceFree()) < 0)
            {
                sysLogPrintf(LOG_WARNING, "photo: %s stays: all %d faces are used", rel, GEVR_FACES);
                continue;
            }
            faceFilesRemove(face, 0);
            snprintf(to, sizeof(to), "%s", facePath(face, ".png"));
            remove(to);   /* Windows: rename does not replace */
            if (rename(from, to) != 0)
            {
                sysLogPrintf(LOG_ERROR, "photo: could not make %s a face: %s", rel, strerror(errno));
                continue;
            }
            gevrCloudFileSaved(to);
            gevrSyncFileSaved(to);
            faceDefaultName(face, seat, VrFaceName[face], GEVR_FACE_NAME);
            faceKeepLook(face, seat);
        }
        else remove(from);   /* the face has it */
        for (i = 0; i < 4; i++)
        {
            /* its line-ups' pictures and fits go with it (a face's own stay) */
            snprintf(rel, sizeof(rel), "$S/photos/player%d%s", seat + 1, s_faceKept[i]);
            snprintf(from, sizeof(from), "%s", fsFullPath(rel));
            snprintf(to, sizeof(to), "%s", facePath(face, s_faceKept[i]));
            if (fileThere(to) || rename(from, to) != 0) remove(from);
        }
        VrSeatFace[seat] = face;
        changed = 1;
        sysLogPrintf(LOG_NOTE, "photo: player %d's photos are face %d, \"%s\", now", seat + 1, face, VrFaceName[face]);
    }
    if (changed)
    {
        vrSettingsSave();
#ifdef GEVR_WEB
        gevrWebSyncFs();
#endif
    }
}

const char *gevrPhotoFileName(s32 seat)
{
    static char name[GEVR_PHOTO_SEATS][32];
    s32 face;

    if (seat < 0 || seat >= GEVR_PHOTO_SEATS || (face = seatFace(seat)) < 0) return NULL;
    snprintf(name[seat], sizeof(name[seat]), "photos/face%d.png", face);
    return name[seat];
}

static void seatRead(s32 seat)
{
    char rel[48];
    GevrImage img;
    const char *name;
    s32 face;

    if (!GEVR_PHOTO_IS_SEAT(seat)) return;   /* others' come over the match connection */
    face = seatFace(seat);
    if (s_seat[seat].read && s_seat[seat].face == face) return;   /* a face worn since: its own */
    s_seat[seat].read = 1;
    s_seat[seat].face = face;
    s_seat[seat].has = 0;
    s_seat[seat].version = ++s_versions;
    memset(s_seat[seat].px, 0, sizeof(s_seat[seat].px));   /* none, until the file says */
    if ((name = gevrPhotoFileName(seat)) == NULL) return;
    snprintf(rel, sizeof(rel), "$S/%s", name);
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

static void keptPath(s32 seat, s32 half, const char *ext, char *out, s32 size);

s32 gevrPhotoSet(s32 seat, s32 half, const u8 *pixels, s32 pitch)
{
    char rel[48];
    char path[FS_MAXPATH + 1];
    char tmp[FS_MAXPATH + 8];
    u8 *px;
    s32 other;
    s32 y;

    if (seat < 0 || seat >= GEVR_PHOTO_SEATS || half < 0 || half > 1) return 0;
    if (seatFace(seat) < 0)
    {
        /* a photo for a seat wearing no face: a new face (a removal: nothing to remove) */
        if (!pixels) return 1;
        if (gevrFaceNew(seat) < 0) return 0;
    }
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
    for (other = 0; other < GEVR_PHOTO_SEATS; other++)
    {
        /* another couch seat wearing the same saved face: its photos too (its read is kept
         * while it wears the face, so it would draw the old ones) */
        if (other == seat || !s_seat[other].read || s_seat[other].face != s_seat[seat].face) continue;
        memcpy(s_seat[other].px, px, sizeof(s_seat[other].px));
        s_seat[other].has = s_seat[seat].has;
        s_seat[other].version = ++s_versions;
    }
    if (!pixels)
    {
        /* its line-up's picture and fit go with it */
        keptPath(seat, half, "jpg", path, sizeof(path));
        remove(path);
        keptPath(seat, half, "txt", path, sizeof(path));
        remove(path);
    }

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

/*
 * GE32's LINE UP FRONT / LINE UP SIDE page. The picture (a picked one, or the one
 * kept beside the half) and its fit; the box shows the cut as the fit takes it
 * (the view, twice the cut's pixels, a dark checkerboard where the picture does not
 * reach), and the FACE preview's head wears the seat's photos with this half cut as
 * it stands (GEVR_PHOTO_LIVE). Done keeps the cut, and beside it the picture and the
 * fit ($S/photos/player<N>-front.jpg and -front.txt, never synced or sent: the
 * sync and the match carry the cut alone), so Line up opens it again as it was.
 */
#define LINEUP_VIEW (GEVR_PHOTO_SIZE * 2)
#define LINEUP_CHECK 12             /* the checkerboard's squares, view pixels */
static GevrImage s_lineup;
static GevrPhotoFit s_fit;
static s32 s_lineupSeat = -1;
static s32 s_lineupHalf;
static s32 s_lineupKept;            /* the picture is the one kept beside the half: Done need not write it */
static s32 s_lineupDirty;           /* the view and the live photos to make again */
static s32 s_lineupWait;            /* draws since they were made (made at most every other) */
static u32 s_lineupVersion;         /* the view's */
static u32 s_liveSeatVersion;       /* the seat's photos the live ones were made from */
static u8 s_view[LINEUP_VIEW * LINEUP_VIEW * 4];

/* "photos/face<i>-front.jpg": what is kept beside the half of the face a seat wears
 * ("" when it wears none) */
static void keptPath(s32 seat, s32 half, const char *ext, char *out, s32 size)
{
    char rel[64];
    const char *name = gevrPhotoFileName(seat);
    const char *dot;

    if (!name)
    {
        out[0] = '\0';
        return;
    }
    dot = strrchr(name, '.');
    snprintf(rel, sizeof(rel), "$S/%.*s-%s.%s", (int)(dot ? dot - name : (long)strlen(name)), name,
             half == GEVR_PHOTO_SIDE ? "side" : "front", ext);
    snprintf(out, (size_t)size, "%s", fsFullPath(rel));
}

/* the half's pixels as gevrPhotoSet keeps them: a check that the cut is still the one lined up */
static u32 halfSum(const u8 *px, s32 pitch)
{
    uLong crc = crc32(0, NULL, 0);
    s32 y;

    for (y = 0; y < GEVR_PHOTO_SIZE; y++) crc = crc32(crc, px + (size_t)y * pitch, GEVR_PHOTO_SIZE * 4);
    return (u32)crc;
}

static void lineupChanged(void)
{
    s_lineupDirty = 1;
}

static void lineupSet(GevrImage *img, const GevrPhotoFit *fit, s32 kept)
{
    gevrImageFree(&s_lineup);
    s_lineup = *img;
    memset(img, 0, sizeof(*img));
    s_fit = *fit;
    fitClamp(&s_lineup, s_lineupHalf, &s_fit);   /* a kept fit's numbers are a file's */
    s_lineupKept = kept;
    lineupChanged();
}

s32 gevrPhotoLineupOpen(const char *path)
{
    GevrImage img;
    GevrPhotoFit fit;

    if (!gevrPhotoDecodeFile(path, &img))
    {
        sysLogPrintf(LOG_WARNING, "photo: %s is not a picture this reads", path);
        return 0;
    }
    gevrPhotoFitStart(&img, s_lineupHalf, &fit);
    fit.mirror = 0;
    lineupSet(&img, &fit, 0);
    sysLogPrintf(LOG_NOTE, "photo: lining up a %dx%d picture", s_lineup.w, s_lineup.h);
    return 1;
}

void gevrPhotoLineupFor(s32 seat, s32 half)
{
    s_lineupSeat = seat;
    s_lineupHalf = half == GEVR_PHOTO_SIDE ? GEVR_PHOTO_SIDE : GEVR_PHOTO_FRONT;
    lineupChanged();
}

s32 gevrPhotoLineupOpenKept(s32 seat, s32 half)
{
    char path[FS_MAXPATH + 1];
    const u8 *px;
    GevrImage img;
    GevrPhotoFit fit;
    s32 w = 0;
    s32 h = 0;
    u32 cut = 0;
    s32 ok = 0;
    FILE *f;
    s32 y;

    gevrPhotoLineupFor(seat, half);
    if (!GEVR_PHOTO_IS_SEAT(seat) || !gevrPhotoHas(seat, half) || !(px = gevrPhotoSeat(seat))) return 0;
    px += (size_t)half * GEVR_PHOTO_SIZE * 4;
    keptPath(seat, half, "txt", path, sizeof(path));
    if ((f = fopen(path, "rb")) != NULL)
    {
        char text[512];
        const size_t n = fread(text, 1, sizeof(text) - 1, f);

        fclose(f);
        text[n] = '\0';
        ok = gevrPhotoFitRead(text, &fit, &w, &h, &cut) && cut == halfSum(px, GEVR_PHOTO_W * 4);
        if (!ok) sysLogPrintf(LOG_NOTE, "photo: player %d's %s photo is not the one lined up here; lining up the cut", seat + 1,
                              half ? "side" : "front");
    }
    if (ok)
    {
        keptPath(seat, half, "jpg", path, sizeof(path));
        ok = gevrPhotoDecodeFile(path, &img) && img.w == w && img.h == h;
        if (!ok) gevrImageFree(&img);
    }
    if (ok)
    {
        lineupSet(&img, &fit, 1);
        sysLogPrintf(LOG_NOTE, "photo: lining up player %d's %s photo again: its %dx%d picture, size %d, turn %d, mirror %s",
                     seat + 1, half ? "side" : "front", s_lineup.w, s_lineup.h, gevrPhotoLineupSize(), gevrPhotoLineupTurn(),
                     s_fit.mirror ? "on" : "off");
        return 1;
    }
    /* none kept here (another device's, or kept before the pictures were): the cut itself */
    img.w = GEVR_PHOTO_SIZE;
    img.h = GEVR_PHOTO_SIZE;
    img.rgba = malloc((size_t)GEVR_PHOTO_SIZE * GEVR_PHOTO_SIZE * 4);
    if (!img.rgba) return 0;
    for (y = 0; y < GEVR_PHOTO_SIZE; y++)
        memcpy(img.rgba + (size_t)y * GEVR_PHOTO_SIZE * 4, px + (size_t)y * GEVR_PHOTO_W * 4, GEVR_PHOTO_SIZE * 4);
    memset(&fit, 0, sizeof(fit));
    fit.cx = fit.cy = fit.span = (f32)GEVR_PHOTO_SIZE;
    fit.cx *= 0.5f;
    fit.cy *= 0.5f;
    lineupSet(&img, &fit, 0);
    sysLogPrintf(LOG_NOTE, "photo: lining up player %d's %s photo again from its cut", seat + 1, half ? "side" : "front");
    return 1;
}

void gevrPhotoLineupClose(void)
{
    gevrImageFree(&s_lineup);
    s_lineupSeat = -1;
    s_lineupVersion = ++s_versions;
    s_seat[GEVR_PHOTO_LIVE].has = 0;
    s_seat[GEVR_PHOTO_LIVE].version = ++s_versions;
}

s32 gevrPhotoLineupActive(void)
{
    return s_lineup.rgba != NULL;
}

void gevrPhotoLineupPicture(s32 *w, s32 *h)
{
    *w = s_lineup.w;
    *h = s_lineup.h;
}

void gevrPhotoLineupGetFit(GevrPhotoFit *fit)
{
    *fit = s_fit;
}

void gevrPhotoLineupSetFit(const GevrPhotoFit *fit)
{
    if (!s_lineup.rgba) return;
    s_fit = *fit;
    fitClamp(&s_lineup, s_lineupHalf, &s_fit);
    lineupChanged();
}

void gevrPhotoLineupWhole(void)
{
    if (!s_lineup.rgba) return;
    gevrPhotoFitWhole(&s_lineup, &s_fit);
    lineupChanged();
}

/* the cut's frame on the picture: across and down a cut pixel, mirrored as the crop reads it */
static void lineupAxes(f32 *ax, f32 *ay, f32 *bx, f32 *by)
{
    const f32 rad = s_fit.turn * (3.14159265f / 180.0f);
    const f32 m = s_fit.mirror ? -1.0f : 1.0f;

    *ax = cosf(rad) * s_fit.span * m;
    *ay = sinf(rad) * s_fit.span * m;
    *bx = -sinf(rad) * s_fit.span;
    *by = cosf(rad) * s_fit.span;
}

void gevrPhotoLineupMove(f32 dx, f32 dy)
{
    f32 ax, ay, bx, by;

    if (!s_lineup.rgba || (dx == 0 && dy == 0)) return;
    /* the picture follows: the cut goes the other way */
    lineupAxes(&ax, &ay, &bx, &by);
    s_fit.cx -= ax * dx + bx * dy;
    s_fit.cy -= ay * dx + by * dy;
    fitClamp(&s_lineup, s_lineupHalf, &s_fit);
    lineupChanged();
}

void gevrPhotoLineupZoom(f32 by)
{
    if (!s_lineup.rgba || by <= 0) return;
    gevrPhotoFitScale(&s_lineup, s_lineupHalf, &s_fit, by);
    lineupChanged();
}

s32 gevrPhotoLineupSize(void)
{
    return s_lineup.rgba ? gevrPhotoFitSize(&s_lineup, s_lineupHalf, &s_fit) : 100;
}

s32 gevrPhotoLineupTurn(void)
{
    return gevrPhotoFitTurn(&s_fit);
}

void gevrPhotoLineupTurnBy(f32 degrees)
{
    if (!s_lineup.rgba) return;
    s_fit.turn += degrees;
    fitClamp(&s_lineup, s_lineupHalf, &s_fit);
    lineupChanged();
}

s32 gevrPhotoLineupMirror(void)
{
    return s_fit.mirror;
}

void gevrPhotoLineupSetMirror(s32 on)
{
    if (!s_lineup.rgba || (on != 0) == (s_fit.mirror != 0)) return;
    s_fit.mirror = on != 0;
    lineupChanged();
}

void gevrPhotoLineupCutToPicture(f32 cu, f32 cv, f32 *u, f32 *v)
{
    f32 ax, ay, bx, by;
    const f32 w = s_lineup.w > 0 ? (f32)s_lineup.w : 1.0f;
    const f32 h = s_lineup.h > 0 ? (f32)s_lineup.h : 1.0f;

    lineupAxes(&ax, &ay, &bx, &by);
    *u = (s_fit.cx + ax * (cu - 0.5f) + bx * (cv - 0.5f)) / w;
    *v = (s_fit.cy + ay * (cu - 0.5f) + by * (cv - 0.5f)) / h;
}

void gevrPhotoLineupPictureToCut(f32 u, f32 v, f32 *cu, f32 *cv)
{
    f32 ax, ay, bx, by;
    const f32 x = u * s_lineup.w - s_fit.cx;
    const f32 y = v * s_lineup.h - s_fit.cy;
    f32 det;

    lineupAxes(&ax, &ay, &bx, &by);
    det = ax * by - bx * ay;
    if (det == 0)
    {
        *cu = *cv = 0.5f;
        return;
    }
    *cu = 0.5f + (x * by - y * bx) / det;
    *cv = 0.5f + (ax * y - ay * x) / det;
}

s32 gevrPhotoLineupMark(s32 i, f32 u, f32 v)
{
    const s32 n = gevrPhotoMarkCount(s_lineupHalf);

    if (!s_lineup.rgba || i < 0 || i >= n) return 0;
    s_fit.mark[i][0] = u;
    s_fit.mark[i][1] = v;
    s_fit.marks = i + 1;
    sysLogPrintf(LOG_NOTE, "photo: marked %s at %.3f,%.3f", gevrPhotoMarkName(s_lineupHalf, i), u, v);
    if (i + 1 < n) return 0;
    if (!gevrPhotoFitMarks(&s_lineup, s_lineupHalf, &s_fit))
    {
        sysLogPrintf(LOG_WARNING, "photo: the points are on top of each other; not fitted");
        return 0;
    }
    lineupChanged();
    sysLogPrintf(LOG_NOTE, "photo: fitted the %s photo to its points: centre %.1f,%.1f, size %d, turn %d, mirror %s",
                 s_lineupHalf ? "side" : "front", s_fit.cx, s_fit.cy, gevrPhotoLineupSize(), gevrPhotoLineupTurn(),
                 s_fit.mirror ? "on" : "off");
    return 1;
}

/* the box's view: the cut at twice its pixels, the checkerboard where the picture is not */
static void lineupView(void)
{
    const f32 rad = s_fit.turn * (3.14159265f / 180.0f);
    const f32 step = s_fit.span / LINEUP_VIEW;
    const f32 c = cosf(rad) * step;
    const f32 s = sinf(rad) * step;
    const f32 m = s_fit.mirror ? -1.0f : 1.0f;
    s32 x;
    s32 y;

    for (y = 0; y < LINEUP_VIEW; y++)
    {
        for (x = 0; x < LINEUP_VIEW; x++)
        {
            u8 *d = s_view + ((size_t)y * LINEUP_VIEW + x) * 4;
            const f32 lx = (x + 0.5f - LINEUP_VIEW * 0.5f) * m;
            const f32 ly = y + 0.5f - LINEUP_VIEW * 0.5f;
            const f32 sx = s_fit.cx + c * lx - s * ly;
            const f32 sy = s_fit.cy + s * lx + c * ly;

            if (sx < 0 || sy < 0 || sx >= s_lineup.w || sy >= s_lineup.h)
            {
                const u8 g = ((x / LINEUP_CHECK) + (y / LINEUP_CHECK)) & 1 ? 50 : 70;   /* GE32's greys */

                d[0] = d[1] = d[2] = g;
            }
            else sample(&s_lineup, sx - 0.5f, sy - 0.5f, d);
            d[3] = 0xFF;
        }
    }
}

s32 gevrPhotoLineupLive(void)
{
    const s32 seat = s_lineupSeat;
    const u8 *px;

    if (!s_lineup.rgba || !GEVR_PHOTO_IS_SEAT(seat)) return -1;
    if (gevrPhotoVersion(seat) != s_liveSeatVersion) s_lineupDirty = 1;   /* its other half changed (a sync) */
    if (s_lineupWait < 1000) s_lineupWait++;
    if (!s_lineupDirty || (s_seat[GEVR_PHOTO_LIVE].has && s_lineupWait < 2)) return GEVR_PHOTO_LIVE;
    /* at most every other draw: a held stick changes it every frame */
    s_lineupWait = 0;
    s_lineupDirty = 0;
    s_liveSeatVersion = gevrPhotoVersion(seat);
    px = gevrPhotoSeat(seat);
    if (px) memcpy(s_seat[GEVR_PHOTO_LIVE].px, px, sizeof(s_seat[0].px));
    else memset(s_seat[GEVR_PHOTO_LIVE].px, 0, sizeof(s_seat[0].px));
    gevrPhotoCropFit(&s_lineup, &s_fit, s_seat[GEVR_PHOTO_LIVE].px + (size_t)s_lineupHalf * GEVR_PHOTO_SIZE * 4,
                     GEVR_PHOTO_W * 4, 1);
    s_seat[GEVR_PHOTO_LIVE].has = 1;
    s_seat[GEVR_PHOTO_LIVE].version = ++s_versions;
    lineupView();
    s_lineupVersion = ++s_versions;
    return GEVR_PHOTO_LIVE;
}

static s32 writeBytes(const char *path, const u8 *data, s32 size)
{
    char tmp[FS_MAXPATH + 8];
    FILE *f;
    s32 ok;

    if (!path[0]) return 0;
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    if ((f = fopen(tmp, "wb")) == NULL) return 0;
    ok = fwrite(data, 1, (size_t)size, f) == (size_t)size;
    ok = fclose(f) == 0 && ok;
    if (ok && rename(tmp, path) != 0)
    {
        remove(path);   /* Windows: rename does not replace */
        ok = rename(tmp, path) == 0;
    }
    if (!ok) remove(tmp);
    return ok;
}

/* the picture kept beside the half: a JPEG (a phone's picture is some 150 KB at 1024) */
static s32 keptPictureWrite(s32 seat, s32 half)
{
    char path[FS_MAXPATH + 1];
    struct packOut o;
    u8 *rgb = malloc((size_t)s_lineup.w * s_lineup.h * 3);
    s32 i;
    s32 ok;

    if (!rgb) return 0;
    for (i = 0; i < s_lineup.w * s_lineup.h; i++) memcpy(rgb + i * 3, s_lineup.rgba + i * 4, 3);
    o.cap = 64 * 1024;
    o.size = 0;
    o.data = (u8 *)malloc((size_t)o.cap);
    ok = o.data && stbi_write_jpg_to_func(packWrite, &o, s_lineup.w, s_lineup.h, 3, rgb, 92) && o.data && o.size > 0;
    free(rgb);
    keptPath(seat, half, "jpg", path, sizeof(path));
    ok = ok && writeBytes(path, o.data, o.size);
    free(o.data);
    return ok;
}

s32 gevrPhotoLineupKeep(s32 seat, s32 half)
{
    static u8 cut[GEVR_PHOTO_SIZE * GEVR_PHOTO_SIZE * 4];
    char path[FS_MAXPATH + 1];
    char text[512];
    s32 w;
    s32 h;

    if (!s_lineup.rgba || !GEVR_PHOTO_IS_SEAT(seat)) return 0;
    if (seatFace(seat) < 0 && gevrFaceNew(seat) < 0) return 0;   /* a face to keep it in */
    gevrPhotoCropFit(&s_lineup, &s_fit, cut, GEVR_PHOTO_SIZE * 4, 0);
    sysLogPrintf(LOG_NOTE, "photo: kept the square at %d,%d, %d across, turned %d, mirror %s, of a %dx%d picture",
                 (s32)s_fit.cx, (s32)s_fit.cy, (s32)s_fit.span, gevrPhotoLineupTurn(), s_fit.mirror ? "on" : "off",
                 s_lineup.w, s_lineup.h);
    /* the picture and the fit beside the cut, for Line up; then the cut (its save syncs the files) */
    fsCreateDir("$S/photos");
    if (!s_lineupKept || s_lineupSeat != seat || s_lineupHalf != half)
        s_lineupKept = keptPictureWrite(seat, half);
    w = s_lineup.w;
    h = s_lineup.h;
    keptPath(seat, half, "txt", path, sizeof(path));
    if (!s_lineupKept || !gevrPhotoFitWrite(&s_fit, w, h, halfSum(cut, GEVR_PHOTO_SIZE * 4), text, sizeof(text))
        || !writeBytes(path, (const u8 *)text, (s32)strlen(text)))
    {
        sysLogPrintf(LOG_WARNING, "photo: could not keep the %s photo's picture for its line-up", half ? "side" : "front");
        remove(path);
    }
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
        /* the box's view of the cut (gevrPhotoLineupLive makes it) */
        if (!s_lineup.rgba) return 0;
        *rgba = s_view;
        *w = LINEUP_VIEW;
        *h = LINEUP_VIEW;
        return 1;
    }
    *rgba = gevrPhotoSeat(which);
    if (!*rgba) return 0;
    *w = GEVR_PHOTO_W;
    *h = GEVR_PHOTO_H;
    return 1;
}
