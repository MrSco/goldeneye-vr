/* Native picker path. Canonicalize a patch and its resulting cartridge to
 * identical pack bytes, regardless of filename, platform or source format. */
#include "gevr_romhack.h"
#include "gevr_romimport.h"
#include "gevr_modpack.h"
#include "gevr_patch.h"
#include "gevr_romcheck.h"
#include "gevr_romlayout.h"
#include "gevr_rommeasure.h"
#include "gevr_sha256.h"
#include "../vr/miniz/miniz.h"
#include <stdlib.h>
#include <string.h>

static void digest(const void *p, size_t n, char hex[65])
{
    gevrSha256 s;
    uint8_t sum[32];
    gevrSha256Init(&s);
    gevrSha256Update(&s, p, n);
    gevrSha256Final(&s, sum);
    gevrSha256Hex(sum, hex);
}

static uint8_t *number(uint8_t *p, size_t n)
{
    while (n >= 128) {
        *p++ = n & 127;
        n = (n >> 7) - 1;
    }
    *p++ = n | 128;
    return p;
}

static uint8_t *checksum(uint8_t *p, const uint8_t *data, size_t len)
{
    uint32_t crc = (uint32_t)mz_crc32(0, data, len);
    for (int i = 0; i < 4; i++) *p++ = (uint8_t)(crc >> (8*i));
    return p;
}

/* BPS SourceRead for unchanged spans, TargetRead for replacements. */
static uint8_t *delta(const uint8_t *base, size_t bn, const uint8_t *rom, size_t n, size_t *size)
{
    uint8_t *buf = malloc(GEVR_MOD_ROM_MAX_BYTES);
    if (!buf) return NULL;
    memcpy(buf, "BPS1", 4);
    uint8_t *p = number(number(number(buf + 4, bn), n), 0);
    for (size_t i = 0; i < n;) {
        size_t start = i;
        int same = i < bn && rom[i] == base[i];
        do { i++; } while (i < n && (i < bn && rom[i] == base[i]) == same);
        size_t len = i - start;
        if ((size_t)(p - buf) + 20 + (same ? 0 : len) > GEVR_MOD_ROM_MAX_BYTES) {
            free(buf);
            return NULL;
        }
        p = number(p, ((len - 1) << 2) | !same);
        if (!same) {
            memcpy(p, rom + start, len);
            p += len;
        }
    }
    p = checksum(checksum(p, base, bn), rom, n);
    p = checksum(p, buf, (size_t)(p - buf));
    *size = (size_t)(p - buf);
    return buf;
}

static int fail(char *why, size_t cap, const char *msg)
{
    snprintf(why, cap, "%s", msg);
    return -1;
}

static int install(const char *dir, const char *label, const uint8_t *base, size_t bn, uint8_t *rom, size_t n, char *why, size_t cap)
{
    char src[65], dst[65], title[21], crc[17], manifest[512], list[512];
    char *layout = NULL;
    gevrModInfo info = {0};
    struct gevrRomLayout row;
    gevrModRomFacts facts;
    mz_zip_archive z = {0};
    size_t patchSize = 0, zipSize = 0;
    uint8_t *patch = NULL;
    void *zip = NULL;
    int rc = -1;

    if (n < (8u<<20) || n > GEVR_MOD_ROM_MAX_BYTES || !gevrRomNormaliseOrder(rom, (unsigned)n))
        return fail(why, cap, "Choose a GoldenEye hack ROM, IPS, BPS or xdelta patch.");
    if (bn == n && !memcmp(base, rom, n))
        return fail(why, cap, "This is the original GoldenEye cartridge.");
    memcpy(title, rom + 32, 20);
    title[20] = 0;
    for (int i = 19; i >= 0 && (title[i] == ' ' || !title[i]); i--) title[i] = 0;
    for (int i = 32; i < 63; i++) {
        if (i >= 32 + (int)strlen(title) && i < 59) continue;
        if (rom[i] < 32 || rom[i] > 126 || rom[i] == '"' || rom[i] == '\\')
            return fail(why, cap, "Unsupported cartridge header.");
    }
    digest(base, bn, src);
    digest(rom, n, dst);
    /* Only byte-identical releases share legacy saves and network identity.
     * Derivatives can retain the same N64 header. Publish a complete file
     * atomically for the existing campaign picker to adopt on its next tick. */
    static const struct { const char *hash, *file, *name; } legacy[] = {
        {"3a666d521a90cc3bc45b8163fa1397d1ab62f6f03fe604417fd3ac02b21cd9ca", "picked-goldfinger.z64", "Goldfinger 64"},
        {"3fd37aa4c5020c31d49a998c8300e06cc104ae134e9074f907f2caab849fce93", "picked-tnd.z64", "Tomorrow Never Dies"},
        {"158bd0785c5acec2461bf8bbd438b4f1256bb5322d9eff9ffccd51de89080af4", "picked-mario.z64", "Mario Characters"},
        {"d31f9ebef549d114eda40d9b7aa207716cbbc07ec809f2928034fe8d5948351c", "picked-mirror.z64", "Mirror Mode"},
    };
    for (size_t i = 0; i < sizeof(legacy) / sizeof(legacy[0]); ++i) {
        if (strcmp(dst, legacy[i].hash)) continue;
        char path[4096], tmp[4100];
        int count = snprintf(path, sizeof(path), "%s/%s", dir, legacy[i].file);
        if (count < 0 || (size_t)count >= sizeof(path))
            return fail(why, cap, "Campaign folder path too long.");
        snprintf(tmp, sizeof(tmp), "%s.tmp", path);
        FILE *out = fopen(tmp, "wb");
        if (!out) return fail(why, cap, "Cannot write to the campaign folder.");
        int complete = fwrite(rom, 1, n, out) == n;
        if (fclose(out) || !complete || !gevrRomImportReplace(tmp, path)) {
            remove(tmp);
            return fail(why, cap, "Could not stage this campaign. Try again.");
        }
        snprintf(why, cap, "Recognized %s. Check Campaign for installation status.", legacy[i].name);
        return 0;
    }
    for (int i = 0; i < 8; i++) snprintf(crc + 2*i, 3, "%02x", rom[16+i]);
    snprintf(manifest, sizeof(manifest),
        "{\"format\":1,\"id\":\"rom-%.28s\",\"title\":\"%s [%.8s]\",\"by\":\"Local import\","
        "\"version\":\"1\",\"api\":1,\"kind\":\"rom\",\"base\":\"ge\",\"coop\":true}", dst, title, dst);
    layout = malloc(GEVR_MOD_MAX_MANIFEST_BYTES);
    if (!layout) return fail(why, cap, "Not enough memory for the layout.");
    int used = snprintf(layout, GEVR_MOD_MAX_MANIFEST_BYTES,
        "{\"format\":1,\"name\":\"%s\",\"patch\":\"patch.bps\",\"sourceSha256\":\"%s\","
        "\"targetSha256\":\"%s\",\"title\":\"%s\",\"code\":\"%.4s\",\"crc\":\"%s\",",
        title, src, dst, title, rom + 59, crc);
    if (gevrRomMeasure(base, bn, rom, n, layout + used, GEVR_MOD_MAX_MANIFEST_BYTES - used - 1, why, cap))
        goto done;
    strcat(layout, "}");
    if (gevrModParseRomLayout(layout, strlen(layout), &row, &facts, why, cap)) goto done;
    if (!gevrRomLayoutHeaderOk(&row, rom, (uint32_t)n)) {
        fail(why, cap, "The measured layout does not match this cartridge.");
        goto done;
    }
    patch = delta(base, bn, rom, n, &patchSize);
    if (!patch || !mz_zip_writer_init_heap(&z, 0, 0)) goto packError;
    const char *names[] = {"mod.json", "rom/layout.json", "rom/patch.bps"};
    const void *data[] = {manifest, layout, patch};
    size_t sizes[] = {strlen(manifest), strlen(layout), patchSize};
    list[0] = 0;
    for (int i = 0; i < 3; i++) {
        char hash[65];
        digest(data[i], sizes[i], hash);
        size_t at = strlen(list);
        snprintf(list + at, sizeof(list) - at, "%s  %s\n", hash, names[i]);
        if (!mz_zip_writer_add_mem(&z, names[i], data[i], sizes[i], 0)) goto packError;
    }
    if (!mz_zip_writer_add_mem(&z, "files.sha256", list, strlen(list), 0)
        || !mz_zip_writer_finalize_heap_archive(&z, &zip, &zipSize)) goto packError;
    rc = gevrRomInstallMemory(zip, zipSize, &info, why, cap);
    if (!rc) {
        /* File names are local labels, never part of the network identity. */
        gevrRomLocalTitle(&info, label);
        snprintf(why, cap, "Installed %s. Select it under Campaign. Custom game code may differ.", info.m.title);
    }
    goto done;
packError:
    fail(why, cap, "Could not create the ROM pack. Check memory and patch size.");
done:
    if (z.m_pState) mz_zip_writer_end(&z);
    mz_free(zip);
    free(patch);
    free(layout);
    return rc;
}
static int convert(const char *dir, const char *path, const char *label, uint8_t *input, size_t size, char *why, size_t cap)
{
    const uint32_t len = 12u << 20;
    FILE *f = path && *path ? fopen(path, "rb") : NULL;
    uint8_t *base = f ? malloc(len) : NULL;
    int ok = base && fread(base, 1, len, f) == len && fgetc(f) == EOF && !ferror(f);
    if (f) fclose(f);
    if (!ok || !gevrRomNormaliseOrder(base, len)
        || memcmp(base + 59, "NGEE", 4) || memcmp(base + 16, "\xdc\xbc\x50\xd1\x09\xfd\x1a\xa3", 8)) {
        free(base);
        return fail(why, cap, "Install your retail USA GoldenEye ROM first.");
    }
    uint8_t *target = input;
    size_t n = size;
    if (gevrPatchKind(input, size))
        target = gevrPatchApply(base, len, input, size, GEVR_MOD_ROM_MAX_BYTES, &n, why, cap);
    int rc = target ? install(dir, label, base, len, target, n, why, cap) : -1;
    if (target != input) free(target);
    free(base);
    return rc;
}

static int archive(const char *dir, const char *path, const char *label, uint8_t *data, size_t len, char *why, size_t cap)
{
    mz_zip_archive z = {0};
    if (!mz_zip_reader_init_mem(&z, data, len, 0))
        return fail(why, cap, "Could not read this ZIP.");
    int candidate = -1, pack = 0;
    for (mz_uint i = 0; i < mz_zip_reader_get_num_files(&z); i++) {
        mz_zip_archive_file_stat st;
        if (!mz_zip_reader_file_stat(&z, i, &st) || st.m_is_directory) continue;
        const char *name = strrchr(st.m_filename, '/');
        name = name ? name + 1 : st.m_filename;
        if (!strcmp(name, "mod.json")) { pack = 1; break; }
        const char *dot = strrchr(name, '.');
        if (!dot || strlen(dot) > 7 || !strncmp(name, "._", 2)) continue;
        char ext[8];
        for (int k = 0; (ext[k] = dot[k]) != 0; k++)
            if (ext[k] >= 'A' && ext[k] <= 'Z') ext[k] += 'a' - 'A';
        if (strcmp(ext, ".ips") && strcmp(ext, ".bps") && strcmp(ext, ".xdelta") &&
            strcmp(ext, ".vcdiff") && strcmp(ext, ".z64") && strcmp(ext, ".v64") &&
            strcmp(ext, ".n64")) continue;
        if (candidate != -1) candidate = -2;
        else if (st.m_uncomp_size > GEVR_MOD_ROM_MAX_BYTES) candidate = -2;
        else candidate = (int)i;
    }
    size_t bytes = 0;
    uint8_t *file = !pack && candidate >= 0 ? mz_zip_reader_extract_to_heap(&z, candidate, &bytes, 0) : NULL;
    mz_zip_reader_end(&z);
    if (pack) {
        gevrModInfo info = {0};
        int rc = gevrRomInstallMemory(data, len, &info, why, cap);
        if (!rc) snprintf(why, cap, "Installed %s. Select it under Campaign.", info.m.title);
        return rc;
    }
    if (!file) return fail(why, cap, "Extract and select one patch or hacked ROM up to 64 MB.");
    int rc = convert(dir, path, label, file, bytes, why, cap);
    mz_free(file);
    return rc;
}

int gevrRomHackImport(FILE *src, const char *label, const char *path, const char *dir, char *why, size_t cap)
{
    const size_t limit = GEVR_MOD_ROM_MAX_BYTES + (1u << 20);
    size_t n = 0, alloc = 65536;
    uint8_t *data = NULL;
    if (!src) return fail(why, cap, "Could not open this file.");
    do {
        uint8_t *more = realloc(data, alloc);
        if (!more) { free(data); return fail(why, cap, "Not enough memory to import."); }
        data = more;
        n += fread(data + n, 1, alloc - n, src);
        if (n < alloc || alloc == limit) break;
        alloc = alloc > limit / 2 ? limit : alloc * 2;
    } while (1);
    int rc;
    if (ferror(src) || n == limit || n < 4) rc = fail(why, cap, "Unreadable, empty or oversized file.");
    else if (!memcmp(data, "PK\003\004", 4)) rc = archive(dir, path, label, data, n, why, cap);
    else rc = convert(dir, path, label, data, n, why, cap);
    free(data);
    return rc;
}
