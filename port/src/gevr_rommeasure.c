/* Native counterpart of tools/gevr_romhack_measure.py. All cartridge words
 * are big endian. No addresses from the cartridge are host pointers. */
#include "gevr_rommeasure.h"
#include "gevr_sha256.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

typedef uint32_t Word;
typedef uint8_t Byte;
#define COUNT(a) (sizeof(a) / sizeof((a)[0]))
#define DATA 0x80020d90u
#define GAME 0x7f000000u
#define START 0x34b30u
#define END 0x117880u
#define OFF(va) ((va) - GAME + START)
#define OP(x) ((x) >> 26)
#define RS(x) (((x) >> 21) & 31)
#define RT(x) (((x) >> 16) & 31)
#define RD(x) (((x) >> 11) & 31)
#define IMM(x) ((int16_t)(x))
#define MINIMUM(a, b) ((a) < (b) ? (a) : (b))

typedef struct {
    const Byte *rom;
    Word len;
    Byte *data;
    Word size;
    struct {
        Word va, rom, len;
    } piece[3];
    unsigned pieces;
} RomMeasureImage;
typedef struct {
    char *p;
    size_t left;
} Output;
static void emit(Output *out, const char *fmt, ...)
{
    if (!out->left)
        return;
    va_list args;
    va_start(args, fmt);
    int n = vsnprintf(out->p, out->left, fmt, args);
    va_end(args);
    if (n < 0 || (size_t)n >= out->left) {
        out->left = 0;
        return;
    }
    out->p += n;
    out->left -= n;
}

static Word half(const Byte *p) { return p[0] * 256u + p[1]; }

static Word word(const Byte *p) { return (half(p) << 16) | half(p + 2); }

static Word game(const RomMeasureImage *im, Word va) { return word(im->rom + OFF(va)); }

static int init(RomMeasureImage *im, const Byte *rom, size_t len)
{
    if (!rom || len < END + 128 || len > 0x4000000 || word(rom) != 0x80371240)
        return 0;
    im->rom = rom;
    im->len = (Word)len;
    im->data = malloc(0x400000);
    z_stream z = {0};
    if (!im->data || inflateInit2(&z, -MAX_WBITS) != Z_OK)
        return 0;
    z.next_in = (Byte *)rom + 0x21992;
    z.avail_in = START - 0x21992;
    z.next_out = im->data;
    z.avail_out = 0x400000;
    int ok = inflate(&z, Z_FINISH) == Z_STREAM_END;
    im->size = z.total_out;
    inflateEnd(&z);
    return ok && im->size >= 0x12b94 + 32 * 56;
}

static int fits(Word off, Word n, Word size) { return off <= size && n <= size - off; }

static const Byte *window(const RomMeasureImage *im, Word va, Word n)
{
    if (fits(va - DATA, n, im->size))
        return im->data + (va - DATA);
    for (unsigned i = 0; i < im->pieces; i++) {
        Word d = va - im->piece[i].va;
        if (fits(d, n, im->piece[i].len))
            return im->rom + im->piece[i].rom + d;
    }
    return NULL;
}

static int low(Word x)
{
    switch (OP(x)) {
    case 9:
    case 13:
    case 32:
    case 33:
    case 35:
    case 36:
    case 37:
    case 40:
    case 41:
    case 43:
    case 49:
        return 1;
    }
    return 0;
}

static Word pair(Word hi, Word lo)
{
    return (hi << 16) + (OP(lo) == 13 ? (Word)(uint16_t)lo : (Word)IMM(lo));
}

/* Indices 0..7 are the raw banks in gevrRomLayout order. The remaining
 * addresses are the retail targets used to identify relocated pairs. */
enum {
    IMAGES = 8,
    BANK,
    CHRS,
    PROPS,
    EXPLOSIONS,
    HATS,
    MP,
    ANIM,
    GLOBAL,
    LOGO,
    STRINGS,
    TABLE1,
    TABLE2,
    FIELDS
};
static const Word retail[FIELDS] = {0x2e63f0,   0x2e88a0,   0x3b4450,   0x3b87f0, 0x419790,   0x2ebde0,
                                    0x2f19a0,   0x2a4d50,   0x80049300, 0x8f7df0, 0x8003de10, 0x8003a228,
                                    0x8003b224, 0x8003e464, 0x8002b198, 0x28e980, 0x29d160,   0x29e560,
                                    0x800241bc, 0x80029d6c, 0x8002a04c};
static const Word lengths[] = {0x24b0, 0x3540, 0x43a0, 0x60fa0, 0x1eed0, 0x5bc0, 0xc2ab0, 107890};
typedef struct {
    Word at[FIELDS], globalSite, pools, tracks;
    int moved[FIELDS], trackState;
} Layout;
static Word tracks(const RomMeasureImage *im)
{
    for (Word va = 0x8004eb10; va < DATA + im->size; va += 8) {
        const Byte *p = window(im, va, 2);
        if (!p || !half(p))
            return va + 8;
    }
    return 0;
}

/* Follow the first low-half use for music and global DMA. For table
 * relocations keep LUI registers live through indexed address additions. */
static int scan(Layout *l, const RomMeasureImage *b, const RomMeasureImage *h, Word start, Word end)
{
    Word reg[32] = {0}, music = tracks(b);
    int clear = 0;
    for (Word i = start; i < end; i += 4) {
        Word w = word(b->rom + i), x = word(h->rom + i), s = RS(w), t = RT(w);
        if ((x & 0xfc00ff00) == 0x3c007f00) {
            for (Word k = i + 4; k <= i + 28; k += 4) {
                Word y = word(h->rom + k);
                if (OP(y) != 36 || RS(y) != RT(x))
                    continue;
                Word va = pair(x, y);
                if (OFF(va) >= START && OFF(va) < END && (x != w || y != word(b->rom + k)) &&
                    (!l->pools || va < l->pools))
                    l->pools = va;
                break;
            }
        }
        if (OP(w) == 15) {
            reg[t] = i;
            for (Word k = i + 4; k < i + 96; k += 4) {
                Word y = word(b->rom + k);
                if (OP(y) == 15 && RT(y) == t)
                    break;
                if (!low(y) || RS(y) != t)
                    continue;
                Word v = pair(w, y), z = word(h->rom + k);
                if (v == retail[GLOBAL] && !l->globalSite)
                    l->globalSite = k;
                if (v == music && OP(x) == 15 && low(z) && RS(z) == RT(x)) {
                    Word a = pair(x, z);
                    if (!l->trackState) {
                        l->tracks = a;
                        l->trackState = 1;
                    } else if (l->tracks != a)
                        l->trackState = 2;
                }
                break;
            }
        } else if (low(w)) {
            if (reg[s] && i - reg[s] <= 128) {
                Word hi = word(b->rom + reg[s]), newhi = word(h->rom + reg[s]);
                if ((w != x || newhi != hi) && OP(newhi) == 15 && low(x) &&
                    !(i == OFF(0x7f0ccc80) && reg[s] == OFF(0x7f0ccc70) && newhi == 0x3c197f0e &&
                      x == 0x37390d50)) {
                    for (int f = 0; f < FIELDS; f++) {
                        Word d = pair(hi, w) - retail[f];
                        Word stride = f == CHRS ? 20 : f == PROPS || f == MP ? 12 : f == EXPLOSIONS ? 14 : 1;
                        if (d >= stride)
                            continue;
                        Word value = pair(newhi, x) - d;
                        if (l->moved[f] && l->at[f] != value)
                            return 0;
                        l->at[f] = value;
                        l->moved[f] = 1;
                    }
                }
            }
            if (OP(w) < 40)
                reg[t] = 0;
        } else if (!OP(w) && !((w & 63) == 33 && (RD(w) == s || RD(w) == t)))
            reg[RD(w)] = 0;
        if (clear) {
            memset(reg, 0, sizeof(reg));
            clear = 0;
        } else if (OP(w) == 2 || OP(w) == 3)
            clear = 1;
    }
    return 1;
}

/* Recognize Expansion Pak copy loops reached by jumps into inflated data. */
static int pieces(RomMeasureImage *h)
{
    Byte *seen = calloc(h->size / 4 + 1, 1);
    if (!seen)
        return 0;
    unsigned budget = 4000000;
    for (Word off = 0x1000; off < END; off += 4) {
        if (off == 0x21990)
            off = START;
        Word w = word(h->rom + off);
        if (OP(w) != 2 && OP(w) != 3)
            continue;
        Word at = ((w << 2 & 0xfffffff) | 0x80000000) - DATA;
        if (at >= h->size || seen[at / 4])
            continue;
        seen[at / 4] = 1;
        Word r[32] = {0}, known = 0;
        for (Word i = at; i + 4 <= h->size && i - at < 1024; i += 4) {
            if (!budget--)
                goto fail;
            Word x = word(h->data + i), s = RS(x), t = RT(x), op = OP(x);
            if (op == 15) {
                r[t] = x << 16;
                known |= 1u << t;
            } else if ((op == 13 || op == 9) && (known >> s & 1)) {
                r[t] = op == 13 ? r[s] | (uint16_t)x : r[s] + IMM(x);
                known |= 1u << t;
            } else if (op == 5 && IMM(x) < 0 && (known >> s & 1) && (known >> t & 1)) {
                Word from = i + 4 + 4 * IMM(x), delta[32] = {0}, dst = 32;
                int load = 0;
                if (from < at)
                    continue;
                for (Word k = from; k < i; k += 4) {
                    if (!budget--)
                        goto fail;
                    Word y = word(h->data + k);
                    if (OP(y) == 9 && RS(y) == RT(y))
                        delta[RS(y)] += IMM(y);
                    if (OP(y) == 35 && RS(y) == s)
                        load = 1;
                    if (OP(y) == 43 && dst == 32 && (known >> RS(y) & 1))
                        dst = RS(y);
                }
                Word src = r[s] - delta[s];
                if (load && dst < 32 && src >= 0xb0000000) {
                    Word va = r[dst] - delta[dst], rom = src - 0xb0000000, len = r[t] - src + 4;
                    if (h->pieces == 3 || !len || !fits(rom, len, h->len) ||
                        !fits(va - 0x80400000, len, 0x400000))
                        goto fail;
                    h->piece[h->pieces].va = va;
                    h->piece[h->pieces].rom = rom;
                    h->piece[h->pieces++].len = len;
                }
            } else if (op == 2 || op == 3 || (!op && (x & 63) == 8))
                break;
        }
    }
    free(seen);
    return 1;
fail:
    free(seen);
    return 0;
}

/* Known editor instructions and Footsteps block signatures from gevr_romhack.py. */
static int compact(const RomMeasureImage *b, const RomMeasureImage *h)
{
    static const struct {
        Word off, value;
    } sites[] = {
        {0x3570c, 0x3c01007f},  {0x35730, 0x3c01007f},  {0x3573c, 0x3c01007f}, {0x3574c, 0x84a40},
        {0x35750, 0x95242},     {0x35758, 0x8c450004},  {0x3576c, 0x24420004}, {0x35774, 0x3c01007f},
        {0x702e8, 0xb6080},     {0x70414, 0xd7080},     {0x837d4, 0x2c880},    {0x991c0, 0xc7880},
        {0x993d4, 0xb7080},     {0xf0160, 0x40880},     {0xf0164, 0x3c028005}, {0xf0168, 0x411021},
        {0xf016c, 0x90429301},  {0xf0170, 0x3e00008},   {0xf0174, 0x211c2},    {0x1007c0, 0x95080},
        {0x1007cc, 0x8c470004}, {0x1007d0, 0x3c01007f},
    };
    for (unsigned i = 0; i < COUNT(sites); i++) {
        Word off = sites[i].off;
        if (word(h->rom + off) == sites[i].value && word(b->rom + off) != sites[i].value)
            return 1;
    }
    return 0;
}

static int footsteps(const RomMeasureImage *b, const RomMeasureImage *h)
{
    static const struct {
        Word off, len;
        const char *prefix;
    } blocks[] = {
        {0x5630, 96, "6e909fd72cb2a398"}, {0x6978, 4, "df3f619804a92fdb"},  {0x9898, 8, "cb54b4b9926c1016"},
        {0xb938, 56, "1ba2098462cd2cfc"}, {0x19784, 8, "0be9893733cbdab3"}, {0x4de04, 8, "6b624908e75b19d9"},
        {0x58438, 8, "3a313283ef1f0d96"}, {0x68d80, 8, "abaf5ee81a8d94ea"}, {0x6abd0, 4, "6f2664f645d56a28"},
        {0x6d778, 4, "bae2d5a644032346"}, {0xbb7a8, 8, "9edbacac6a5bcc38"}, {0xbb8c4, 8, "9edbacac6a5bcc38"},
        {0xbba28, 8, "9edbacac6a5bcc38"}, {0xbbda8, 4, "798bc884c123c03d"}, {0xbe2f0, 4, "78c7e9cb64305564"},
        {0xbee58, 4, "b547b8b16f4327ec"}, {0xd95b4, 8, "4d39fabe78954899"}, {0xf602c, 84, "b9c5c9d3fe962f63"},
    };
    for (unsigned i = 0; i < COUNT(blocks); i++) {
        Word off = blocks[i].off, n = blocks[i].len;
        if (!memcmp(b->rom + off, h->rom + off, n))
            continue;
        gevrSha256 sha;
        Byte digest[32];
        char hex[65];
        gevrSha256Init(&sha);
        gevrSha256Update(&sha, h->rom + off, n);
        gevrSha256Final(&sha, digest);
        gevrSha256Hex(digest, hex);
        if (!memcmp(hex, blocks[i].prefix, 16))
            return 1;
    }
    return 0;
}

static int images(Output *o, const Layout *l, const RomMeasureImage *b, const RomMeasureImage *h)
{
    Word stride = compact(b, h) ? 4 : 8, mask = stride == 4 ? 0x7fffff : 0xffffff;
    Word off = l->at[IMAGES] - DATA, bank = l->at[BANK];
    if (!bank || bank >= h->len)
        return 0;
    for (Word n = 0; n <= 4096 && fits(off, 4, h->size); n++, off += stride) {
        Word size = word(h->data + off) & mask;
        if (size == 65535) {
            emit(o, "\"romsize\":%u,\"imagesrom\":%u,\"numimages\":%u,\"imagestride\":%u,\"imagemask\":%u",
                 h->len, l->at[BANK], n, stride, mask);
            if (l->at[IMAGES] != retail[IMAGES])
                emit(o, ",\"images\":%u", l->at[IMAGES]);
            return n != 0;
        }
        if (size > h->len - bank)
            return 0;
        bank += size;
    }
    return 0;
}

/* Read ALBankFile offsets relative to the control bank. Bound work too,
 * since many corrupt offsets may refer back to the same instrument. */
static Word samples(const Byte *p, Word len, Word limit)
{
    if (len < 4 || half(p) != 0x4231 || half(p + 2) > (len - 4) / 4)
        return 0;
    Word end = 0, budget = 100000;
    for (Word i = 0; i < half(p + 2); i++) {
        Word bank = word(p + 4 + 4 * i);
        if (!fits(bank, 12, len) || half(p + bank) > (len - bank - 12) / 4)
            return 0;
        for (Word j = 0; j <= half(p + bank); j++) {
            if (!budget--)
                return 0;
            Word inst = word(p + bank + 8 + 4 * j);
            if (!inst)
                continue;
            if (!fits(inst, 16, len) || half(p + inst + 14) > (len - inst - 16) / 4)
                return 0;
            for (Word k = 0; k < half(p + inst + 14); k++) {
                if (!budget--)
                    return 0;
                Word sound = word(p + inst + 16 + 4 * k);
                if (!fits(sound, 12, len))
                    return 0;
                Word wave = word(p + sound + 8);
                if (!fits(wave, 8, len))
                    return 0;
                Word a = word(p + wave), n = word(p + wave + 4);
                if (!fits(a, n, limit))
                    return 0;
                if (a + n > end)
                    end = a + n;
            }
        }
    }
    return end;
}

static int banks(Output *o, const Layout *l, const RomMeasureImage *b, const RomMeasureImage *h)
{
    Word sizes[8], space[8];
    int changed = 0;
    for (int i = 0; i < 8; i++) {
        Word at = l->at[i], end = h->len;
        if (!at || at >= end)
            return 0;
        for (int j = 0; j <= LOGO; j++) {
            if (j >= 8 && j != BANK && (j < ANIM || !l->moved[j]))
                continue;
            if (l->at[j] > at && l->at[j] < end)
                end = l->at[j];
        }
        for (unsigned j = 0; j < h->pieces; j++) {
            Word p = h->piece[j].rom;
            if (p > at && p < end)
                end = p;
        }
        space[i] = end - at;
        sizes[i] = MINIMUM(lengths[i], space[i]);
    }
    Word hi = game(h, 0x7f008e18), lo = game(h, 0x7f008e24), barrel = l->at[7];
    if (OP(hi) != 15 || !low(lo) || RS(lo) != RT(hi) || pair(hi, lo) <= barrel)
        return 0;
    sizes[7] = MINIMUM(pair(hi, lo) - barrel, h->len - barrel);
    if (sizes[7] > lengths[7] && !memcmp(h->rom + barrel, b->rom + retail[7], lengths[7]))
        sizes[7] = lengths[7];
    for (int i = 3; i <= 6; i += 3) {
        Word n = samples(h->rom + l->at[i - 1], sizes[i - 1], space[i]);
        if (!n)
            return 0;
        sizes[i] = MINIMUM((n + 15) & ~15u, space[i]);
    }
    const Byte *p = h->rom + l->at[4];
    Word need = 0;
    if (space[4] < 4 || half(p) > (space[4] - 4) / 8)
        return 0;
    for (Word i = 0; i < half(p); i++) {
        Word off = word(p + 4 + 8 * i), len = half(p + 10 + 8 * i);
        if (!fits(off, len, space[4]))
            return 0;
        if (off + len > need)
            need = off + len;
    }
    if (!need)
        return 0;
    sizes[4] = MINIMUM((need + 15) & ~15u, space[4]);
    for (int i = 0; i < 8; i++)
        changed |= sizes[i] != lengths[i] || l->at[i] != retail[i];
    if (changed) {
        emit(o, ",\"raw\":[");
        for (int i = 0; i < 8; i++)
            emit(o, "%s[%u,%u]", i ? "," : "", l->at[i], sizes[i]);
        emit(o, "]");
    }
    return 1;
}

static Word dma(const RomMeasureImage *im, Word site)
{
    Word i = site, r[32] = {0}, size = 0;
    while (i >= START && (word(im->rom + i) & 0xffff8000) != 0x27bd8000)
        i -= 4;
    if (i < START)
        return 0;
    for (; i < site; i += 4) {
        Word w = word(im->rom + i), s = RS(w), t = RT(w);
        if (OP(w) == 15)
            r[t] = w << 16;
        else if (OP(w) == 9)
            r[t] = r[s] + IMM(w);
        else if (!OP(w) && (w & 63) == 35 && r[s] >> 24 == 2 && r[t] >> 24 == 2)
            size = r[s] - r[t];
    }
    return size;
}

static void heads(Output *o, const RomMeasureImage *h, Word pools)
{
    if (!pools)
        return;
    emit(o, ",\"headpools\":%u", pools);
    Word va = 0x7f0235ac;
    while (va < pools && OP(game(h, va)) != 12)
        va += 4;
    if (va >= pools)
        return;
    Word reg = RT(game(h, va)), mask = (uint16_t)game(h, va), furthest = 0;
    for (va += 4; va < pools; va += 4) {
        Word w = game(h, va);
        if (!OP(w) && (w & 63) == 33 && (RS(w) == reg || RT(w) == reg))
            break;
        if (OP(w) == 4 || OP(w) == 5) {
            Word target = va + 4 + 4 * IMM(w);
            if (target > furthest)
                furthest = target;
        }
    }
    if (mask != 3 && mask)
        emit(o, ",\"headmask\":%u", mask);
    if (furthest <= va)
        emit(o, ",\"headwomen\":1");
}

static int tables(Output *o, const Layout *l, const RomMeasureImage *b, const RomMeasureImage *h)
{
    static const char *names[] = {"chrs",       "props",      "explosions",   "hats",
                                  "mpchars",    "animdata",   "globalimages", "rarelogo",
                                  "memstrings", "animtable1", "animtable2"};
    if (h->pieces) {
        emit(o, ",\"pieces\":[");
        for (unsigned i = 0; i < h->pieces; i++)
            emit(o, "%s[%u,%u,%u]", i ? "," : "", h->piece[i].va, h->piece[i].rom, h->piece[i].len);
        emit(o, "]");
    }
    for (int i = CHRS; i < FIELDS; i++) {
        if (i == MP || i == ANIM || i == GLOBAL)
            continue;
        if (l->at[i] != retail[i])
            emit(o, ",\"%s\":%u", names[i - CHRS], l->at[i]);
        if (i != CHRS && i != PROPS)
            continue;
        Word stride = i == CHRS ? 20 : 12, n = 0;
        for (; n < 1024; n++) {
            const Byte *row = window(h, l->at[i] + stride * n, 4);
            if (!row)
                return 0;
            if (!word(row))
                break;
        }
        if (!n || n == 1024)
            return 0;
        if (n != (i == CHRS ? 80u : 340u))
            emit(o, ",\"num%s\":%u", names[i - CHRS], n);
    }
    Word first = game(h, 0x7f0215c8), end = game(h, 0x7f0215d0);
    if (OP(first) != 10 || OP(end) != 10 || IMM(first) < 0 || IMM(first) > IMM(end))
        return 0;
    if (IMM(first) != 42)
        emit(o, ",\"hatfirst\":%d", IMM(first));
    if (IMM(end) - IMM(first) != 28)
        emit(o, ",\"hatcount\":%d", IMM(end) - IMM(first));
    Word count = game(h, 0x7f011d50), bc = game(b, 0x7f011d50);
    if (count >> 16 != 0x2401)
        count = bc;
    Word n = (uint16_t)count * 12;
    const Byte *mp = window(h, l->at[MP], n), *base = window(b, retail[MP], n);
    if (!mp || IMM(count) < 0)
        return 0;
    if (l->at[MP] != retail[MP] || count != bc || !base || memcmp(mp, base, n))
        emit(o, ",\"mpchars\":%u,\"mpcharcount\":%d", l->at[MP], IMM(count));
    heads(o, h, l->pools);
    if (footsteps(b, h))
        emit(o, ",\"footsteps\":1");
    if (l->trackState == 1 && l->tracks && l->tracks != tracks(h))
        emit(o, ",\"randomtracks\":%u", l->tracks);
    if (!l->globalSite)
        return 0;
    Word size = dma(h, l->globalSite), bs = dma(b, l->globalSite);
    if (!size || !bs)
        return 0;
    if (l->moved[ANIM] || l->moved[GLOBAL] || size != bs) {
        if (size == bs)
            size = 2760;
        if (!fits(l->at[GLOBAL], size, h->len) || l->at[ANIM] >= h->len)
            return 0;
        emit(o, ",\"animdata\":%u,\"globalimages\":%u,\"globalbytes\":%u", l->at[ANIM], l->at[GLOBAL], size);
    }
    return 1;
}

/* Only interpret getPropForHeldItem and the outfit selection in solo_char_load.
 * Keep unknown values distinct from all 32-bit words, including -1. */
#define UNKNOWN UINT64_MAX
#define RETURN_PC 0x0badc0deu
typedef uint64_t Value;
typedef struct {
    Value r[32];
    struct {
        Word addr;
        Value value;
    } stores[128];
    unsigned used;
} Machine;
static Value readData(const RomMeasureImage *im, Word a, unsigned n, int sign)
{
    Word d = ((a & 0xfffffff) | 0x80000000) - DATA;
    if ((a >> 28 != 7 && a >> 28 != 8) || !fits(d, n, im->size))
        return UNKNOWN;
    const Byte *p = im->data + d;
    if (n == 4)
        return word(p);
    if (n == 2)
        return sign ? (Word)(int16_t)half(p) : half(p);
    return sign ? (Word)(int8_t)*p : *p;
}

static Value fetch(const RomMeasureImage *im, Word pc)
{
    if (OFF(pc) >= START && OFF(pc) <= END - 4)
        return game(im, pc);
    return readData(im, pc, 4, 0);
}

static Value lookup(Machine *m, Word a)
{
    for (unsigned i = m->used; i; i--)
        if (m->stores[i - 1].addr == a)
            return m->stores[i - 1].value;
    return UNKNOWN;
}

static int run(const RomMeasureImage *im, Machine *m, int outfit, Word arg)
{
    Word pc = outfit ? 0x7f079d94 : 0x7f09b244, next = 0, call = 0;
    int delay = 0;
    memset(m, 0xff, sizeof(*m));
    m->used = 0;
    m->r[0] = 0;
    m->r[29] = 0x10000000;
    m->r[31] = RETURN_PC;
    if (!outfit)
        m->r[4] = arg;
    for (int steps = 0; steps < 500; steps++) {
        if (pc == RETURN_PC || (outfit && pc == 0x7f079f84))
            return 1;
        Value ins = fetch(im, pc);
        if (ins == UNKNOWN)
            return 0;
        Word w = (Word)ins, op = OP(w), t = RT(w), fn = w & 63, shift = w >> 6 & 31, u = (uint16_t)w;
        Value left = m->r[RS(w)], right = m->r[t], res = UNKNOWN;
        Word a = (Word)left, b = (Word)right, dest = 0, addr = a + IMM(w);
        int have = left != UNKNOWN, both = have && right != UNKNOWN;
        /* J, JAL, JR, ordinary and likely branches, and REGIMM branches. */
        if (op == 2 || op == 3 || (!op && fn == 8) || (op >= 4 && op <= 7) ||
            (op >= 20 && op <= 23) || (op == 1 && t < 4)) {
            if (delay)
                return 0;
            if (op == 2 || op == 3) {
                next = (pc & 0xf0000000) | (w << 2 & 0xfffffff);
                if (op == 3) {
                    call = next;
                    next = pc + 8;
                }
            } else if (!op) {
                if (!have)
                    return 0;
                next = a;
            } else {
                if (!have || ((op & 14) == 4 && !both))
                    return 0;
                int take = op == 1         ? ((int32_t)a < 0) == !(t & 1)
                           : (op & 7) == 4 ? a == b
                           : (op & 7) == 5 ? a != b
                           : (op & 7) == 6 ? (int32_t)a <= 0
                                           : (int32_t)a > 0;
                if (!take && (op >= 20 || (op == 1 && t >= 2))) {
                    pc += 8;
                    continue;
                }
                next = take ? pc + 4 + 4 * IMM(w) : pc + 8;
            }
            delay = 1;
            pc += 4;
            continue;
        }
        if (!op) {
            dest = RD(w);
            if (right != UNKNOWN && (fn == 0 || fn == 2 || fn == 3))
                res = fn == 0 ? b << shift : fn == 2 ? b >> shift : (Word)((int32_t)b >> shift);
            else if (both)
                switch (fn) {
                case 33:
                    res = a + b;
                    break;
                case 35:
                    res = a - b;
                    break;
                case 36:
                    res = a & b;
                    break;
                case 37:
                    res = a | b;
                    break;
                case 38:
                    res = a ^ b;
                    break;
                case 42:
                    res = (int32_t)a < (int32_t)b;
                    break;
                case 43:
                    res = a < b;
                    break;
                }
        } else if (op >= 8 && op <= 15) {
            dest = t;
            if (op == 15)
                res = u << 16;
            else if (have)
                switch (op) {
                case 8:
                case 9:
                    res = addr;
                    break;
                case 10:
                    res = (int32_t)a < IMM(w);
                    break;
                case 11:
                    res = a < (Word)(int32_t)IMM(w);
                    break;
                case 12:
                    res = a & u;
                    break;
                case 13:
                    res = a | u;
                    break;
                case 14:
                    res = a ^ u;
                    break;
                }
        } else if (op == 32 || op == 33 || op == 35 || op == 36 || op == 37) {
            dest = t;
            if (have) {
                res = readData(im, addr, op == 35 ? 4 : (op & 1) + 1, op < 34);
                if (outfit && addr == 0x8007a0b0)
                    res = 0x90000000;
                if (outfit && addr == 0x9000041c)
                    res = arg;
                for (unsigned i = m->used; i; i--)
                    if (m->stores[i - 1].addr == addr) {
                        res = m->stores[i - 1].value;
                        break;
                    }
            }
        } else if (op == 40 || op == 41 || op == 43) {
            if (have) {
                if (m->used == COUNT(m->stores))
                    return 0;
                m->stores[m->used].addr = addr;
                m->stores[m->used++].value = right;
            }
        } else if (op != 17 && op != 49 && op != 57)
            return 0;
        if (dest)
            m->r[dest] = res;
        if (delay) {
            /* Stub solo play and Brosnan's folder selection after the delay slot. */
            if (call)
                m->r[2] = outfit && call == 0x7f09a464 ? 1 : outfit && call == 0x7f01d56c ? 0 : UNKNOWN;
            pc = next;
            delay = 0;
            call = 0;
        } else
            pc += 4;
    }
    return 0;
}

static int cases(const RomMeasureImage *im, int held[32], int bond[18])
{
    Machine m;
    for (int i = 0; i < 32; i++) {
        if (!run(im, &m, 0, i) || m.r[2] == UNKNOWN)
            return 0;
        held[i] = (int32_t)m.r[2];
        if (held[i] < -32768 || held[i] > 32767)
            return 0;
    }
    for (int i = 0; i < 9; i++) {
        if (!run(im, &m, 1, i))
            return 0;
        Value body = lookup(&m, 0x10000044), head = lookup(&m, 0x10000040);
        if (body > 255 || head > 255)
            return 0;
        bond[2 * i] = (int)body;
        bond[2 * i + 1] = (int)head;
    }
    return 1;
}

static Word shape(Word w) { return !OP(w) ? w : w & (OP(w) == 2 || OP(w) == 3 ? 0xfc000000 : 0xffff0000); }
#define MISSING (-65536)
/* Closest instruction with the strongest matching 13-word neighbourhood. */
static int immediate(const RomMeasureImage *b, const RomMeasureImage *h, Word va)
{
    int best = 6, result = MISSING;
    for (int i = 0; i <= 16; i++) {
        Word at = va + 4 * (i % 2 ? -(i + 1) / 2 : i / 2);
        if (shape(game(b, va)) != shape(game(h, at)))
            continue;
        int score = 0;
        for (int k = -24; k <= 24; k += 4)
            score += shape(game(b, va + k)) == shape(game(h, at + k));
        if (score > best) {
            best = score;
            result = IMM(game(h, at));
        }
        if (best == 13)
            break;
    }
    return result;
}

static const char *fileName(const RomMeasureImage *im, int i)
{
    Word off = word(im->data + 0x12b94 + 56 * i + 4) - DATA;
    if (off >= im->size || !memchr(im->data + off, 0, im->size - off))
        return NULL;
    const char *p = (const char *)im->data + off, *slash = strrchr(p, '/');
    if (slash)
        p = slash + 1;
    return *p ? p : NULL;
}

static int translate(const int map[32], int item) { return item > 0 && item < 32 ? map[item] : item; }
/* Count retargeted item comparisons after undoing gun renumbering. */
static int patched(const RomMeasureImage *b, const RomMeasureImage *h, const int map[32], int item)
{
    int kept = 0, other = 0;
    for (Word off = START; off < END; off += 4) {
        Word w = word(b->rom + off);
        if (OP(w) != 9 || RS(w) || IMM(w) != item)
            continue;
        for (int k = -4; k <= 8; k += 4) {
            if (!k)
                continue;
            Word x = word(b->rom + off + k);
            if ((OP(x) != 4 && OP(x) != 5 && OP(x) != 20 && OP(x) != 21) ||
                (RS(x) != RT(w) && RT(x) != RT(w)))
                continue;
            int val = immediate(b, h, off - START + GAME);
            if (val != MISSING && val != item) {
                if (translate(map, val) == item)
                    kept++;
                else
                    other++;
            }
            break;
        }
    }
    return other >= 2 && other > kept;
}

static int tint(const RomMeasureImage *b, const RomMeasureImage *h)
{
    int tint = -1;
    for (Word va = 0x7f069c00; va < 0x7f0ad000; va += 4) {
        Word w = game(b, va);
        if (OP(w) != 15)
            continue;
        for (Word k = va + 4; k <= va + 20; k += 4) {
            Word y = game(b, k);
            if (OP(y) != 13 || RS(y) != RT(w) || RT(y) != RT(w))
                continue;
            Word old = pair(w, y), v = (game(h, va) << 16) | (uint16_t)game(h, k);
            if (old == 0x00ff00b0 || old == 0xa0ffa0f0) {
                Word g = v >> 16 & 255;
                int t = v == old                                         ? 0
                        : (v >> 24) == g && (uint16_t)v == (uint16_t)old ? 1
                        : (v >> 8 & 255) > g                             ? 2
                                                                         : -1;
                if (t < 0 || (tint >= 0 && tint != t))
                    return 0;
                tint = t;
            }
            break;
        }
    }
    return tint > 0 ? tint : 0;
}

static int cars(const RomMeasureImage *b, const RomMeasureImage *h)
{
    for (Word va = 0x7f082ac0; va < 0x7f082af0; va += 4) {
        Word w = game(h, va);
        if (OP(w) != 2 || w == game(b, va))
            continue;
        Word target = 0x70000000 | (w << 2 & 0xfffffff);
        for (int k = 0; k < 32; k++) {
            Word x = (Word)fetch(h, target + 4 * k);
            if ((OP(x) == 9 || OP(x) == 13) && !RS(x) && (uint16_t)x == 288)
                return 1;
        }
        break;
    }
    return 0;
}

static void list(Output *o, const char *key, const int *v, int n, int pairs)
{
    emit(o, ",\"%s\":[", key);
    for (int i = 0; i < n;) {
        if (i)
            emit(o, ",");
        if (pairs) {
            emit(o, "[%d,%d]", v[i], v[i + 1]);
            i += 2;
        } else
            emit(o, "%d", v[i++]);
    }
    emit(o, "]");
}

static int code(Output *o, const RomMeasureImage *b, const RomMeasureImage *h)
{
    int held[32], baseHeld[32], bond[18], baseBond[18], map[32] = {0};
    if (!cases(b, baseHeld, baseBond) || !cases(h, held, bond))
        return 0;
    if (memcmp(held, baseHeld, sizeof(held)))
        list(o, "heldprops", held, 32, 0);
    if (memcmp(bond, baseBond, sizeof(bond)))
        list(o, "bond", bond, 18, 1);
    const char *names[32];
    for (int i = 1; i < 32; i++)
        names[i] = fileName(b, i);
    for (int i = 1; i < 32; i++) {
        const char *name = fileName(h, i);
        map[i] = i;
        if (name)
            for (int j = 1; j < 32; j++)
                if (names[j] && !strcmp(name, names[j]))
                    map[i] = j;
    }
    static const struct {
        const char *key;
        Word va, second;
        int item;
    } sites[] = {{"nummissions", 0x7f01f4c8, 0, 0},
                 {"creditsafter", 0x7f0168bc, 0, 0},
                 {"advancebelow", 0x7f0168d4, 0, 0},
                 {"titlebody", 0x7f009088, 0, 0},
                 {"titlehead", 0x7f00908c, 0, 0},
                 {"bgcradle", 0x7f0b8b50, 0, 0},
                 {"bgdam", 0x7f0b8d84, 0, 0},
                 {"gadgetuse", 0x7f066d6c, 0x7f066d74, 0},
                 {"autogunmask", 0x7f04935c, 0, 0},
                 {"glasspen", 0x7f03bc34, 0x7f03bc3c, 1},
                 {"timedcase", 0x7f043f18, 0, 1},
                 {"caseammo", 0x7f066f10, 0, 0},
                 {"buttmelee", 0x7f065b14, 0x7f060a0c, 1},
                 {"bonusmissions", 0x7f01ea68, 0x7f01eab0, 0}};
    for (unsigned i = 0; i < COUNT(sites); i++) {
        int values[2], changed = 0, missing = 0, n = sites[i].second ? 2 : 1;
        for (int j = 0; j < n; j++) {
            Word va = j ? sites[i].second : sites[i].va;
            int v = immediate(b, h, va);
            if (v == MISSING) {
                missing = 1;
                break;
            }
            values[j] = sites[i].item ? translate(map, v) : v;
            changed |= values[j] != IMM(game(b, va));
        }
        if (!changed || missing)
            continue;
        if (!strcmp(sites[i].key, "buttmelee")) {
            if (values[0] != values[1])
                continue;
            n = 1;
        }
        for (int j = 0; j < n; j++)
            if (values[j] < 0 || values[j] > 255)
                return 0;
        if (n == 1)
            emit(o, ",\"%s\":%d", sites[i].key, values[0]);
        else
            list(o, sites[i].key, values, 2, 0);
    }
    int mask = immediate(b, h, 0x7f0235e4);
    if (mask != MISSING && mask != IMM(game(b, 0x7f0235e4))) {
        if (mask < 0 || mask >= 255)
            return 0;
        emit(o, ",\"maleheads\":%d", mask + 1);
    }
    int color = tint(b, h);
    if (color)
        emit(o, ",\"watchtint\":%d", color);
    if (cars(b, h))
        emit(o, ",\"cars\":1");
    static const int items[] = {31, 23, 22};
    int aliases[8] = {0}, used = 0;
    for (unsigned k = 0; k < COUNT(items); k++) {
        int item = items[k];
        if (!patched(b, h, map, item))
            continue;
        if (item == 22)
            emit(o, ",\"nolaser\":1");
        for (int i = 1; i < 32; i++)
            if (map[i] == item) {
                for (int j = 0; j < 32; j++)
                    if (held[i] >= 0 && held[i] == baseHeld[j]) {
                        if (j != item) {
                            aliases[used++] = item;
                            aliases[used++] = j;
                        }
                        break;
                    }
                break;
            }
    }
    if (used)
        list(o, "itemas", aliases, 8, 1);
    return 1;
}

int gevrRomMeasure(const uint8_t *base, size_t baseLen, const uint8_t *hack, size_t hackLen, char *json,
                   size_t cap, char *why, size_t whyLen)
{
    RomMeasureImage b = {0}, h = {0};
    Layout l = {0};
    Output out = {json, cap};
    const char *error = NULL;
    memcpy(l.at, retail, sizeof(retail));
    if (!json || !cap)
        error = "Missing layout output buffer";
    else if (baseLen != 0xc00000 || hackLen < 0x800000 || !init(&b, base, baseLen) ||
             !init(&h, hack, hackLen))
        error = "Invalid cartridge or compressed data segment";
    else if (!scan(&l, &b, &h, 0x1000, 0x21990) || !scan(&l, &b, &h, START, END))
        error = "Conflicting ROM table relocations";
    else if (!pieces(&h))
        error = "Invalid Expansion Pak copy loop";
    else if (!images(&out, &l, &b, &h))
        error = "Image table or image bank outside cartridge";
    else if (!banks(&out, &l, &b, &h))
        error = "Unsupported gunbarrel load or invalid audio banks";
    else if (!tables(&out, &l, &b, &h))
        error = "Unsupported character, prop or global image tables";
    else if (!code(&out, &b, &h))
        error = "Unsupported outfit, held prop or item code";
    else if (!out.left)
        error = "ROM layout output buffer too small";
    free(b.data);
    free(h.data);
    if (error && json && cap)
        json[0] = 0;
    if (why && whyLen)
        snprintf(why, whyLen, "%s", error ? error : "");
    return error ? -1 : 0;
}
