/* The texture-pack reader (port/src/ext_tex.c), compiled as written, on a pack folder
 * test_ext_tex.py makes: what lands in its tables, and what must not.
 *
 * Reports #53 and #54 (2026-12-04, two Android phones, 0.5.33 and 0.5.34): every
 * installed pack has the install's marker, .gevr-pack, in its folder. The reader took
 * it for a picture with the nine-letter extension "gevr-pack", copied five letters with
 * no end, and its strcpy ran on over the next picture's pointer with the folder's path;
 * the next texture-cache clear freed "rage/emu" and the game aborted at every start.
 * The rest of the class: a picture number past its table (general 8192, a font's
 * characters), a folder named f... that is no font, the seventeenth picture of a model
 * written past its sixteen, and a path asked of a model the pack does not have. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char s_save[1024];
static char s_path[2048];
static int s_warnings;

const char *fsFullPath(const char *relPath)
{
    if (relPath[0] == '$' && relPath[1] == 'S')
        snprintf(s_path, sizeof(s_path), "%s%s", s_save, relPath + 2);
    else
        snprintf(s_path, sizeof(s_path), "%s", relPath);
    return s_path;
}

#include "../src/ext_tex.c"

s32 fsCreateDir(const char *path) { (void)path; return 0; }
void sysLogPrintf(s32 level, const char *fmt, ...) { if (level == LOG_WARNING) s_warnings++; (void)fmt; }
void *sysMemAlloc(const u32 size) { return malloc(size); }
void *sysMemRealloc(void *ptr, const u32 newSize) { return realloc(ptr, newSize); }
void sysMemFree(void *ptr) { free(ptr); }
int gevrBeanIsEnabled(void) { return 0; }
/* one model the pack has a folder for (P...Z, file 5), the rest are no files of the ROM */
s32 romdataFileGetNumForName(const char *name) { return strcmp(name, "PtestZ") == 0 ? 5 : -1; }
const char *romdataFileGetName(s32 fileNum) { return fileNum == 5 ? "PtestZ" : "?"; }

static int s_fails;
#define CHECK(cond, what) do { if (cond) printf("  ok    %s\n", what); \
    else { printf("  FAIL  %s\n", what); s_fails++; } } while (0)

static int terminated(const struct ExtTexture *t) { return memchr(t->extension, '\0', sizeof(t->extension)) != NULL; }

int main(int argc, char **argv)
{
    if (argc < 2) return 2;
    snprintf(s_save, sizeof(s_save), "%s", argv[1]);
    snprintf(g_ActiveExtTexPack, sizeof(g_ActiveExtTexPack), "hd");
    extTexInit();

    int clean = 1, ended = 1;
    for (int i = 0; i < MAX_EXT_TEX; ++i) {
        if (extTextures[i].texdata) clean = 0;
        if (!terminated(&extTextures[i])) ended = 0;
    }
    for (int f = 0; f < NUM_FONTS; ++f)
        for (int c = 0; c < NCHARS; ++c)
            if (fontExtTextures[f][c].texdata || fontOutlineExtTextures[f][c].texdata) clean = 0;
    CHECK(clean, "no picture has a pointer before one is loaded (#53: the marker's path became one)");
    CHECK(ended, "every extension ends inside its five bytes");
    CHECK(!extTexExists(G_TEXTYPE_GENERAL, 0, 0), "the .gevr-pack marker, .nomedia and readme.txt are no pictures");
    CHECK(extTexExists(G_TEXTYPE_GENERAL, 0, 0x0a3b) && strcmp(extTextures[0x0a3b].extension, "png") == 0,
          "0a3b.png is general picture 0a3b");
    CHECK(extTexExists(G_TEXTYPE_GENERAL, 0, 0x0a3c) && strcmp(extTextures[0x0a3c].extension, "jpeg") == 0,
          "0A3C.jpeg is general picture 0a3c (upper case, a four-letter extension)");
    CHECK(!extTexExists(G_TEXTYPE_GENERAL, 0, 0x0a3d), "0a3d.webp2 (a five-letter extension) is left out");
    CHECK(!extTexExists(G_TEXTYPE_GENERAL, 0, MAX_EXT_TEX) && !extTexExists(G_TEXTYPE_GENERAL, 0, -1),
          "a general number past the table has no picture (2000.png is left out)");

    CHECK(extTexExists(G_TEXTYPE_FONT, FONT_HANDELGOTHICSM, 0x10), "the font's 10.png is character 10");
    CHECK(extTexExists(G_TEXTYPE_FONT, FONT_HANDELGOTHICSM | IDMASK_FONT_OUTLINE, 0x11), "its outlines/11.png too");
    CHECK(!extTexExists(G_TEXTYPE_FONT, FONT_HANDELGOTHICSM, 0xff) && !extTexExists(G_TEXTYPE_FONT, 7, 0x10),
          "a character past the font, or a font past the five, has no picture (ff.png is left out)");

    int all = 1;
    for (int i = 0; i < 40; ++i) {
        struct ExtTexture *t = lookupModelTex(5, i);
        if (!t || strcmp(t->extension, "png") != 0) all = 0;
    }
    CHECK(all, "all 40 of a model's pictures (past 16 and 32, where its list grows)");
    char path[FS_MAXPATH];
    CHECK(getTexPath(path, G_TEXTYPE_MODEL, 6, 0) == 1, "a model the pack has no folder for has no path");
    CHECK(getTexPath(path, G_TEXTYPE_MODEL, 5, 0x27) == 0 && strstr(path, "PtestZ/00027.png"),
          "the model's 00027.png has its path");
    CHECK(s_warnings >= 2, "the pictures left out are logged");

    /* what the crash did: the texture-cache clear (gfx_texture_cache_clear) frees each loaded picture */
    extTextures[0x0a3b].texdata = malloc(16);
    lookupModelTex(5, 39)->texdata = malloc(16);
    extTexFree();
    CHECK(!extTextures[0x0a3b].texdata && !lookupModelTex(5, 39)->texdata, "a clear frees the loaded pictures");
    extTexSetPack("hd");   /* the Mods page reloading the pack: the same tables again */
    CHECK(extTexExists(G_TEXTYPE_GENERAL, 0, 0x0a3b) && !extTexExists(G_TEXTYPE_GENERAL, 0, 0),
          "reloading the pack reads it the same way");
    extTexSetPack(NULL);   /* the Mods page's None: no pack, no model pictures left from the last */
    CHECK(!lookupModelTex(5, 0) && !extTexExists(G_TEXTYPE_GENERAL, 0, 0x0a3b), "choosing no pack leaves none of its pictures");
    extTexFree();

    printf("%s\n", s_fails ? "FAILED" : "all passed");
    return s_fails ? 1 : 0;
}
