/*
 * Mod packs (docs/mod-system.md): mod.json, install from a zip, the
 * installed list, and the mod campaign this run plays.
 *
 * Install checks everything before it puts anything in place, as the
 * texture packs' installers do (ModManager.java, port/pc/pc_mods.cpp): the
 * zip unpacks into texture-packs/mods/.<id>.unpacking, each file checked
 * against files.sha256 as it is written, and only then replaces <id>. A
 * leftover from a crash is tidied at the next boot.
 */
#include "gevr_modpack.h"
#include "gevr_patch.h"
#include "gevr_sha256.h"
#include "gevr_romlayout.h"
#include "fs.h"
#include "system.h"
#include "../vr/miniz/miniz.h"

#include <dirent.h>
#include <errno.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdatomic.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#ifdef _WIN32
#include <direct.h>
#include <process.h>
#else
#include <unistd.h>
#endif

extern int VrCampaign;
extern char VrCampaignMod[GEVR_MOD_ID_MAX + 1];

#define PATH_CAP (FS_MAXPATH * 2)

static char s_root[FS_MAXPATH + 1];
static gevrModInfo s_active;
static int s_hasActive;
/* each install and remove: gevrModPlay reads its choice again (the install's thread counts) */
static atomic_uint s_generation;

static int say(char *why, size_t n, const char *fmt, ...)
{
    if (why && n) {
        va_list ap;

        va_start(ap, fmt);
        vsnprintf(why, n, fmt, ap);
        va_end(ap);
    }
    return -1;
}

/* A name from a zip or a file, fit to print: anything odd becomes '?'. */
static const char *printable(const char *s, char *buf, size_t cap)
{
    size_t i;

    for (i = 0; s[i] && i + 1 < cap; i++) {
        buf[i] = (s[i] >= 0x20 && s[i] < 0x7f) ? s[i] : '?';
    }
    buf[i] = '\0';
    return buf;
}

/* ---- files and folders ---- */

/* a + "/" + b into out: 0, or -1 when it doesn't fit (a path is never cut short) */
static int joinPath(char *out, size_t cap, const char *a, const char *b)
{
    const int n = snprintf(out, cap, "%s/%s", a, b);

    return n >= 0 && (size_t)n < cap ? 0 : -1;
}

static int isDir(const char *path)
{
    struct stat st;

    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

static int isFile(const char *path)
{
    struct stat st;

    return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

static int makeDir(const char *path)
{
#ifdef _WIN32
    return _mkdir(path);
#else
    return mkdir(path, 0777);
#endif
}

/* Each folder of path that is missing. */
static int makeDirs(const char *path)
{
    char buf[PATH_CAP];
    size_t i, n = strlen(path);

    if (n == 0 || n >= sizeof(buf)) {
        return -1;
    }
    memcpy(buf, path, n + 1);
    for (i = 1; i <= n; i++) {
        if (buf[i] == '/' || buf[i] == '\\' || buf[i] == '\0') {
            const char c = buf[i];

            if (i == 2 && buf[1] == ':') {
                continue;   /* C: */
            }
            buf[i] = '\0';
            if (!isDir(buf) && makeDir(buf) != 0 && errno != EEXIST) {
                return -1;
            }
            buf[i] = c;
        }
    }
    return isDir(path) ? 0 : -1;
}

/* A file, or a folder and everything in it; a link is removed, never followed. */
static void removeTree(const char *path)
{
    struct stat st;
#ifdef _WIN32
    if (stat(path, &st) != 0) {
        return;
    }
#else
    if (lstat(path, &st) != 0) {
        return;
    }
#endif
    if (S_ISDIR(st.st_mode)) {
        DIR *d = opendir(path);

        if (d) {
            struct dirent *e;
            char child[PATH_CAP];

            while ((e = readdir(d)) != NULL) {
                if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) {
                    continue;
                }
                if (joinPath(child, sizeof(child), path, e->d_name) == 0) {
                    removeTree(child);
                }
            }
            closedir(d);
        }
        rmdir(path);
    } else {
        remove(path);
    }
}

/* A whole small file into memory (NUL after it), or NULL when missing or over max. */
static char *readSmall(const char *path, size_t max, size_t *len)
{
    FILE *f = fopen(path, "rb");
    char *data;
    long size;

    if (!f) {
        return NULL;
    }
    if (fseek(f, 0, SEEK_END) != 0 || (size = ftell(f)) < 0 || (size_t)size > max || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return NULL;
    }
    data = (char *)malloc((size_t)size + 1);
    if (data && fread(data, 1, (size_t)size, f) != (size_t)size) {
        free(data);
        data = NULL;
    }
    fclose(f);
    if (data) {
        data[size] = '\0';
        *len = (size_t)size;
    }
    return data;
}

const char *gevrModsRoot(void)
{
    if (!s_root[0]) {
        strncpy(s_root, fsFullPath("$S/texture-packs/mods"), FS_MAXPATH);
        s_root[FS_MAXPATH] = '\0';
    }
    return s_root;
}

/* ---- names ---- */

int gevrModIdValid(const char *id)
{
    size_t i, n;

    if (!id) {
        return 0;
    }
    n = strlen(id);
    if (n == 0 || n > GEVR_MOD_ID_MAX || id[0] == '-' || id[n - 1] == '-') {
        return 0;
    }
    for (i = 0; i < n; i++) {
        const char c = id[i];

        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-')) {
            return 0;
        }
    }
    return 1;
}

int gevrModBaseCampaign(const char *base)
{
    /* the manifest's words for the cartridges (docs/mod-system.md, Pack format) */
    static const char *const words[] = { "ge", "gf", "tnd", "mirror", "mario" };
    static const int campaigns[] = { GEVR_CAMPAIGN_GE, GEVR_CAMPAIGN_GF64, GEVR_CAMPAIGN_TND64,
                                     GEVR_CAMPAIGN_MIRROR, GEVR_CAMPAIGN_MARIO };
    typedef char wordForEveryCampaign[sizeof(words) / sizeof(words[0]) == GEVR_CAMPAIGN_COUNT ? 1 : -1];
    size_t i;

    (void)sizeof(wordForEveryCampaign);
    for (i = 0; base && i < sizeof(words) / sizeof(words[0]); i++) {
        if (!strcmp(base, words[i])) {
            return campaigns[i];
        }
    }
    return -1;
}

static int lowerChar(int c)
{
    return c >= 'A' && c <= 'Z' ? c + 32 : c;
}

static int compareFolded(const char *a, const char *b)
{
    for (;; a++, b++) {
        const int x = lowerChar((unsigned char)*a), y = lowerChar((unsigned char)*b);

        if (x != y || !x) {
            return x - y;
        }
    }
}

static int endsWithFolded(const char *s, const char *tail)
{
    const size_t n = strlen(s), t = strlen(tail);

    return n >= t && compareFolded(s + n - t, tail) == 0;
}

/*
 * A path inside the mod's folder: printable ASCII, '/' between parts, no
 * empty, "." or ".." part, and nothing Windows can't name (\ : * ? " < > |,
 * a part ending in a space or a dot, CON, NUL, COM1 and the like).
 */
static int pathOk(const char *rel)
{
    static const char *const devices[] = { "con", "prn", "aux", "nul", "com", "lpt" };
    const char *part = rel, *c;
    int depth = 0;

    if (!rel[0] || strlen(rel) > 200) {
        return 0;
    }
    for (c = rel;; c++) {
        if (*c == '/' || *c == '\0') {
            const size_t len = (size_t)(c - part);
            size_t stem = 0, i;

            if (len == 0 || (len == 1 && part[0] == '.') || (len == 2 && part[0] == '.' && part[1] == '.')
                || part[len - 1] == ' ' || part[len - 1] == '.' || ++depth > 16) {
                return 0;
            }
            while (stem < len && part[stem] != '.') {
                stem++;
            }
            for (i = 0; i < sizeof(devices) / sizeof(devices[0]); i++) {
                const int digit = i >= 4;   /* COM1..9, LPT1..9 */

                if (stem == 3u + (unsigned)digit && lowerChar(part[0]) == devices[i][0]
                    && lowerChar(part[1]) == devices[i][1] && lowerChar(part[2]) == devices[i][2]
                    && (!digit || (part[3] >= '1' && part[3] <= '9'))) {
                    return 0;
                }
            }
            if (*c == '\0') {
                return 1;
            }
            part = c + 1;
        } else if (*c < 0x20 || *c > 0x7e || strchr("\\:*?\"<>|", *c)) {
            return 0;
        }
    }
}

/* What a computer adds to a zip by itself (a Mac's __MACOSX/ and .DS_Store,
 * Windows' Thumbs.db and desktop.ini): left out, never listed. */
static int zipJunk(const char *name)
{
    const char *last = strrchr(name, '/');

    last = last ? last + 1 : name;
    return !strncmp(name, "__MACOSX/", 9) || !strcmp(last, ".DS_Store") || !compareFolded(last, "Thumbs.db")
        || !compareFolded(last, "desktop.ini");
}

static char *copyString(const char *s)
{
    const size_t n = strlen(s) + 1;
    char *copy = (char *)malloc(n);

    if (copy) {
        memcpy(copy, s, n);
    }
    return copy;
}

/* What a pack may hold (docs/mod-system.md, Pack format). */
static int layoutOk(const char *rel)
{
    if (!strcmp(rel, "mod.json") || !strcmp(rel, "files.sha256")) {
        return 1;
    }
    if (!strncmp(rel, "scripts/", 8)) {
        return endsWithFolded(rel, ".lua");
    }
    if (!strncmp(rel, "assets/", 7)) {
        return 1;
    }
    if (!strncmp(rel, "rom/", 4)) {
        return !strchr(rel + 4, '/');   /* a "rom" pack's patch and layout (docs/rom-hack-converter.md) */
    }
    return !strchr(rel, '/') && (endsWithFolded(rel, ".md") || endsWithFolded(rel, ".txt"));
}

/* ---- mod.json: one JSON object ---- */

typedef struct Json {
    const char *p, *end;
    const char *file;   /* for the sentences: "mod.json", "rom/layout.json" */
    char *why;
    size_t whyLen;
    int failed;
} Json;

static int jFail(Json *j, const char *fmt, ...)
{
    if (!j->failed && j->why && j->whyLen) {
        char text[160];
        va_list ap;

        va_start(ap, fmt);
        vsnprintf(text, sizeof(text), fmt, ap);
        va_end(ap);
        snprintf(j->why, j->whyLen, "%s: %s", j->file ? j->file : "mod.json", text);
    }
    j->failed = 1;
    return -1;
}

static void jSpace(Json *j)
{
    while (j->p < j->end && (*j->p == ' ' || *j->p == '\t' || *j->p == '\n' || *j->p == '\r')) {
        j->p++;
    }
}

static int jPeek(Json *j)
{
    jSpace(j);
    return j->p < j->end ? (unsigned char)*j->p : -1;
}

static int jTake(Json *j, char c)
{
    if (jPeek(j) != (unsigned char)c) {
        return 0;
    }
    j->p++;
    return 1;
}

static int jWord(Json *j, const char *word)
{
    const size_t n = strlen(word);

    jSpace(j);
    if ((size_t)(j->end - j->p) < n || memcmp(j->p, word, n) != 0) {
        return 0;
    }
    j->p += n;
    return 1;
}

static int jHex(int c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

/*
 * A string into out (cap bytes with the NUL; out NULL skips it). Returns its
 * length, -1 on bad JSON, -2 when it doesn't fit. *plain: printable ASCII only.
 */
static int jString(Json *j, char *out, size_t cap, int *plain)
{
    size_t n = 0;
    int ascii = 1;

    if (jPeek(j) != '"') {
        return jFail(j, "expected a string");
    }
    j->p++;
    for (;;) {
        int c;

        if (j->p >= j->end) {
            return jFail(j, "a string isn't closed");
        }
        c = (unsigned char)*j->p++;
        if (c == '"') {
            break;
        }
        if (c < 0x20) {
            return jFail(j, "a string holds a control character");
        }
        if (c == '\\') {
            if (j->p >= j->end) {
                return jFail(j, "a string isn't closed");
            }
            c = (unsigned char)*j->p++;
            switch (c) {
                case '"': case '\\': case '/': break;
                case 'b': c = '\b'; break;
                case 'f': c = '\f'; break;
                case 'n': c = '\n'; break;
                case 'r': c = '\r'; break;
                case 't': c = '\t'; break;
                case 'u': {
                    int v = 0, i;

                    for (i = 0; i < 4; i++) {
                        const int h = j->p < j->end ? jHex((unsigned char)*j->p) : -1;

                        if (h < 0) {
                            return jFail(j, "a \\u escape needs four hex digits");
                        }
                        v = v * 16 + h;
                        j->p++;
                    }
                    c = v >= 0x20 && v < 0x7f ? v : '?';
                    if (c == '?' && v != '?') {
                        ascii = 0;
                    }
                    break;
                }
                default:
                    return jFail(j, "a string has a bad escape");
            }
        }
        if (c < 0x20 || c >= 0x7f) {
            ascii = 0;
        }
        if (out && n + 1 < cap) {
            out[n] = (char)c;
        }
        n++;
    }
    if (out && cap) {
        out[n < cap ? n : cap - 1] = '\0';
    }
    if (plain) {
        *plain = ascii;
    }
    return out && n >= cap ? -2 : (int)n;
}

/* A number; *whole when it has no fraction or exponent. */
static int jNumber(Json *j, long long *value, int *whole)
{
    const char *start;
    long long v = 0;
    int neg = 0, digits = 0, big = 0;

    jSpace(j);
    start = j->p;
    *whole = 1;
    if (j->p < j->end && *j->p == '-') {
        neg = 1;
        j->p++;
    }
    if (j->p < j->end && *j->p == '0') {
        j->p++;
        digits = 1;
    } else {
        while (j->p < j->end && *j->p >= '0' && *j->p <= '9') {
            if (v > (4294967295LL - (*j->p - '0')) / 10) {
                big = 1;
            } else {
                v = v * 10 + (*j->p - '0');
            }
            j->p++;
            digits++;
        }
    }
    if (!digits) {
        j->p = start;
        return jFail(j, "expected a value");
    }
    if (j->p < j->end && *j->p == '.') {
        *whole = 0;
        j->p++;
        if (j->p >= j->end || *j->p < '0' || *j->p > '9') {
            return jFail(j, "a number has a bad fraction");
        }
        while (j->p < j->end && *j->p >= '0' && *j->p <= '9') j->p++;
    }
    if (j->p < j->end && (*j->p == 'e' || *j->p == 'E')) {
        *whole = 0;
        j->p++;
        if (j->p < j->end && (*j->p == '+' || *j->p == '-')) j->p++;
        if (j->p >= j->end || *j->p < '0' || *j->p > '9') {
            return jFail(j, "a number has a bad exponent");
        }
        while (j->p < j->end && *j->p >= '0' && *j->p <= '9') j->p++;
    }
    if (big) {
        *whole = 0;
    }
    *value = neg ? -v : v;
    return 0;
}

/* Any value, read past (the keys this build doesn't know). */
static int jSkip(Json *j, int depth)
{
    const int c = jPeek(j);
    long long n;
    int whole;

    if (depth > 32) {
        return jFail(j, "nested too deep");
    }
    if (c == '"') {
        return jString(j, NULL, 0, NULL) < 0 ? -1 : 0;
    }
    if (c == '{' || c == '[') {
        const char close = c == '{' ? '}' : ']';

        j->p++;
        if (jTake(j, close)) {
            return 0;
        }
        for (;;) {
            if (c == '{') {
                if (jString(j, NULL, 0, NULL) < 0) return -1;
                if (!jTake(j, ':')) return jFail(j, "expected ':'");
            }
            if (jSkip(j, depth + 1)) return -1;
            if (jTake(j, close)) return 0;
            if (!jTake(j, ',')) return jFail(j, "expected ',' or '%c'", close);
        }
    }
    if (jWord(j, "true") || jWord(j, "false") || jWord(j, "null")) {
        return 0;
    }
    return jNumber(j, &n, &whole);
}

enum { K_FORMAT, K_ID, K_TITLE, K_BY, K_VERSION, K_API, K_KIND, K_BASE, K_COOP, K_SITE, K_AFFECTS, K_MODES, K_PLAY, K_COUNT };

static const char *const s_keys[K_COUNT] = {
    "format", "id", "title", "by", "version", "api", "kind", "base", "coop", "site", "affectsPlay", "modes", "playModes" };

static int jText(Json *j, const char *key, char *out, size_t cap, int spaces)
{
    int plain = 1;
    const int n = jString(j, out, cap, &plain);
    size_t i;

    if (n == -1) {
        return -1;
    }
    if (n == -2) {
        return jFail(j, "\"%s\" is longer than %d characters", key, (int)cap - 1);
    }
    if (n == 0) {
        return jFail(j, "\"%s\" is empty", key);
    }
    if (!plain) {
        return jFail(j, "\"%s\" uses characters other than plain ASCII letters and signs", key);
    }
    for (i = 0; !spaces && out[i]; i++) {
        if (out[i] == ' ') {
            return jFail(j, "\"%s\" has a space in it", key);
        }
    }
    return 0;
}

static int jBool(Json *j, const char *key, int *out)
{
    if (jWord(j, "true")) {
        *out = 1;
    } else if (jWord(j, "false")) {
        *out = 0;
    } else {
        return jFail(j, "\"%s\" must be true or false", key);
    }
    return 0;
}

static int jInt(Json *j, const char *key, int *out)
{
    long long v;
    int whole;

    if (jNumber(j, &v, &whole) != 0) {
        return -1;
    }
    if (!whole || v < 0 || v > 1000000) {
        return jFail(j, "\"%s\" must be a whole number", key);
    }
    *out = (int)v;
    return 0;
}

static int jValue(Json *j, int key, gevrModManifest *m)
{
    char word[24];
    int n;

    switch (key) {
        case K_FORMAT: return jInt(j, "format", &m->format);
        case K_API: return jInt(j, "api", &m->api);
        case K_ID:
            if (jText(j, "id", m->id, sizeof(m->id), 0)) return -1;
            if (!gevrModIdValid(m->id)) {
                return jFail(j, "\"id\" must be lower-case letters, digits and '-', up to %d", GEVR_MOD_ID_MAX);
            }
            return 0;
        case K_TITLE: return jText(j, "title", m->title, sizeof(m->title), 1);
        case K_BY: return jText(j, "by", m->by, sizeof(m->by), 1);
        case K_VERSION: return jText(j, "version", m->version, sizeof(m->version), 0);
        case K_SITE:
            if (jText(j, "site", m->site, sizeof(m->site), 0)) return -1;
            if (strncmp(m->site, "https://", 8) != 0) {
                return jFail(j, "\"site\" must be an https:// address");
            }
            return 0;
        case K_KIND:
            n = jString(j, word, sizeof(word), NULL);
            if (n == -1) return -1;
            if (n >= 0 && !strcmp(word, "campaign")) m->kind = GEVR_MOD_CAMPAIGN;
            else if (n >= 0 && !strcmp(word, "overlay")) m->kind = GEVR_MOD_OVERLAY;
            else if (n >= 0 && !strcmp(word, "rom")) m->kind = GEVR_MOD_ROM;
            else return jFail(j, "\"kind\" must be \"campaign\", \"overlay\" or \"rom\"");
            return 0;
        case K_BASE:
            n = jString(j, word, sizeof(word), NULL);
            if (n == -1) return -1;
            m->base = n >= 0 ? gevrModBaseCampaign(word) : -1;
            if (m->base < 0) {
                return jFail(j, "\"base\" must be \"ge\", \"gf\", \"tnd\", \"mirror\" or \"mario\"");
            }
            return 0;
        case K_COOP: return jBool(j, "coop", &m->coop);
        case K_AFFECTS: return jBool(j, "affectsPlay", &m->affectsPlay);
        case K_MODES:
            if (!jTake(j, '[')) return jFail(j, "\"modes\" must be a list");
            if (jTake(j, ']')) return 0;
            for (;;) {
                n = jString(j, word, sizeof(word), NULL);
                if (n == -1) return -1;
                if (n >= 0 && !strcmp(word, "coop")) m->modes |= GEVR_MOD_MODE_COOP;
                else if (n >= 0 && !strcmp(word, "deathmatch")) m->modes |= GEVR_MOD_MODE_DEATHMATCH;
                else if (n >= 0 && !strcmp(word, "horde")) m->modes |= GEVR_MOD_MODE_HORDE;
                else return jFail(j, "\"modes\" can hold \"coop\", \"deathmatch\" and \"horde\"");
                if (jTake(j, ']')) return 0;
                if (!jTake(j, ',')) return jFail(j, "expected ',' or ']' in \"modes\"");
            }
        case K_PLAY:
            /* strict: an author who names the play modes means them (Play modes) */
            if (!jTake(j, '[')) return jFail(j, "\"playModes\" must be a list");
            if (jTake(j, ']')) return jFail(j, "\"playModes\" is empty: leave it out to run in VR and on a flat screen");
            for (;;) {
                unsigned bit;

                if (jPeek(j) != '"') return jFail(j, "\"playModes\" can hold \"vr\" and \"flat\"");
                n = jString(j, word, sizeof(word), NULL);
                if (n == -1) return -1;
                if (n >= 0 && !strcmp(word, "vr")) bit = GEVR_MOD_PLAY_VR;
                else if (n >= 0 && !strcmp(word, "flat")) bit = GEVR_MOD_PLAY_FLAT;
                else return jFail(j, "\"playModes\" can hold \"vr\" and \"flat\"");
                if (m->playModes & bit) return jFail(j, "\"playModes\" names \"%s\" twice", word);
                m->playModes |= bit;
                if (jTake(j, ']')) return 0;
                if (!jTake(j, ',')) return jFail(j, "expected ',' or ']' in \"playModes\"");
            }
    }
    return -1;
}

int gevrModParseManifest(const char *json, size_t len, gevrModManifest *out, char *why, size_t whyLen)
{
    Json j;
    unsigned seen = 0;
    int k;

    memset(out, 0, sizeof(*out));
    out->base = -1;
    j.p = json;
    j.end = json + len;
    j.file = "mod.json";
    j.why = why;
    j.whyLen = whyLen;
    j.failed = 0;
    if (len > GEVR_MOD_MAX_MANIFEST_BYTES) {
        return jFail(&j, "bigger than %d KB", GEVR_MOD_MAX_MANIFEST_BYTES >> 10);
    }
    if (len >= 3 && (unsigned char)json[0] == 0xef && (unsigned char)json[1] == 0xbb && (unsigned char)json[2] == 0xbf) {
        j.p += 3;   /* a UTF-8 byte-order mark, as some editors write */
    }
    if (!jTake(&j, '{')) {
        return jFail(&j, "must be one JSON object ({ ... })");
    }
    if (!jTake(&j, '}')) {
        for (;;) {
            char key[24];
            const int n = jString(&j, key, sizeof(key), NULL);

            if (n == -1) return -1;
            if (!jTake(&j, ':')) return jFail(&j, "expected ':' after a key");
            for (k = 0; n >= 0 && k < K_COUNT && strcmp(key, s_keys[k]) != 0; k++) {
            }
            if (n >= 0 && k < K_COUNT) {
                if (seen & (1u << k)) return jFail(&j, "\"%s\" appears twice", s_keys[k]);
                seen |= 1u << k;
                if (jValue(&j, k, out)) return -1;
            } else if (jSkip(&j, 0)) {
                return -1;
            }
            if (jTake(&j, '}')) break;
            if (!jTake(&j, ',')) return jFail(&j, "expected ',' or '}'");
            if (jPeek(&j) == '}') return jFail(&j, "a comma before '}'");
        }
    }
    if (jPeek(&j) != -1) {
        return jFail(&j, "has text after its closing '}'");
    }
    for (k = 0; k <= K_BASE; k++) {
        if (!(seen & (1u << k))) {
            return jFail(&j, "\"%s\" is missing", s_keys[k]);
        }
    }
    if (out->format != GEVR_MOD_FORMAT) {
        return jFail(&j, "\"format\" %d isn't one this build reads (%d)", out->format, GEVR_MOD_FORMAT);
    }
    if (out->api > GEVR_MOD_API_MAX) {
        say(why, whyLen, "%s needs a newer GoldenEye VR (mod API %d; this build runs %d to %d)", out->id,
            out->api, GEVR_MOD_API_MIN, GEVR_MOD_API_MAX);
        return -1;
    }
    if (out->api < GEVR_MOD_API_MIN) {
        say(why, whyLen, "%s was made for mod API %d, which this build no longer runs (%d to %d)", out->id,
            out->api, GEVR_MOD_API_MIN, GEVR_MOD_API_MAX);
        return -1;
    }
    if (!(seen & (1u << K_PLAY))) {
        out->playModes = GEVR_MOD_PLAY_ALL;   /* left out: VR and flat alike */
    }
    if (out->kind == GEVR_MOD_ROM && out->base != GEVR_CAMPAIGN_GE) {
        return jFail(&j, "a \"rom\" pack's \"base\" is \"ge\": its patch applies to GoldenEye");
    }
    if (gevrModKindCampaign(out->kind)) {
        out->affectsPlay = 1;   /* a campaign is its own play: checked in the lobby */
        out->modes = 0;
    } else if (!out->affectsPlay) {
        out->modes = 0;         /* an overlay that changes looks only works anywhere, unchecked */
    }
    return 0;
}

/* ---- files.sha256 ---- */

typedef struct ListEntry {
    char *path;
    uint8_t sum[32];
} ListEntry;

static int compareListEntries(const void *a, const void *b)
{
    return compareFolded(((const ListEntry *)a)->path, ((const ListEntry *)b)->path);
}

static void freeList(ListEntry *list, int count)
{
    int i;

    for (i = 0; list && i < count; i++) {
        free(list[i].path);
    }
    free(list);
}

/* "<64 hex>  <path>" or "<64 hex> *<path>" per line (sha256sum's own output), sorted. */
static int parseList(const char *text, size_t len, ListEntry **out, int *count, char *why, size_t whyLen)
{
    const char *p = text, *end = text + len;
    ListEntry *list = NULL;
    int n = 0, cap = 0, line = 0, i;
    char shown[96];

    *out = NULL;
    *count = 0;
    if (len >= 3 && (unsigned char)p[0] == 0xef && (unsigned char)p[1] == 0xbb && (unsigned char)p[2] == 0xbf) {
        p += 3;
    }
    while (p < end) {
        const char *eol = memchr(p, '\n', (size_t)(end - p));
        const char *stop = eol ? eol : end;
        const char *q = p;
        size_t plen;
        ListEntry e;

        line++;
        if (stop > p && stop[-1] == '\r') {
            stop--;
        }
        while (q < stop && (*q == ' ' || *q == '\t')) q++;
        if (q == stop) {
            p = eol ? eol + 1 : end;
            continue;
        }
        if (stop - p < 67 || (p[64] != ' ') || (p[65] != ' ' && p[65] != '*')) {
            freeList(list, n);
            return say(why, whyLen, "files.sha256 line %d isn't \"<sha256>  <path>\"", line);
        }
        for (i = 0; i < 32; i++) {
            const int hi = jHex((unsigned char)p[2 * i]), lo = jHex((unsigned char)p[2 * i + 1]);

            if (hi < 0 || lo < 0) {
                freeList(list, n);
                return say(why, whyLen, "files.sha256 line %d has a bad checksum", line);
            }
            e.sum[i] = (uint8_t)(hi * 16 + lo);
        }
        plen = (size_t)(stop - (p + 66));
        e.path = (char *)malloc(plen + 1);
        if (!e.path) {
            freeList(list, n);
            return say(why, whyLen, "out of memory");
        }
        memcpy(e.path, p + 66, plen);
        e.path[plen] = '\0';
        if (!pathOk(e.path) || !strcmp(e.path, "files.sha256")) {
            printable(e.path, shown, sizeof(shown));
            free(e.path);
            freeList(list, n);
            return say(why, whyLen, "files.sha256 line %d: \"%s\" isn't a path it can list", line, shown);
        }
        if (n >= GEVR_MOD_MAX_FILES) {
            free(e.path);
            freeList(list, n);
            return say(why, whyLen, "the mod has more than %d files", GEVR_MOD_MAX_FILES);
        }
        if (n == cap) {
            ListEntry *grown;

            cap = cap ? cap * 2 : 64;
            grown = (ListEntry *)realloc(list, (size_t)cap * sizeof(*list));
            if (!grown) {
                free(e.path);
                freeList(list, n);
                return say(why, whyLen, "out of memory");
            }
            list = grown;
        }
        list[n++] = e;
        p = eol ? eol + 1 : end;
    }
    qsort(list, (size_t)n, sizeof(*list), compareListEntries);
    for (i = 1; i < n; i++) {
        if (compareFolded(list[i - 1].path, list[i].path) == 0) {
            printable(list[i].path, shown, sizeof(shown));
            freeList(list, n);
            return say(why, whyLen, "files.sha256 lists %s twice", shown);
        }
    }
    *out = list;
    *count = n;
    return 0;
}

static ListEntry *findListed(ListEntry *list, int count, const char *path)
{
    ListEntry key;

    key.path = (char *)path;
    return (ListEntry *)bsearch(&key, list, (size_t)count, sizeof(*list), compareListEntries);
}

/* ---- install ---- */

typedef struct ZipEntry {
    char *rel;
    mz_uint index;
    mz_uint64 size;
} ZipEntry;

static int compareZipEntries(const void *a, const void *b)
{
    return compareFolded(((const ZipEntry *)a)->rel, ((const ZipEntry *)b)->rel);
}

typedef struct Sink {
    FILE *f;
    gevrSha256 sha;
    mz_uint64 bytes, limit;
    long long *done, total;
    int (*progress)(int percent, void *ud);
    void *ud;
    int *lastPercent;
    int cancelled;
} Sink;

static size_t sinkWrite(void *opaque, mz_uint64 offset, const void *data, size_t n)
{
    Sink *s = (Sink *)opaque;

    if (offset != s->bytes || s->bytes + n > s->limit || fwrite(data, 1, n, s->f) != n) {
        return 0;
    }
    gevrSha256Update(&s->sha, data, n);
    s->bytes += n;
    *s->done += (long long)n;
    if (s->progress) {
        const int percent = (int)(*s->done * 99 / (s->total > 0 ? s->total : 1));

        if (percent != *s->lastPercent) {
            *s->lastPercent = percent;
            if (!s->progress(percent, s->ud)) {
                s->cancelled = 1;
                return 0;
            }
        }
    }
    return n;
}

static void *extractSmall(mz_zip_archive *z, const ZipEntry *e, size_t max, size_t *len)
{
    if (e->size > max) {
        return NULL;
    }
    return mz_zip_reader_extract_to_heap(z, e->index, len, 0);
}

static int installFrom(mz_zip_archive *z, gevrModInfo *out, int (*progress)(int, void *), void *ud,
                       char *why, size_t whyLen)
{
    const mz_uint total = mz_zip_reader_get_num_files(z);
    ZipEntry *entries = NULL, *manifestEntry = NULL, *listEntry = NULL;
    ListEntry *list = NULL;
    void *manifest = NULL, *listText = NULL;
    size_t manifestLen = 0, listLen = 0;
    char prefix[256] = "", staging[PATH_CAP], dest[PATH_CAP], backup[PATH_CAP], shown[96], name[GEVR_MOD_ID_MAX + 16];
    int count = 0, listCount = 0, rc = -1, i, lastPercent = -1, staged = 0;
    long long bytes = 0, done = 0;
    mz_uint k;
    size_t prefixLen;
    int at;

    staging[0] = '\0';
    if (total == 0) {
        say(why, whyLen, "the zip is empty");
        goto done;
    }
    /* mod.json at the top, or inside the one folder everything is in */
    at = mz_zip_reader_locate_file(z, "mod.json", NULL, MZ_ZIP_FLAG_CASE_SENSITIVE);
    if (at < 0) {
        char name[MZ_ZIP_MAX_ARCHIVE_FILENAME_SIZE];
        const char *slash = NULL;

        for (k = 0; k < total && !slash; k++) {
            mz_zip_reader_get_filename(z, k, name, sizeof(name));
            slash = zipJunk(name) ? NULL : strchr(name, '/');
        }
        if (slash && (size_t)(slash - name) + 1 < sizeof(prefix)) {
            memcpy(prefix, name, (size_t)(slash - name) + 1);
            prefix[slash - name + 1] = '\0';
            snprintf(name, sizeof(name), "%smod.json", prefix);
            at = mz_zip_reader_locate_file(z, name, NULL, MZ_ZIP_FLAG_CASE_SENSITIVE);
        }
        if (at < 0) {
            say(why, whyLen, "this zip isn't a mod: it has no mod.json at its top");
            goto done;
        }
    }
    prefixLen = strlen(prefix);
    entries = (ZipEntry *)calloc(total, sizeof(*entries));
    if (!entries) {
        say(why, whyLen, "out of memory");
        goto done;
    }
    for (k = 0; k < total; k++) {
        mz_zip_archive_file_stat st;

        if (!mz_zip_reader_file_stat(z, k, &st)) {
            say(why, whyLen, "the zip is damaged");
            goto done;
        }
        printable(st.m_filename, shown, sizeof(shown));
        if (zipJunk(st.m_filename)) {
            continue;
        }
        if (strncmp(st.m_filename, prefix, prefixLen) != 0) {
            say(why, whyLen, "%s is outside the mod's folder in the zip", shown);
            goto done;
        }
        if (st.m_is_directory || !st.m_filename[prefixLen]) {
            continue;
        }
        if (st.m_is_encrypted) {
            say(why, whyLen, "%s is encrypted", shown);
            goto done;
        }
        if (!st.m_is_supported) {
            say(why, whyLen, "%s is packed in a way this build can't read (use plain zip)", shown);
            goto done;
        }
        if (!pathOk(st.m_filename + prefixLen)) {
            say(why, whyLen, "%s isn't a safe name for a mod file", shown);
            goto done;
        }
        if (!layoutOk(st.m_filename + prefixLen)) {
            say(why, whyLen, "%s isn't in scripts/ (.lua) or assets/", shown);
            goto done;
        }
        if (st.m_uncomp_size > (mz_uint64)GEVR_MOD_MAX_FILE_BYTES) {
            say(why, whyLen, "%s is bigger than %d MB", shown, (int)(GEVR_MOD_MAX_FILE_BYTES >> 20));
            goto done;
        }
        bytes += (long long)st.m_uncomp_size;
        if (bytes > GEVR_MOD_MAX_TOTAL_BYTES) {
            say(why, whyLen, "the mod is bigger than %d GB", (int)(GEVR_MOD_MAX_TOTAL_BYTES >> 30));
            goto done;
        }
        if (count > GEVR_MOD_MAX_FILES) {
            say(why, whyLen, "the mod has more than %d files", GEVR_MOD_MAX_FILES);
            goto done;
        }
        entries[count].rel = copyString(st.m_filename + prefixLen);
        entries[count].index = k;
        entries[count].size = st.m_uncomp_size;
        if (!entries[count].rel) {
            say(why, whyLen, "out of memory");
            goto done;
        }
        count++;
    }
    qsort(entries, (size_t)count, sizeof(*entries), compareZipEntries);
    for (i = 0; i < count; i++) {
        if (i > 0 && compareFolded(entries[i - 1].rel, entries[i].rel) == 0) {
            say(why, whyLen, "the zip holds %s twice", printable(entries[i].rel, shown, sizeof(shown)));
            goto done;
        }
        if (!strcmp(entries[i].rel, "mod.json")) manifestEntry = &entries[i];
        if (!strcmp(entries[i].rel, "files.sha256")) listEntry = &entries[i];
    }
    if (!manifestEntry) {
        say(why, whyLen, "this zip isn't a mod: it has no mod.json at its top");
        goto done;
    }
    if (!listEntry) {
        say(why, whyLen, "the zip has no files.sha256 beside its mod.json");
        goto done;
    }
    manifest = extractSmall(z, manifestEntry, GEVR_MOD_MAX_MANIFEST_BYTES, &manifestLen);
    if (!manifest) {
        say(why, whyLen, "mod.json is unreadable or bigger than %d KB", GEVR_MOD_MAX_MANIFEST_BYTES >> 10);
        goto done;
    }
    if (gevrModParseManifest((const char *)manifest, manifestLen, &out->m, why, whyLen) != 0) {
        goto done;
    }
    listText = extractSmall(z, listEntry, GEVR_MOD_MAX_LIST_BYTES, &listLen);
    if (!listText) {
        say(why, whyLen, "files.sha256 is unreadable or bigger than %d MB", GEVR_MOD_MAX_LIST_BYTES >> 20);
        goto done;
    }
    if (parseList((const char *)listText, listLen, &list, &listCount, why, whyLen) != 0) {
        goto done;
    }
    /* the list and the zip hold the same files, spelled the same */
    for (i = 0; i < count; i++) {
        const ListEntry *e = findListed(list, listCount, entries[i].rel);

        if (entries[i].rel == listEntry->rel) {
            continue;
        }
        if (!e || strcmp(e->path, entries[i].rel) != 0) {
            say(why, whyLen, "%s isn't in files.sha256", printable(entries[i].rel, shown, sizeof(shown)));
            goto done;
        }
    }
    if (listCount != count - 1) {
        for (i = 0; i < listCount; i++) {
            ZipEntry key;

            key.rel = list[i].path;
            if (!bsearch(&key, entries, (size_t)count, sizeof(*entries), compareZipEntries)) {
                say(why, whyLen, "files.sha256 lists %s, which isn't in the zip", printable(list[i].path, shown, sizeof(shown)));
                goto done;
            }
        }
    }
    /* unpack beside the installed mods, checking each file as it lands */
    if (makeDirs(gevrModsRoot()) != 0) {
        say(why, whyLen, "couldn't make the mods folder");
        goto done;
    }
    snprintf(name, sizeof(name), ".%s.unpacking", out->m.id);
    if (joinPath(staging, sizeof(staging), gevrModsRoot(), name) != 0) {
        say(why, whyLen, "the mods folder's path is too long");
        staging[0] = '\0';
        goto done;
    }
    removeTree(staging);
    if (makeDir(staging) != 0) {
        say(why, whyLen, "couldn't make a folder to unpack into");
        staging[0] = '\0';
        goto done;
    }
    staged = 1;
    if (progress && !progress(0, ud)) {
        rc = -2;
        say(why, whyLen, "cancelled");
        goto done;
    }
    for (i = 0; i < count; i++) {
        char path[PATH_CAP], *slash;
        Sink sink;
        int ok;

        if (joinPath(path, sizeof(path), staging, entries[i].rel) != 0) {
            say(why, whyLen, "the path for %s is too long", entries[i].rel);
            goto done;
        }
        slash = strrchr(path, '/');
        *slash = '\0';
        if (makeDirs(path) != 0) {
            say(why, whyLen, "couldn't make a folder for %s", entries[i].rel);
            goto done;
        }
        *slash = '/';
        memset(&sink, 0, sizeof(sink));
        sink.f = fopen(path, "wb");
        if (!sink.f) {
            say(why, whyLen, "couldn't write %s", entries[i].rel);
            goto done;
        }
        gevrSha256Init(&sink.sha);
        sink.limit = entries[i].size;
        sink.done = &done;
        sink.total = bytes;
        sink.progress = progress;
        sink.ud = ud;
        sink.lastPercent = &lastPercent;
        ok = mz_zip_reader_extract_to_callback(z, entries[i].index, sinkWrite, &sink, 0) != 0;
        ok = fclose(sink.f) == 0 && ok;
        if (sink.cancelled) {
            rc = -2;
            say(why, whyLen, "cancelled");
            goto done;
        }
        if (!ok || sink.bytes != entries[i].size) {
            say(why, whyLen, "%s is damaged in the zip", entries[i].rel);
            goto done;
        }
        if (&entries[i] != listEntry) {
            uint8_t sum[32];

            gevrSha256Final(&sink.sha, sum);
            if (memcmp(sum, findListed(list, listCount, entries[i].rel)->sum, 32) != 0) {
                say(why, whyLen, "%s doesn't match its checksum in files.sha256", entries[i].rel);
                goto done;
            }
        }
    }
    /* Validate the campaign before replacing a known-good installation. */
    if (out->m.kind == GEVR_MOD_ROM) {
        char path[PATH_CAP], patch[80];
        struct gevrRomLayout layout;
        gevrModRomFacts facts;
        size_t len;
        char *json = joinPath(path, sizeof(path), staging, "rom/layout.json") ? NULL
                     : readSmall(path, GEVR_MOD_MAX_MANIFEST_BYTES, &len);
        if (!json) {
            say(why, whyLen, "Missing or oversized rom/layout.json");
            goto done;
        }
        int bad = gevrModParseRomLayout(json, len, &layout, &facts, why, whyLen);
        free(json);
        if (bad) goto done;
        snprintf(patch, sizeof(patch), "rom/%s", facts.patch);
        if (!findListed(list, listCount, patch)) {
            say(why, whyLen, "Missing patch %s", patch);
            goto done;
        }
    }
    /* in place: the old version aside, the new one in, the old one gone */
    snprintf(name, sizeof(name), ".%s.backup", out->m.id);
    if (joinPath(dest, sizeof(dest), gevrModsRoot(), out->m.id) != 0 || joinPath(backup, sizeof(backup), gevrModsRoot(), name) != 0) {
        say(why, whyLen, "the mods folder's path is too long");
        goto done;
    }
    removeTree(backup);
    if (isDir(dest) && rename(dest, backup) != 0) {
        say(why, whyLen, "couldn't move the installed %s aside (is it in use?)", out->m.id);
        goto done;
    }
    if (rename(staging, dest) != 0) {
        rename(backup, dest);
        say(why, whyLen, "couldn't put %s in place", out->m.id);
        goto done;
    }
    staged = 0;
    removeTree(backup);
    {
        gevrSha256 s;

        gevrSha256Init(&s);
        gevrSha256Update(&s, listText, listLen);
        gevrSha256Final(&s, out->content);
    }
    if (progress) {
        progress(100, ud);
    }
    atomic_fetch_add(&s_generation, 1u);
    sysLogPrintf(LOG_NOTE, "mods: installed %s %s (%d files)", out->m.id, out->m.version, count);
    rc = 0;
done:
    if (staged) {
        removeTree(staging);
    }
    for (i = 0; entries && i < count; i++) {
        free(entries[i].rel);
    }
    free(entries);
    freeList(list, listCount);
    mz_free(manifest);
    mz_free(listText);
    return rc;
}

int gevrRomInstallMemory(const void *data, size_t len, gevrModInfo *out, char *why, size_t whyLen)
{
    mz_zip_archive z = {0};
    memset(out, 0, sizeof(*out));
    if (!mz_zip_reader_init_mem(&z, data, len, 0)) return say(why, whyLen, "Invalid ROM pack zip");
    int rc = installFrom(&z, out, NULL, NULL, why, whyLen);
    mz_zip_reader_end(&z);
    return rc;
}

int gevrModInstallZipFile(FILE *f, gevrModInfo *out, int (*progress)(int percent, void *ud), void *ud,
                          char *why, size_t whyLen)
{
    mz_zip_archive z;
    int rc;

    memset(out, 0, sizeof(*out));
    memset(&z, 0, sizeof(z));
    /* from its start: miniz takes where the file stands as the archive's start
     * and measures it (a pipe, which can't seek, fails here: a zip's index is
     * at its end) */
    if (fseek(f, 0, SEEK_SET) != 0 || !mz_zip_reader_init_cfile(&z, f, 0, 0)) {
        return say(why, whyLen, "that file isn't a zip, or couldn't be read");
    }
    rc = installFrom(&z, out, progress, ud, why, whyLen);
    mz_zip_reader_end(&z);
    if (rc != 0) {
        sysLogPrintf(LOG_WARNING, "mods: install failed: %s", why ? why : "");
    }
    return rc;
}

int gevrModInstallZip(const char *zipPath, gevrModInfo *out, int (*progress)(int percent, void *ud), void *ud,
                      char *why, size_t whyLen)
{
    FILE *f = fopen(zipPath, "rb");
    int rc;

    if (!f) {
        memset(out, 0, sizeof(*out));
        return say(why, whyLen, "that file couldn't be opened");
    }
    rc = gevrModInstallZipFile(f, out, progress, ud, why, whyLen);
    fclose(f);
    return rc;
}

/* ---- installed mods ---- */

/* A pack's ID describes what both peers load. Recheck the actual bytes
 * before advertising a selection and at boot, including manual installs. */
static int verifyRomFiles(const char *dir, ListEntry *list, int count, char *why, size_t whyLen)
{
    char path[PATH_CAP], patch[80];
    struct gevrRomLayout row;
    gevrModRomFacts facts;
    const char *required[] = {"mod.json", "rom/layout.json", patch};
    for (int i = 0; i < 3; i++) {
        const ListEntry *entry = findListed(list, count, required[i]);
        size_t len;
        char *bytes = entry && !strcmp(entry->path, required[i])
                      && !joinPath(path, sizeof(path), dir, required[i])
                      ? readSmall(path, i == 2 ? GEVR_MOD_ROM_MAX_BYTES : GEVR_MOD_MAX_MANIFEST_BYTES, &len) : NULL;
        if (!bytes) return say(why, whyLen, "Missing or unlisted %s", required[i]);
        gevrSha256 sha;
        uint8_t hash[32];
        gevrSha256Init(&sha);
        gevrSha256Update(&sha, bytes, len);
        gevrSha256Final(&sha, hash);
        if (memcmp(hash, entry->sum, 32)) {
            free(bytes);
            return say(why, whyLen, "%s changed since installation", required[i]);
        }
        if (i == 1) {
            int bad = gevrModParseRomLayout(bytes, len, &row, &facts, why, whyLen);
            if (bad) { free(bytes); return -1; }
            snprintf(patch, sizeof(patch), "rom/%s", facts.patch);
        }
        free(bytes);
    }
    return 0;
}

/* checkFiles: each listed file is there too (a start, the launcher's list);
 * without, only what names the mod and its build (the lobby's check) */
static int loadMod(const char *id, gevrModInfo *out, char *why, size_t whyLen, int checkFiles)
{
    char dir[PATH_CAP], path[PATH_CAP], shown[96];
    char *text;
    size_t len;
    ListEntry *list;
    int count, i, rc;

    memset(out, 0, sizeof(*out));
    if (!gevrModIdValid(id)) {
        return say(why, whyLen, "\"%s\" isn't a mod's id", printable(id ? id : "", shown, sizeof(shown)));
    }
    if (joinPath(dir, sizeof(dir), gevrModsRoot(), id) != 0 || !isDir(dir)) {
        return say(why, whyLen, "%s isn't installed", id);
    }
    joinPath(path, sizeof(path), dir, "mod.json");   /* dir is under PATH_CAP - 40 */
    text = readSmall(path, GEVR_MOD_MAX_MANIFEST_BYTES, &len);
    if (!text) {
        return say(why, whyLen, "%s has no readable mod.json; install it again", id);
    }
    rc = gevrModParseManifest(text, len, &out->m, why, whyLen);
    free(text);
    if (rc != 0) {
        return -1;
    }
    if (strcmp(out->m.id, id) != 0) {
        return say(why, whyLen, "the mod in %s/ calls itself %s; install it again", id, out->m.id);
    }
    joinPath(path, sizeof(path), dir, "files.sha256");
    text = readSmall(path, GEVR_MOD_MAX_LIST_BYTES, &len);
    if (!text) {
        return say(why, whyLen, "%s has no readable files.sha256; install it again", id);
    }
    {
        gevrSha256 s;

        gevrSha256Init(&s);
        gevrSha256Update(&s, text, len);
        gevrSha256Final(&s, out->content);
    }
    rc = parseList(text, len, &list, &count, why, whyLen);
    free(text);
    if (rc != 0) {
        return -1;
    }
    if (out->m.kind == GEVR_MOD_ROM && checkFiles != 1 && verifyRomFiles(dir, list, count, why, whyLen)) {
        freeList(list, count);
        return -1;
    }
    /* each listed file is there (install checked their contents) */
    for (i = 0; checkFiles && i < count; i++) {
        if (joinPath(path, sizeof(path), dir, list[i].path) != 0 || !isFile(path)) {
            say(why, whyLen, "%s is missing %s; install it again", id, printable(list[i].path, shown, sizeof(shown)));
            freeList(list, count);
            return -1;
        }
    }
    freeList(list, count);
    return 0;
}

/* A menu label local to this installation. Never use it to construct a path. */
void gevrRomLocalTitle(gevrModInfo *info, const char *label)
{
    char dir[PATH_CAP], path[PATH_CAP], title[GEVR_MOD_TITLE_MAX + 1];
    if (info->m.kind != GEVR_MOD_ROM || !gevrModIdValid(info->m.id) || joinPath(dir, sizeof(dir), gevrModsRoot(), info->m.id)
        || joinPath(path, sizeof(path), dir, "local-title.txt")) return;
    if (label) {
        for (const char *p = label; *p; p++) if (*p == '/' || *p == '\\') label = p + 1;
        const char *dot = strrchr(label, '.');
        size_t n = dot ? (size_t)(dot - label) : strlen(label);
        if (!n) return;
        if (n > GEVR_MOD_TITLE_MAX) n = GEVR_MOD_TITLE_MAX;
        while (n && ((unsigned char)label[n] & 0xc0) == 0x80) n--;
        memcpy(title, label, n);
        title[n] = 0;
    } else {
        size_t n;
        char *text = readSmall(path, GEVR_MOD_TITLE_MAX, &n);
        if (!text) return;
        memcpy(title, text, n + 1);
        free(text);
    }
    if (!title[0] || strstr(title, "##")) return;
    for (const unsigned char *p = (const unsigned char *)title; *p; p++) if (*p < 32) return;
    if (label) {
        FILE *f = fopen(path, "wb");
        if (!f) return;
        fputs(title, f);
        fclose(f);
    }
    strcpy(info->m.title, title);
}

int gevrModLoad(const char *id, gevrModInfo *out, char *why, size_t whyLen)
{
    int rc = loadMod(id, out, why, whyLen, 1);
    if (!rc) gevrRomLocalTitle(out, NULL);
    return rc;
}

const gevrModInfo *gevrModPlay(void)
{
    /* the launcher's choice, read again only when it or its files.sha256 changes */
    static gevrModInfo chosen;
    static char chosenId[GEVR_MOD_ID_MAX + 1];
    static long long chosenStamp = -2;
    static unsigned chosenGeneration = ~0u;
    static int chosenOk;
    char dir[PATH_CAP], path[PATH_CAP], why[256];
    struct stat st;
    long long stamp = -1;

    if (s_hasActive) {
        return &s_active;
    }
    if (!gevrModIdValid(VrCampaignMod)) {
        return NULL;
    }
    if (joinPath(dir, sizeof(dir), gevrModsRoot(), VrCampaignMod) == 0 && joinPath(path, sizeof(path), dir, "files.sha256") == 0
        && stat(path, &st) == 0) {
        stamp = (long long)st.st_mtime * 1000003LL + (long long)st.st_size;
    }
    const unsigned generation = atomic_load(&s_generation);

    /* an update installed within the same second can leave the list's time and size as they were */
    if (strcmp(chosenId, VrCampaignMod) != 0 || stamp != chosenStamp || generation != chosenGeneration) {
        strcpy(chosenId, VrCampaignMod);
        chosenStamp = stamp;
        chosenGeneration = generation;
        chosenOk = loadMod(VrCampaignMod, &chosen, why, sizeof(why), 0) == 0 && gevrModKindCampaign(chosen.m.kind);
        if (chosenOk) gevrRomLocalTitle(&chosen, NULL);
    }
    return chosenOk ? &chosen : NULL;
}

int gevrModRemove(const char *id, char *why, size_t whyLen)
{
    char dest[PATH_CAP], gone[PATH_CAP], name[GEVR_MOD_ID_MAX + 16];

    if (!gevrModIdValid(id)) {
        return say(why, whyLen, "that isn't a mod's id");
    }
    snprintf(name, sizeof(name), ".%s.removing", id);
    if (joinPath(dest, sizeof(dest), gevrModsRoot(), id) != 0 || joinPath(gone, sizeof(gone), gevrModsRoot(), name) != 0
        || !isDir(dest)) {
        return say(why, whyLen, "%s isn't installed", id);
    }
    removeTree(gone);
    if (rename(dest, gone) != 0) {
        return say(why, whyLen, "couldn't remove %s (is it in use?)", id);
    }
    removeTree(gone);
    atomic_fetch_add(&s_generation, 1u);
    sysLogPrintf(LOG_NOTE, "mods: removed %s", id);
    return 0;
}

static int compareIds(const void *a, const void *b)
{
    return strcmp((const char *)a, (const char *)b);
}

int gevrModList(char (*ids)[GEVR_MOD_ID_MAX + 1], int max)
{
    DIR *d = opendir(gevrModsRoot());
    struct dirent *e;
    char path[PATH_CAP];
    int n = 0;

    if (!d) {
        return 0;
    }
    while ((e = readdir(d)) != NULL && n < max) {
        if (!gevrModIdValid(e->d_name)) {
            continue;
        }
        if (joinPath(path, sizeof(path), gevrModsRoot(), e->d_name) == 0 && isDir(path)) {
            strcpy(ids[n++], e->d_name);
        }
    }
    closedir(d);
    qsort(ids, (size_t)n, sizeof(ids[0]), compareIds);
    return n;
}

/* A crash's leftovers: a half-unpacked or half-removed mod goes, and an
 * update caught between its two renames gets its old version back. */
static void tidy(void)
{
    DIR *d = opendir(gevrModsRoot());
    struct dirent *e;
    char names[64][GEVR_MOD_ID_MAX + 16];
    int n = 0, i;

    if (!d) {
        return;
    }
    while ((e = readdir(d)) != NULL && n < 64) {
        if (e->d_name[0] == '.' && strcmp(e->d_name, ".") != 0 && strcmp(e->d_name, "..") != 0
            && strlen(e->d_name) < sizeof(names[0])) {
            strcpy(names[n++], e->d_name);
        }
    }
    closedir(d);
    for (i = 0; i < n; i++) {
        char path[PATH_CAP], dest[PATH_CAP], id[GEVR_MOD_ID_MAX + 16];
        const size_t len = strlen(names[i]);

        if (joinPath(path, sizeof(path), gevrModsRoot(), names[i]) != 0) {
            continue;
        }
        if (len > 8 && !strcmp(names[i] + len - 7, ".backup")) {
            memcpy(id, names[i] + 1, len - 8);
            id[len - 8] = '\0';
            if (gevrModIdValid(id) && joinPath(dest, sizeof(dest), gevrModsRoot(), id) == 0 && !isDir(dest)
                && rename(path, dest) == 0) {
                sysLogPrintf(LOG_NOTE, "mods: put %s back after an interrupted update", id);
                continue;
            }
            removeTree(path);
        } else if (endsWithFolded(names[i], ".unpacking") || endsWithFolded(names[i], ".removing")) {
            removeTree(path);
        }
    }
}

/* ---- "rom" packs: rom/layout.json and the cartridge (docs/rom-hack-converter.md) ---- */

static struct {
    struct gevrRomLayout layout;
    gevrModRomFacts facts;
} s_rom;
static int s_romOk;

/*
 * The layout fields a pack may set; the rest stay GoldenEye's. Scalars, and
 * lists (heldprops, gadgetuse, ...) or lists of rows (bond, itemas) of a
 * fixed length, each element 1, 2 (signed) or 4 bytes.
 */
#define ROM_FIELD(name) { #name, offsetof(struct gevrRomLayout, name), sizeof(((struct gevrRomLayout *)0)->name), 0, 0 }
#define ROM_LIST(name, rows, cols) { #name, offsetof(struct gevrRomLayout, name), \
    sizeof(((struct gevrRomLayout *)0)->name) / ((rows) * (cols)), rows, cols }
static const struct {
    const char *key;
    size_t off, bytes;
    int rows, cols;   /* 0: a scalar */
} s_romFields[] = {
    ROM_FIELD(romsize), ROM_FIELD(images), ROM_FIELD(imagesrom), ROM_FIELD(numimages), ROM_FIELD(imagestride),
    ROM_FIELD(imagemask), ROM_FIELD(chrs), ROM_FIELD(numchrs), ROM_FIELD(animdata), ROM_FIELD(globalimages),
    ROM_FIELD(globalbytes), ROM_FIELD(props), ROM_FIELD(numprops), ROM_FIELD(explosions), ROM_FIELD(hats),
    ROM_FIELD(hatfirst), ROM_FIELD(hatcount), ROM_FIELD(rarelogo), ROM_FIELD(animtable1), ROM_FIELD(animtable2),
    ROM_FIELD(memstrings), ROM_FIELD(randomtracks), ROM_FIELD(mpchars), ROM_FIELD(mpcharcount),
    ROM_FIELD(headpools), ROM_FIELD(headmask), ROM_FIELD(headwomen), ROM_FIELD(footsteps), ROM_FIELD(aihooks),
    ROM_LIST(bond, 9, 2), ROM_LIST(heldprops, 32, 1), ROM_FIELD(nummissions), ROM_FIELD(creditsafter),
    ROM_FIELD(advancebelow), ROM_FIELD(watchtint), ROM_FIELD(maleheads), ROM_FIELD(nolaser),
    ROM_FIELD(titlebody), ROM_FIELD(titlehead), ROM_LIST(itemas, 4, 2), ROM_FIELD(bgcradle), ROM_FIELD(bgdam),
    ROM_LIST(gadgetuse, 2, 1), ROM_FIELD(autogunmask), ROM_LIST(glasspen, 2, 1), ROM_FIELD(timedcase),
    ROM_FIELD(caseammo), ROM_FIELD(buttmelee), ROM_FIELD(cars), ROM_LIST(bonusmissions, 2, 1),
};
#undef ROM_FIELD
#undef ROM_LIST
#define ROM_FIELD_COUNT ((int)(sizeof(s_romFields) / sizeof(s_romFields[0])))
typedef char gevrRomFieldsFitSeen[ROM_FIELD_COUNT <= 64 ? 1 : -1];   /* fieldSeen is 64 bits */
#define GEVR_ROM_AMMO_TYPES 30   /* AMMOTYPE_MAX (bondconstants.h): the weapon case's ammo */

/* A whole number up to 32 bits: JSON's, or a string ("0x963b94", "2698"), as addresses read best in hex. */
static int jU32(Json *j, const char *key, uint32_t *out)
{
    if (jPeek(j) == '"') {
        char text[24], *end;
        unsigned long long v;
        const int n = jString(j, text, sizeof(text), NULL);

        if (n == -1) return -1;
        if (n <= 0 || text[0] == '-' || text[0] == '+' || text[0] == ' ') {
            return jFail(j, "\"%s\" must be a whole number", key);
        }
        v = strtoull(text, &end, 0);
        if (*end || v > 0xffffffffull) {
            return jFail(j, "\"%s\" must be a whole number up to 0xffffffff", key);
        }
        *out = (uint32_t)v;
        return 0;
    } else {
        long long v;
        int whole;

        if (jNumber(j, &v, &whole) != 0) return -1;
        if (!whole || v < 0) {
            return jFail(j, "\"%s\" must be a whole number (write big ones as \"0x...\")", key);
        }
        *out = (uint32_t)v;
        return 0;
    }
}

/* A whole number, negative too: JSON's, or a string ("-1", "0x7f"). */
static int jWhole(Json *j, const char *key, long long *out)
{
    if (jPeek(j) == '"') {
        char text[24], *end;
        const int n = jString(j, text, sizeof(text), NULL);

        if (n == -1) return -1;
        if (n <= 0 || text[0] == ' ' || text[0] == '+') return jFail(j, "\"%s\" must be a whole number", key);
        *out = strtoll(text, &end, 0);
        if (*end) return jFail(j, "\"%s\" must be a whole number", key);
        return 0;
    } else {
        int whole;

        if (jNumber(j, out, &whole) != 0) return -1;
        if (!whole) return jFail(j, "\"%s\" must be a whole number", key);
        return 0;
    }
}

/* One element of a layout field, stored at its width: 1 byte (0-255), 2 (signed), 4 (unsigned). */
static int romValue(Json *j, const char *key, size_t bytes, uint8_t *at)
{
    long long v;

    if (bytes == 4) {
        uint32_t u;

        if (jU32(j, key, &u)) return -1;
        memcpy(at, &u, 4);
        return 0;
    }
    if (jWhole(j, key, &v)) return -1;
    if (bytes == 1) {
        if (v < 0 || v > 0xff) return jFail(j, "\"%s\" must be 0 to 255", key);
        *at = (uint8_t)v;
    } else {
        int16_t h;

        if (v < -32768 || v > 32767) return jFail(j, "\"%s\" must be -32768 to 32767", key);
        h = (int16_t)v;
        memcpy(at, &h, 2);
    }
    return 0;
}

/* [a, b, ...] of exactly rows numbers, or [[a, b], ...] of exactly rows rows of cols. */
static int romList(Json *j, const char *key, size_t bytes, int rows, int cols, uint8_t *at)
{
    int r, c;

    if (!jTake(j, '[')) return jFail(j, "\"%s\" must be a list", key);
    for (r = 0; r < rows; r++) {
        if (r && !jTake(j, ',')) return jFail(j, "\"%s\" must list %d %s", key, rows, cols > 1 ? "rows" : "numbers");
        if (cols > 1 && !jTake(j, '[')) return jFail(j, "\"%s\" rows are lists of %d numbers", key, cols);
        for (c = 0; c < cols; c++) {
            if (c && !jTake(j, ',')) return jFail(j, "\"%s\" rows are lists of %d numbers", key, cols);
            if (romValue(j, key, bytes, at + ((size_t)r * cols + c) * bytes)) return -1;
        }
        if (cols > 1 && !jTake(j, ']')) return jFail(j, "\"%s\" rows are lists of %d numbers", key, cols);
    }
    if (!jTake(j, ']')) return jFail(j, "\"%s\" must list %d %s", key, rows, cols > 1 ? "rows" : "numbers");
    return 0;
}

static int jHexBytes(Json *j, const char *key, uint8_t *out, size_t bytes)
{
    char text[72];
    const int n = jString(j, text, sizeof(text), NULL);
    size_t i;

    if (n == -1) return -1;
    if (n != (int)(bytes * 2)) {
        return jFail(j, "\"%s\" must be %d hex digits", key, (int)(bytes * 2));
    }
    for (i = 0; i < bytes; i++) {
        const int hi = jHex((unsigned char)text[2 * i]), lo = jHex((unsigned char)text[2 * i + 1]);

        if (hi < 0 || lo < 0) {
            return jFail(j, "\"%s\" must be %d hex digits", key, (int)(bytes * 2));
        }
        out[i] = (uint8_t)(hi * 16 + lo);
    }
    return 0;
}

/* [[a, b], ...] or [[a, b, c], ...]: up to rows rows of cols numbers. */
static int jU32Rows(Json *j, const char *key, uint32_t *out, int rows, int cols, int *count)
{
    int r = 0;

    if (!jTake(j, '[')) return jFail(j, "\"%s\" must be a list", key);
    if (!jTake(j, ']')) {
        for (;;) {
            int c;

            if (r >= rows) return jFail(j, "\"%s\" has more than %d rows", key, rows);
            if (!jTake(j, '[')) return jFail(j, "\"%s\" rows are lists of %d numbers", key, cols);
            for (c = 0; c < cols; c++) {
                if (c && !jTake(j, ',')) return jFail(j, "\"%s\" rows are lists of %d numbers", key, cols);
                if (jU32(j, key, &out[r * cols + c])) return -1;
            }
            if (!jTake(j, ']')) return jFail(j, "\"%s\" rows are lists of %d numbers", key, cols);
            r++;
            if (jTake(j, ']')) break;
            if (!jTake(j, ',')) return jFail(j, "expected ',' or ']' in \"%s\"", key);
        }
    }
    *count = r;
    return 0;
}

static int romAddressOk(uint32_t at, uint32_t len, uint32_t romsize)
{
    return (uint64_t)at + len <= romsize;
}

int gevrModParseRomLayout(const char *json, size_t len, struct gevrRomLayout *out, gevrModRomFacts *facts,
                          char *why, size_t whyLen)
{
    enum { R_FORMAT, R_NAME, R_PATCH, R_SOURCE, R_TARGET, R_TITLE, R_CODE, R_CRC, R_ROMSIZE, R_REQUIRED };
    static const char *const required[R_REQUIRED] = { "format", "name", "patch", "sourceSha256", "targetSha256",
                                                      "title", "code", "crc", "romsize" };
    const struct gevrRomLayout *ge = gevrRomCampaignLayout(GEVR_CAMPAIGN_GE);
    unsigned seen = 0;
    uint64_t fieldSeen = 0;
    int format = 0, k;
    Json j;

    memset(facts, 0, sizeof(*facts));
    if (!ge) {
        return say(why, whyLen, "rom/layout.json: this build has no GoldenEye row to start from");
    }
    *out = *ge;   /* GoldenEye's own tables, but for what the pack names */
    out->variant = 1;
    out->name = facts->name;
    out->tag = "rom";
    out->title = facts->title;
    out->code = facts->code;
    j.p = json;
    j.end = json + len;
    j.file = "rom/layout.json";
    j.why = why;
    j.whyLen = whyLen;
    j.failed = 0;
    if (len > GEVR_MOD_MAX_MANIFEST_BYTES) {
        return jFail(&j, "bigger than %d KB", GEVR_MOD_MAX_MANIFEST_BYTES >> 10);
    }
    if (!jTake(&j, '{')) {
        return jFail(&j, "must be one JSON object ({ ... })");
    }
    if (!jTake(&j, '}')) {
        for (;;) {
            char key[24];
            const int n = jString(&j, key, sizeof(key), NULL);
            int known = -1, field = -1, plain = 1;

            if (n == -1) return -1;
            if (n == -2) return jFail(&j, "a key is longer than %d characters", (int)sizeof(key) - 1);
            if (!jTake(&j, ':')) return jFail(&j, "expected ':' after a key");
            for (k = 0; k < R_REQUIRED; k++) {
                if (!strcmp(key, required[k])) known = k;
            }
            for (k = 0; k < ROM_FIELD_COUNT; k++) {
                if (!strcmp(key, s_romFields[k].key)) field = k;
            }
            if (known >= 0) {
                if (seen & (1u << known)) return jFail(&j, "\"%s\" appears twice", key);
                seen |= 1u << known;
            }
            if (field >= 0) {
                uint8_t *at = (uint8_t *)out + s_romFields[field].off;

                if (fieldSeen & (1ull << field)) return jFail(&j, "\"%s\" appears twice", key);
                fieldSeen |= 1ull << field;
                if (s_romFields[field].rows) {
                    if (romList(&j, key, s_romFields[field].bytes, s_romFields[field].rows, s_romFields[field].cols, at)) {
                        return -1;
                    }
                } else if (romValue(&j, key, s_romFields[field].bytes, at)) {
                    return -1;
                }
            } else if (known == R_FORMAT) {
                uint32_t v;

                if (jU32(&j, key, &v)) return -1;
                format = (int)(v > 1000 ? 1000 : v);
            } else if (known == R_NAME) {
                if (jText(&j, key, facts->name, sizeof(facts->name), 1)) return -1;
            } else if (known == R_PATCH) {
                if (jText(&j, key, facts->patch, sizeof(facts->patch), 1)) return -1;
                if (!pathOk(facts->patch) || strchr(facts->patch, '/')) {
                    return jFail(&j, "\"patch\" must name a file beside it in rom/");
                }
            } else if (known == R_SOURCE) {
                if (jHexBytes(&j, key, facts->source, sizeof(facts->source))) return -1;
            } else if (known == R_TARGET) {
                if (jHexBytes(&j, key, facts->target, sizeof(facts->target))) return -1;
            } else if (known == R_TITLE) {
                const int t = jString(&j, facts->title, sizeof(facts->title), &plain);

                if (t == -1) return -1;
                if (t <= 0 || !plain) return jFail(&j, "\"title\" must be the header's name, 1 to 20 plain characters");
            } else if (known == R_CODE) {
                const int t = jString(&j, facts->code, sizeof(facts->code), &plain);

                if (t == -1) return -1;
                if (t != 4 || !plain) return jFail(&j, "\"code\" must be the header's 4-character game code");
            } else if (known == R_CRC) {
                if (jHexBytes(&j, key, out->crc, sizeof(out->crc))) return -1;
            } else if (!strcmp(key, "raw")) {
                uint32_t raw[8][2];
                int rows;

                if (jU32Rows(&j, key, &raw[0][0], 8, 2, &rows)) return -1;
                if (rows != 8) return jFail(&j, "\"raw\" must list all 8 banks");
                memcpy(out->raw, raw, sizeof(raw));
            } else if (!strcmp(key, "pieces")) {
                uint32_t pieces[3][3];
                int rows;

                if (jU32Rows(&j, key, &pieces[0][0], 3, 3, &rows)) return -1;
                memset(out->pieces, 0, sizeof(out->pieces));
                for (k = 0; k < rows; k++) {
                    out->pieces[k].vram = pieces[k][0];
                    out->pieces[k].rom = pieces[k][1];
                    out->pieces[k].len = pieces[k][2];
                }
            } else if (key[0] == '_') {
                if (jSkip(&j, 0)) return -1;   /* the converter's notes */
            } else {
                /* fail closed: a layout this build can't read in full doesn't play */
                return jFail(&j, "\"%s\" isn't a layout field this build reads", key);
            }
            if (jTake(&j, '}')) break;
            if (!jTake(&j, ',')) return jFail(&j, "expected ',' or '}'");
            if (jPeek(&j) == '}') return jFail(&j, "a comma before '}'");
        }
    }
    if (jPeek(&j) != -1) {
        return jFail(&j, "has text after its closing '}'");
    }
    for (k = 0; k < R_REQUIRED; k++) {
        if (!(seen & (1u << k))) return jFail(&j, "\"%s\" is missing", required[k]);
    }
    if (format != 1) {
        return jFail(&j, "\"format\" %d isn't one this build reads (1)", format);
    }
    /* checked here, before a byte is read: every bank inside the cartridge, the tables' shapes sane */
    if (out->romsize < (8u << 20) || out->romsize > GEVR_MOD_ROM_MAX_BYTES) {
        return jFail(&j, "\"romsize\" must be 8 to 64 MB");
    }
    if ((out->imagestride != 4 && out->imagestride != 8) || !out->imagemask || !out->numimages
        || out->numimages > 4096 || !out->imagesrom || out->imagesrom >= out->romsize) {
        return jFail(&j, "the image table (\"imagesrom\", \"numimages\", \"imagestride\", \"imagemask\") doesn't fit");
    }
    for (k = 0; k < 8; k++) {
        if (!romAddressOk(out->raw[k][0], out->raw[k][1], out->romsize)) {
            return jFail(&j, "\"raw\" bank %d reaches past the cartridge", k);
        }
    }
    for (k = 0; k < 3; k++) {
        if (out->pieces[k].len && !romAddressOk(out->pieces[k].rom, out->pieces[k].len, out->romsize)) {
            return jFail(&j, "\"pieces\" row %d reaches past the cartridge", k);
        }
    }
    if ((out->animdata && out->animdata >= out->romsize) || (out->rarelogo && out->rarelogo >= out->romsize)
        || !romAddressOk(out->globalimages, out->globalbytes, out->romsize)) {
        return jFail(&j, "a segment (\"animdata\", \"globalimages\", \"rarelogo\") is past the cartridge");
    }
    if (!out->numchrs || !out->chrs || !out->numprops || !out->props) {
        return jFail(&j, "the character and prop tables can't be empty");
    }
    /* what names a table's row is inside it: Bond's outfits, the title's Bond, the held props */
    for (k = 0; k < 9; k++) {
        if (out->bond[k][0] >= out->numchrs || out->bond[k][1] >= out->numchrs) {
            return jFail(&j, "\"bond\" row %d names a character past \"numchrs\"", k);
        }
    }
    if (out->titlebody && (out->titlebody >= out->numchrs || out->titlehead >= out->numchrs)) {
        return jFail(&j, "\"titlebody\"/\"titlehead\" name a character past \"numchrs\"");
    }
    for (k = 0; k < 32; k++) {
        if (out->heldprops[k] < -1 || out->heldprops[k] >= (int)out->numprops) {
            return jFail(&j, "\"heldprops\" %d names a prop past \"numprops\"", k);
        }
    }
    if (out->caseammo >= GEVR_ROM_AMMO_TYPES) {
        return jFail(&j, "\"caseammo\" must be an ammo type below %d", GEVR_ROM_AMMO_TYPES);
    }
    if (out->hatcount > 1024 || out->hatfirst > out->numchrs) {
        return jFail(&j, "the hat table (\"hatfirst\", \"hatcount\") doesn't fit");
    }
    return 0;
}

/* gevrModBoot: the active pack's rom/layout.json, and its patch is there. */
static int romPackLoad(const char *id, char *why, size_t whyLen)
{
    char dir[PATH_CAP], path[PATH_CAP];
    char *text;
    size_t len;
    int rc;

    s_romOk = 0;
    if (joinPath(dir, sizeof(dir), gevrModsRoot(), id) != 0 || joinPath(path, sizeof(path), dir, "rom/layout.json") != 0) {
        return say(why, whyLen, "its folder's path is too long");
    }
    text = readSmall(path, GEVR_MOD_MAX_MANIFEST_BYTES, &len);
    if (!text) {
        return say(why, whyLen, "it has no readable rom/layout.json; install it again");
    }
    rc = gevrModParseRomLayout(text, len, &s_rom.layout, &s_rom.facts, why, whyLen);
    free(text);
    if (rc != 0) {
        return -1;
    }
    if (joinPath(path, sizeof(path), dir, "rom") != 0 || joinPath(dir, sizeof(dir), path, s_rom.facts.patch) != 0
        || !isFile(dir)) {
        return say(why, whyLen, "it is missing rom/%s; install it again", s_rom.facts.patch);
    }
    s_romOk = 1;
    return 0;
}

const struct gevrRomLayout *gevrModRomLayout(void)
{
    return s_hasActive && s_active.m.kind == GEVR_MOD_ROM && s_romOk ? &s_rom.layout : NULL;
}

uint8_t *gevrModRomBuild(const uint8_t *base, uint32_t baseLen, uint32_t *outLen, char *why, size_t whyLen)
{
    char dir[PATH_CAP], path[PATH_CAP];
    uint8_t sum[32], *patch, *out;
    size_t patchLen, built = 0;
    gevrSha256 s;

    *outLen = 0;
    if (!gevrModRomLayout()) {
        say(why, whyLen, "no ROM hack pack is playing");
        return NULL;
    }
    gevrSha256Init(&s);
    gevrSha256Update(&s, base, baseLen);
    gevrSha256Final(&s, sum);
    if (memcmp(sum, s_rom.facts.source, 32) != 0) {
        say(why, whyLen, "its patch is for the retail USA GoldenEye 007, and this ge.z64 is a different dump");
        return NULL;
    }
    if (joinPath(dir, sizeof(dir), gevrModsRoot(), s_active.m.id) != 0 || joinPath(path, sizeof(path), dir, "rom") != 0
        || joinPath(dir, sizeof(dir), path, s_rom.facts.patch) != 0) {
        say(why, whyLen, "its folder's path is too long");
        return NULL;
    }
    patch = (uint8_t *)readSmall(dir, GEVR_MOD_ROM_MAX_BYTES, &patchLen);
    if (!patch) {
        say(why, whyLen, "rom/%s is unreadable or bigger than %u MB", s_rom.facts.patch,
            (unsigned)(GEVR_MOD_ROM_MAX_BYTES >> 20));
        return NULL;
    }
    out = gevrPatchApply(base, baseLen, patch, patchLen, GEVR_MOD_ROM_MAX_BYTES, &built, why, whyLen);
    free(patch);
    if (!out) {
        return NULL;
    }
    gevrSha256Init(&s);
    gevrSha256Update(&s, out, built);
    gevrSha256Final(&s, sum);
    if (built != s_rom.layout.romsize || memcmp(sum, s_rom.facts.target, 32) != 0) {
        free(out);
        say(why, whyLen, "its patch built a different cartridge from the one the pack was made for");
        return NULL;
    }
    sysLogPrintf(LOG_NOTE, "mods: built %s's cartridge (%u bytes) from rom/%s", s_active.m.id, (unsigned)built,
                 s_rom.facts.patch);
    *outLen = (uint32_t)built;
    return out;
}

/* ---- play modes (docs/mod-system.md, Play modes) ---- */

unsigned gevrModSessionPlayMode(void)
{
#if defined(GEVR_HEADLESS)
    return 0;   /* the dedicated server plays no seat: its joiners are checked (net_core.c) */
#elif (defined(ANDROID) && !defined(GEVR_MOBILE)) || defined(GEVR_PCVR)
    extern int VrPlayMode;   /* 1 stereo VR, 0 the flat screen */
    return VrPlayMode == 1 ? GEVR_MOD_PLAY_VR : GEVR_MOD_PLAY_FLAT;
#else
    return GEVR_MOD_PLAY_FLAT;
#endif
}

/* ---- this run's mod campaign ---- */

static void note(const char *fmt, ...)
{
    char text[400];
    FILE *f;
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(text, sizeof(text), fmt, ap);
    va_end(ap);
    sysLogPrintf(LOG_ERROR, "mods: %s", text);
    /* the launcher shows it next and deletes it (vr_menus.cpp) */
    f = fsFileOpenWrite(GEVR_CAMPAIGN_FAILED_FILE);
    if (f) {
        fputs(text, f);
        fclose(f);
    }
}

void gevrModStartup(void)
{
    gevrModsRoot();
    tidy();
}

static void hackRunRecord(void);

void gevrModBoot(void)
{
    char why[256];
    const char *refusal;

    gevrModStartup();
    s_hasActive = 0;
    s_romOk = 0;
    if (!VrCampaignMod[0]) {
        hackRunRecord();
        return;
    }
    int result = loadMod(VrCampaignMod, &s_active, why, sizeof(why), 2);
    if (!result) gevrRomLocalTitle(&s_active, NULL);
    if (result != 0) {
        if (s_active.m.kind == GEVR_MOD_ROM && VrCampaign == GEVR_CAMPAIGN_GE)
            note("%s did not start: %s. GoldenEye started instead.", s_active.m.title, why);
        else
            note("The mod campaign did not start: %s.", why);
    } else if (!gevrModKindCampaign(s_active.m.kind)) {
        note("%s is an overlay, not a campaign, so it did not start.", s_active.m.title);
    } else if (s_active.m.kind == GEVR_MOD_ROM && romPackLoad(s_active.m.id, why, sizeof(why)) != 0) {
        note("%s did not start: %s.", s_active.m.title, why);
    } else if ((refusal = gevrModPlayModeRefusal(s_active.m.playModes, gevrModSessionPlayMode())) != NULL) {
        /* the ini can name it from another device (cloud sync) or before Play mode changed */
        note("%s did not start: %s.", s_active.m.title, refusal);
    } else {
        VrCampaign = s_active.m.base;
        s_hasActive = 1;
        sysLogPrintf(LOG_NOTE, "mods: playing %s %s by %s", s_active.m.id, s_active.m.version, s_active.m.by);
        hackRunRecord();
        return;
    }
    VrCampaignMod[0] = '\0';
    hackRunRecord();
}

void gevrModBaseFailed(const char *campaignName)
{
    if (!s_hasActive) {
        return;
    }
    note("%s needs %s, which did not load, so GoldenEye started instead.", s_active.m.title,
         campaignName ? campaignName : "its cartridge");
    s_hasActive = 0;
    VrCampaignMod[0] = '\0';
    hackRunRecord();
}

const gevrModInfo *gevrModActive(void)
{
    return s_hasActive ? &s_active : NULL;
}

void gevrModRomFailed(const char *why)
{
    if (!s_hasActive) {
        return;
    }
    note("%s did not start: %s. GoldenEye started instead.", s_active.m.title, why && why[0] ? why : "its cartridge didn't load");
    s_hasActive = 0;
    s_romOk = 0;
    VrCampaignMod[0] = '\0';
    hackRunRecord();
}

/* ---- community ROM hack runs (gevr_modpack.h): no crash report, out at unsupported data ---- */

#ifdef ANDROID
extern const char *sysGetDataPath(void);
#endif

void gevrModRunPath(char *out, size_t n, const char *name)
{
#if defined(ANDROID)
    /* the files folder (LogReporter's getExternalFilesDir, gevr.log's): data's parent */
    snprintf(out, n, "%s/../%s", sysGetDataPath(), name);
#elif defined(GEVR_WEB)
    snprintf(out, n, "/data/%s", name);   /* IndexedDB's, kept over the page's reload */
#else
    snprintf(out, n, "%s", name);         /* beside gevr.log: the working folder */
#endif
}

/* one line of the record: no line breaks from a manifest's text */
static void oneLine(char *s)
{
    for (; *s; s++) {
        if (*s == '\r' || *s == '\n') *s = ' ';
    }
}

int gevrModHackDataFallback(void)
{
    static int test = -1;   /* GEVR_TEST_HACK_FALLBACK=1: a test plays a fallback on retail data */

    if (test < 0) {
        const char *e = getenv("GEVR_TEST_HACK_FALLBACK");
        test = e != NULL && e[0] == '1';
    }
    return test || (s_hasActive && s_active.m.kind == GEVR_MOD_ROM);
}

int gevrModHackRun(gevrHackRun *out)
{
    size_t i;

    if (!s_hasActive || s_active.m.kind != GEVR_MOD_ROM) {
        return 0;
    }
    memset(out, 0, sizeof(*out));
    snprintf(out->name, sizeof(out->name), "%s", s_active.m.title[0] ? s_active.m.title : s_active.m.id);
    snprintf(out->id, sizeof(out->id), "%s", s_active.m.id);
    if (s_romOk) {
        for (i = 0; i < sizeof(s_rom.facts.target); i++) {
            snprintf(out->hash + 2 * i, 3, "%02x", s_rom.facts.target[i]);
        }
    }
    if (!strcmp(s_active.m.by, "Local import")) {
        snprintf(out->source, sizeof(out->source), "local import (a patch or cartridge the player chose)");
    } else {
        snprintf(out->source, sizeof(out->source), "pack %s %s by %s%s%s", s_active.m.id, s_active.m.version,
                 s_active.m.by, s_active.m.site[0] ? ", " : "", s_active.m.site);
    }
    oneLine(out->name);
    oneLine(out->source);
    return 1;
}

static long long nowMs(void)
{
    return (long long)time(NULL) * 1000;
}

static int myPid(void)
{
#ifdef _WIN32
    return (int)_getpid();
#else
    return (int)getpid();
#endif
}

static atomic_int s_hackStop;         /* gevrModHackStop's answer */
static atomic_int s_hackStopLineSet;  /* s_hackStopLine is written */
static char s_hackStopLine[256];
static atomic_int s_hackDataWatch;    /* this run plays a hack: its log lines are looked at */

/* GEVR_HACK_RUN_FILE, at every boot: this run's hack, or none */
static void hackRunRecord(void)
{
    char path[PATH_CAP];
    gevrHackRun h;
    FILE *f;

    gevrModRunPath(path, sizeof(path), GEVR_HACK_RUN_FILE);
    atomic_store(&s_hackDataWatch, 0);
#ifndef GEVR_HEADLESS   /* a dedicated server sends no report and has no menus */
    if (gevrModHackRun(&h)) {
        f = fopen(path, "wb");
        if (f) {
            fprintf(f, "%d %lld\nname=%s\nid=%s\nhash=%s\nsource=%s\n", myPid(), nowMs(), h.name, h.id, h.hash, h.source);
            fclose(f);
        }
        atomic_store(&s_hackDataWatch, 1);
        sysLogPrintf(LOG_NOTE, "mods: community ROM hack run: %s (%s, cartridge %s): reports are kept, not sent", h.name, h.source,
                     h.hash[0] ? h.hash : "unknown");
        return;
    }
#else
    (void)h;
    (void)f;
#endif
    remove(path);
}

void gevrModLogLine(const char *msg)
{
    int none = 0;

    if (!atomic_load(&s_hackDataWatch) || strncmp(msg, GEVR_HACK_DATA_PREFIX, sizeof(GEVR_HACK_DATA_PREFIX) - 1) != 0) {
        return;
    }
    if (!atomic_compare_exchange_strong(&s_hackStop, &none, 1)) {
        return;   /* asked already: a second line, or one while the session ends */
    }
    snprintf(s_hackStopLine, sizeof(s_hackStopLine), "%s", msg);
    oneLine(s_hackStopLine);
    atomic_store(&s_hackStopLineSet, 1);
}

void gevrModHackStopRemote(void)
{
    int none = 0;

    if (atomic_load(&s_hackDataWatch)) {
        atomic_compare_exchange_strong(&s_hackStop, &none, 2);
    }
}

int gevrModHackStop(void)
{
    return atomic_load(&s_hackDataWatch) ? atomic_load(&s_hackStop) : 0;
}

int gevrModHackStopWrite(void)
{
    char path[PATH_CAP];
    gevrHackRun h;
    FILE *f;
    const int why = gevrModHackStop();

    if (!why || !gevrModHackRun(&h)) {
        return -1;
    }
    gevrModRunPath(path, sizeof(path), GEVR_HACK_STOPPED_FILE);
    f = fopen(path, "wb");
    if (!f) {
        return -1;
    }
    fprintf(f, "reason=%s\nname=%s\nid=%s\nhash=%s\nsource=%s\nline=%s\n", why == 2 ? "host" : "data", h.name, h.id,
            h.hash, h.source, atomic_load(&s_hackStopLineSet) ? s_hackStopLine : "");
    fclose(f);
    return 0;
}

int gevrModHackStoppedRead(gevrHackRun *out)
{
    char path[PATH_CAP];
    char *text, *line, *next;
    size_t len;

    gevrModRunPath(path, sizeof(path), GEVR_HACK_STOPPED_FILE);
    text = readSmall(path, 4096, &len);
    if (!text) {
        return 0;
    }
    memset(out, 0, sizeof(*out));
    for (line = text; line && *line; line = next) {
        next = strchr(line, '\n');
        if (next) {
            *next++ = '\0';
        }
        line[strcspn(line, "\r")] = '\0';
#define HACK_FIELD(key, field) \
        if (!strncmp(line, key "=", sizeof(key))) snprintf(out->field, sizeof(out->field), "%s", line + sizeof(key));
        HACK_FIELD("reason", reason)
        HACK_FIELD("name", name)
        HACK_FIELD("id", id)
        HACK_FIELD("hash", hash)
        HACK_FIELD("source", source)
        HACK_FIELD("line", line)
#undef HACK_FIELD
    }
    free(text);
    if (!out->reason[0]) {
        snprintf(out->reason, sizeof(out->reason), "crash");
    }
    if (!out->name[0]) {
        snprintf(out->name, sizeof(out->name), "%s", out->id[0] ? out->id : "a community ROM hack");
    }
    return 1;
}

void gevrModHackStoppedClear(void)
{
    char path[PATH_CAP];

    gevrModRunPath(path, sizeof(path), GEVR_HACK_STOPPED_FILE);
    remove(path);
}
