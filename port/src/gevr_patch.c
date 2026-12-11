/*
 * IPS, BPS and VCDIFF (RFC 3284, as xdelta3 writes it without secondary
 * compression) for "rom" mod packs (docs/rom-hack-converter.md). The same
 * formats as tools/gevr_romhack.py and tools/gex/vcdiff_apply.py, which the
 * converter uses; port/tests/test_patch.py holds the two to the same bytes.
 */
#include "gevr_patch.h"
#include "../vr/miniz/miniz.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void *fail(char *why, size_t whyLen, const char *fmt, ...)
{
    va_list ap;

    if (why && whyLen) {
        va_start(ap, fmt);
        vsnprintf(why, whyLen, fmt, ap);
        va_end(ap);
    }
    return NULL;
}

int gevrPatchKind(const uint8_t *patch, size_t len)
{
    if (!patch) {
        return GEVR_PATCH_UNKNOWN;
    }
    if (len >= 8 && !memcmp(patch, "PATCH", 5)) {
        return GEVR_PATCH_IPS;
    }
    if (len >= 16 && !memcmp(patch, "BPS1", 4)) {
        return GEVR_PATCH_BPS;
    }
    if (len >= 5 && patch[0] == 0xd6 && patch[1] == 0xc3 && patch[2] == 0xc4 && patch[3] == 0) {
        return GEVR_PATCH_VCDIFF;
    }
    return GEVR_PATCH_UNKNOWN;
}

static uint32_t be16(const uint8_t *p)
{
    return ((uint32_t)p[0] << 8) | p[1];
}

static uint32_t be24(const uint8_t *p)
{
    return ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | p[2];
}

static uint32_t le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

/* ---- IPS: records of (offset, bytes) or (offset, run), "EOF", maybe a new size ---- */

/* The records once to size the target (write NULL), then again to write them. */
static int ipsWalk(const uint8_t *p, size_t n, uint8_t *out, size_t *need, size_t *trunc, char *why, size_t whyLen)
{
    size_t pos = 5;

    *trunc = (size_t)-1;
    for (;;) {
        size_t off, size, end;

        if (pos + 3 > n) {
            fail(why, whyLen, "the IPS patch has no EOF mark");
            return -1;
        }
        if (!memcmp(p + pos, "EOF", 3)) {
            pos += 3;
            if (pos + 3 == n) {
                *trunc = be24(p + pos);
            }
            return 0;
        }
        if (pos + 5 > n) {
            fail(why, whyLen, "the IPS patch ends inside a record");
            return -1;
        }
        off = be24(p + pos);
        size = be16(p + pos + 3);
        pos += 5;
        if (size == 0) {
            if (pos + 3 > n) {
                fail(why, whyLen, "the IPS patch ends inside a run");
                return -1;
            }
            size = be16(p + pos);
            end = off + size;
            if (out) {
                memset(out + off, p[pos + 2], size);
            }
            pos += 3;
        } else {
            if (pos + size > n) {
                fail(why, whyLen, "the IPS patch ends inside a record's bytes");
                return -1;
            }
            end = off + size;
            if (out) {
                memcpy(out + off, p + pos, size);
            }
            pos += size;
        }
        if (end > *need) {
            *need = end;
        }
    }
}

static uint8_t *applyIps(const uint8_t *src, size_t srcLen, const uint8_t *p, size_t n, size_t maxOut, size_t *outLen,
                         char *why, size_t whyLen)
{
    size_t need = srcLen, trunc;
    uint8_t *out;

    if (ipsWalk(p, n, NULL, &need, &trunc, why, whyLen) != 0) {
        return NULL;
    }
    if (need > maxOut) {
        return fail(why, whyLen, "the IPS patch builds more than %u MB", (unsigned)(maxOut >> 20));
    }
    out = (uint8_t *)malloc(need ? need : 1);
    if (!out) {
        return fail(why, whyLen, "out of memory for the patched cartridge");
    }
    memcpy(out, src, srcLen);
    memset(out + srcLen, 0, need - srcLen);
    if (ipsWalk(p, n, out, &need, &trunc, why, whyLen) != 0) {
        free(out);
        return NULL;
    }
    *outLen = trunc < need ? trunc : need;
    return out;
}

/* ---- BPS (beat): source/target reads and relative copies, CRC-32s at the end ---- */

typedef struct {
    const uint8_t *p;
    size_t pos, end;
    int bad;
} Reader;

static uint64_t bpsNumber(Reader *r)
{
    uint64_t data = 0, shift = 1;

    for (;;) {
        uint8_t x;

        if (r->pos >= r->end || shift > ((uint64_t)1 << 56)) {
            r->bad = 1;
            return 0;
        }
        x = r->p[r->pos++];
        data += (uint64_t)(x & 0x7f) * shift;
        if (x & 0x80) {
            return data;
        }
        shift <<= 7;
        data += shift;
    }
}

static uint8_t *applyBps(const uint8_t *src, size_t srcLen, const uint8_t *p, size_t n, size_t maxOut, size_t *outLen,
                         char *why, size_t whyLen)
{
    Reader r = { p, 4, n - 12, 0 };
    uint64_t srcSize, dstSize, meta;
    int64_t srcRel = 0, dstRel = 0;
    size_t at = 0;
    uint8_t *out;

    if ((uint32_t)mz_crc32(MZ_CRC32_INIT, p, n - 4) != le32(p + n - 4)) {
        return fail(why, whyLen, "the BPS patch is damaged (its checksum doesn't match)");
    }
    if ((uint32_t)mz_crc32(MZ_CRC32_INIT, src, srcLen) != le32(p + n - 12)) {
        return fail(why, whyLen, "the BPS patch is for a different cartridge");
    }
    srcSize = bpsNumber(&r);
    dstSize = bpsNumber(&r);
    meta = bpsNumber(&r);
    if (r.bad || srcSize != srcLen || meta > r.end - r.pos) {
        return fail(why, whyLen, "the BPS patch's header doesn't fit this cartridge");
    }
    if (dstSize > maxOut || dstSize == 0) {
        return fail(why, whyLen, "the BPS patch builds %llu bytes", (unsigned long long)dstSize);
    }
    r.pos += (size_t)meta;
    out = (uint8_t *)malloc((size_t)dstSize);
    if (!out) {
        return fail(why, whyLen, "out of memory for the patched cartridge");
    }
    while (r.pos < r.end) {
        const uint64_t token = bpsNumber(&r);
        const uint64_t len = (token >> 2) + 1;
        uint64_t d;

        if (r.bad || len > dstSize - at) {
            break;
        }
        switch (token & 3) {
        case 0:   /* SourceRead */
            if (at + len > srcLen) {
                r.bad = 1;
                break;
            }
            memcpy(out + at, src + at, (size_t)len);
            at += (size_t)len;
            break;
        case 1:   /* TargetRead */
            if (len > r.end - r.pos) {
                r.bad = 1;
                break;
            }
            memcpy(out + at, p + r.pos, (size_t)len);
            r.pos += (size_t)len;
            at += (size_t)len;
            break;
        case 2:   /* SourceCopy */
            d = bpsNumber(&r);
            srcRel += (d & 1) ? -(int64_t)(d >> 1) : (int64_t)(d >> 1);
            if (r.bad || srcRel < 0 || (uint64_t)srcRel + len > srcLen) {
                r.bad = 1;
                break;
            }
            memcpy(out + at, src + srcRel, (size_t)len);
            srcRel += (int64_t)len;
            at += (size_t)len;
            break;
        default:  /* TargetCopy: may overlap what it writes, byte by byte */
            d = bpsNumber(&r);
            dstRel += (d & 1) ? -(int64_t)(d >> 1) : (int64_t)(d >> 1);
            if (r.bad || dstRel < 0 || (uint64_t)dstRel >= at) {
                r.bad = 1;
                break;
            }
            for (uint64_t k = 0; k < len; k++) {
                out[at++] = out[dstRel++];
            }
            break;
        }
        if (r.bad) {
            break;
        }
    }
    if (r.bad || at != dstSize) {
        free(out);
        return fail(why, whyLen, "the BPS patch is damaged (a step reaches outside the cartridge)");
    }
    if ((uint32_t)mz_crc32(MZ_CRC32_INIT, out, at) != le32(p + n - 8)) {
        free(out);
        return fail(why, whyLen, "the BPS patch built the wrong cartridge (its checksum doesn't match)");
    }
    *outLen = at;
    return out;
}

/* ---- VCDIFF (RFC 3284) with xdelta3's Adler-32 per window ---- */

enum { V_NOOP, V_ADD, V_RUN, V_COPY };

typedef struct {
    uint8_t type[2], size[2], mode[2];
} Code;

static void vcdiffTable(Code t[256])
{
    int i = 0, s, mode, add, copy;

    memset(t, 0, sizeof(Code) * 256);
    t[i].type[0] = V_RUN, i++;
    for (s = 0; s < 18; s++) {
        t[i].type[0] = V_ADD, t[i].size[0] = (uint8_t)s, i++;
    }
    for (mode = 0; mode < 9; mode++) {
        t[i].type[0] = V_COPY, t[i].mode[0] = (uint8_t)mode, i++;
        for (s = 4; s < 19; s++) {
            t[i].type[0] = V_COPY, t[i].size[0] = (uint8_t)s, t[i].mode[0] = (uint8_t)mode, i++;
        }
    }
    for (mode = 0; mode < 6; mode++) {
        for (add = 1; add < 5; add++) {
            for (copy = 4; copy < 7; copy++) {
                t[i].type[0] = V_ADD, t[i].size[0] = (uint8_t)add;
                t[i].type[1] = V_COPY, t[i].size[1] = (uint8_t)copy, t[i].mode[1] = (uint8_t)mode, i++;
            }
        }
    }
    for (mode = 6; mode < 9; mode++) {
        for (add = 1; add < 5; add++) {
            t[i].type[0] = V_ADD, t[i].size[0] = (uint8_t)add;
            t[i].type[1] = V_COPY, t[i].size[1] = 4, t[i].mode[1] = (uint8_t)mode, i++;
        }
    }
    for (mode = 0; mode < 9; mode++) {
        t[i].type[0] = V_COPY, t[i].size[0] = 4, t[i].mode[0] = (uint8_t)mode;
        t[i].type[1] = V_ADD, t[i].size[1] = 1, i++;
    }
}

static uint8_t vByte(Reader *r)
{
    if (r->pos >= r->end) {
        r->bad = 1;
        return 0;
    }
    return r->p[r->pos++];
}

static uint64_t vNumber(Reader *r)
{
    uint64_t v = 0;

    for (int i = 0; i < 9; i++) {
        const uint8_t b = vByte(r);

        if (r->bad) {
            return 0;
        }
        v = (v << 7) | (b & 0x7f);
        if (!(b & 0x80)) {
            return v;
        }
    }
    r->bad = 1;
    return 0;
}

static uint8_t *applyVcdiff(const uint8_t *src, size_t srcLen, const uint8_t *p, size_t n, size_t maxOut,
                            size_t *outLen, char *why, size_t whyLen)
{
    Code table[256];
    Reader r = { p, 4, n, 0 };
    uint8_t *out = NULL;
    size_t len = 0, cap = 0;
    unsigned window = 0;
    uint8_t hdr;

    vcdiffTable(table);
    hdr = vByte(&r);
    if (hdr & 0x01) {
        return fail(why, whyLen, "the xdelta patch uses secondary compression; make it again with xdelta3 -S none");
    }
    if (hdr & 0x02) {
        return fail(why, whyLen, "the xdelta patch uses its own code table, which isn't supported");
    }
    if (hdr & 0x04) {
        const uint64_t app = vNumber(&r);

        if (r.bad || app > r.end - r.pos) {
            return fail(why, whyLen, "the xdelta patch's header is damaged");
        }
        r.pos += (size_t)app;
    }
    while (!r.bad && r.pos < r.end) {
        const uint8_t win = vByte(&r);
        const uint8_t *seg = NULL;
        uint64_t segLen = 0, segPos = 0, tlen, dlen, ilen, alen;
        uint32_t checksum = 0;
        int fromOut = 0;
        uint64_t nearC[4] = { 0 }, same[3 * 256];
        int nearI = 0;
        uint8_t *tgt;
        size_t t = 0;
        Reader data, inst, addr;

        memset(same, 0, sizeof(same));
        if ((win & 0x03) == 0x03) {
            r.bad = 1;
            break;
        }
        if (win & 0x03) {
            segLen = vNumber(&r);
            segPos = vNumber(&r);
            fromOut = !(win & 0x01);
            if (r.bad || segPos > (fromOut ? len : srcLen) || segLen > (fromOut ? len : srcLen) - segPos) {
                free(out);
                return fail(why, whyLen, "xdelta window %u copies from outside the cartridge", window);
            }
        }
        vNumber(&r);   /* the delta encoding's length */
        tlen = vNumber(&r);
        if (vByte(&r) != 0) {
            free(out);
            return fail(why, whyLen, "xdelta window %u is compressed, which isn't supported", window);
        }
        dlen = vNumber(&r);
        ilen = vNumber(&r);
        alen = vNumber(&r);
        if (win & 0x04) {
            checksum = (uint32_t)vByte(&r) << 24;
            checksum |= (uint32_t)vByte(&r) << 16;
            checksum |= (uint32_t)vByte(&r) << 8;
            checksum |= vByte(&r);
        }
        if (r.bad || dlen > r.end - r.pos || ilen > r.end - r.pos - dlen || alen > r.end - r.pos - dlen - ilen) {
            break;
        }
        if (tlen > maxOut - len) {
            free(out);
            return fail(why, whyLen, "the xdelta patch builds more than %u MB", (unsigned)(maxOut >> 20));
        }
        if (len + tlen > cap) {
            size_t want = cap ? cap : ((size_t)16 << 20);
            uint8_t *grown;

            while (want < len + tlen) {
                want = want > maxOut / 2 ? maxOut : want * 2;
            }
            grown = (uint8_t *)realloc(out, want ? want : 1);
            if (!grown) {
                free(out);
                return fail(why, whyLen, "out of memory for the patched cartridge");
            }
            out = grown;
            cap = want;
        }
        seg = fromOut ? out + segPos : src + segPos;
        tgt = out + len;
        data = (Reader){ p, r.pos, r.pos + (size_t)dlen, 0 };
        inst = (Reader){ p, data.end, data.end + (size_t)ilen, 0 };
        addr = (Reader){ p, inst.end, inst.end + (size_t)alen, 0 };
        r.pos = addr.end;

        while (!inst.bad && !data.bad && !addr.bad && inst.pos < inst.end) {
            const Code *c = &table[vByte(&inst)];

            for (int half = 0; half < 2 && !inst.bad && !data.bad && !addr.bad; half++) {
                const int type = c->type[half];
                uint64_t size = c->size[half], a;

                if (type == V_NOOP) {
                    continue;
                }
                if (size == 0) {
                    size = vNumber(&inst);
                }
                if (inst.bad || size > tlen - t) {
                    inst.bad = 1;
                    break;
                }
                if (type == V_ADD) {
                    if (size > data.end - data.pos) {
                        data.bad = 1;
                        break;
                    }
                    memcpy(tgt + t, p + data.pos, (size_t)size);
                    data.pos += (size_t)size;
                    t += (size_t)size;
                    continue;
                }
                if (type == V_RUN) {
                    const uint8_t b = vByte(&data);

                    memset(tgt + t, b, (size_t)size);
                    t += (size_t)size;
                    continue;
                }
                {
                    const uint64_t here = segLen + t;
                    const int mode = c->mode[half];

                    if (mode == 0) {
                        a = vNumber(&addr);
                    } else if (mode == 1) {
                        const uint64_t back = vNumber(&addr);

                        a = back <= here ? here - back : here;
                    } else if (mode < 6) {
                        a = nearC[mode - 2] + vNumber(&addr);
                    } else {
                        a = same[(mode - 6) * 256 + vByte(&addr)];
                    }
                    if (addr.bad || a >= here) {
                        addr.bad = 1;
                        break;
                    }
                    nearC[nearI] = a;
                    nearI = (nearI + 1) & 3;
                    same[a % (3 * 256)] = a;
                    if (a + size <= segLen) {
                        memcpy(tgt + t, seg + a, (size_t)size);
                        t += (size_t)size;
                    } else {
                        /* reaches into this window's own target, maybe the bytes it is writing */
                        for (uint64_t k = 0; k < size; k++, t++) {
                            const uint64_t u = a + k;

                            tgt[t] = u < segLen ? seg[u] : tgt[u - segLen];
                        }
                    }
                }
            }
        }
        if (inst.bad || data.bad || addr.bad || t != tlen) {
            free(out);
            return fail(why, whyLen, "xdelta window %u is damaged", window);
        }
        if ((win & 0x04) && (uint32_t)mz_adler32(MZ_ADLER32_INIT, tgt, t) != checksum) {
            free(out);
            return fail(why, whyLen, "the xdelta patch is for a different cartridge (window %u's checksum doesn't match)",
                        window);
        }
        len += t;
        window++;
    }
    if (r.bad || len == 0) {
        free(out);
        return fail(why, whyLen, "the xdelta patch is damaged");
    }
    *outLen = len;
    return out;
}

uint8_t *gevrPatchApply(const uint8_t *source, size_t sourceLen, const uint8_t *patch, size_t patchLen,
                        size_t maxOut, size_t *outLen, char *why, size_t whyLen)
{
    *outLen = 0;
    if (!source || !patch) {
        return fail(why, whyLen, "nothing to patch");
    }
    switch (gevrPatchKind(patch, patchLen)) {
    case GEVR_PATCH_IPS:
        return applyIps(source, sourceLen, patch, patchLen, maxOut, outLen, why, whyLen);
    case GEVR_PATCH_BPS:
        return applyBps(source, sourceLen, patch, patchLen, maxOut, outLen, why, whyLen);
    case GEVR_PATCH_VCDIFF:
        return applyVcdiff(source, sourceLen, patch, patchLen, maxOut, outLen, why, whyLen);
    default:
        return fail(why, whyLen, "the patch isn't IPS, BPS or xdelta");
    }
}
