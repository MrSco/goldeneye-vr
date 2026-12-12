/*
 * The mod packs' production code (port/src/gevr_modpack.c, gevr_sha256.c,
 * miniz) behind a small command line, so test_modpack.py can build zips
 * with Python's zipfile and check each rule. The save path
 * (libultra.c osEepromSetPath) and the ghost tag (gevr_ghost.c
 * ghostCampaignTag) are pasted in by the test at SAVE and GHOST_TAG.
 *
 * Run from the test's folder: $S is ./save, so mods land in
 * ./save/texture-packs/mods.
 */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fs.h"
#include "gevr_modpack.h"
#include "gevr_romlayout.h"
#include "gevr_sha256.h"

int VrCampaign;
char VrCampaignMod[GEVR_MOD_ID_MAX + 1];
/* built as PC VR (GEVR_PCVR), so the session's play mode follows Play mode:
 * 1 stereo VR (its default), 0 the flat screen */
int VrPlayMode = 1;

const char *fsFullPath(const char *relPath)
{
    static char buf[FS_MAXPATH + 1];

    if (relPath[0] == '$' && relPath[1] == 'S') {
        snprintf(buf, sizeof(buf), "save%s", relPath + 2);
        return buf;
    }
    return relPath;
}

FILE *fsFileOpenWrite(const char *name)
{
    return fopen(fsFullPath(name), "wb");
}

s32 fsPathIsAbsolute(const char *path)
{
    return path[0] == '/';
}

s32 fsPathIsCwdRelative(const char *path)
{
    return path[0] == '.';
}

void sysLogPrintf(s32 level, const char *fmt, ...)
{
    va_list ap;

    (void)level;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
}

static const char *sysArgGetString(const char *name)
{
    (void)name;
    return NULL;
}

int gevrRomIsVariant(void)
{
    return VrCampaign != GEVR_CAMPAIGN_GE;
}

const struct gevrRomLayout *gevrRomActiveLayout(void)
{
    static const char *const tags[] = { "ge", "gf64", "tnd64", "mirror", "mario" };
    static struct gevrRomLayout layout;

    layout.tag = tags[VrCampaign];
    return &layout;
}

/* GoldenEye's row as "rom" packs start from it (gevr_romlayout.c g_Layouts[0], the fields they're checked by) */
const struct gevrRomLayout *gevrRomCampaignLayout(int campaign)
{
    static struct gevrRomLayout ge;

    if (campaign != GEVR_CAMPAIGN_GE) {
        return NULL;
    }
    ge.name = "GoldenEye 007 (US)";
    ge.tag = "ge";
    ge.title = "GOLDENEYE";
    ge.code = "NGEE";
    ge.romsize = 0xc00000;
    ge.images = 0x80049300;
    ge.imagesrom = 0x8f7df0;
    ge.numimages = 2698;
    ge.imagestride = 8;
    ge.imagemask = 0xffffff;
    ge.chrs = 0x8003de10;
    ge.numchrs = 80;
    ge.props = 0x8003a228;
    ge.numprops = 340;
    ge.raw[2][0] = 0x3b4450;
    ge.raw[2][1] = 0x43a0;
    return &ge;
}

#define EEPROM_PATH "$S/eeprom.bin"
static char eepromPath[FS_MAXPATH];
/* SAVE */
/* GHOST_TAG */

static int cancelAt = 101;

static int progress(int percent, void *ud)
{
    (void)ud;
    return percent < cancelAt;
}

static void hex(const uint8_t sum[32], char out[65])
{
    gevrSha256Hex(sum, out);
}

static char *slurp(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    char *data;
    long n;

    if (!f) {
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    data = (char *)malloc((size_t)n + 1);
    if (fread(data, 1, (size_t)n, f) != (size_t)n) {
        n = 0;
    }
    fclose(f);
    *len = (size_t)n;
    return data;
}

static void printInfo(const gevrModInfo *info)
{
    char sum[65];

    hex(info->content, sum);
    printf("OK %s %s %s\n", info->m.id, info->m.version, sum);
}

static void printNote(void)
{
    size_t len;
    char *text = slurp(GEVR_CAMPAIGN_FAILED_FILE, &len);

    if (text) {
        printf("note=%.*s\n", (int)len, text);
        free(text);
        remove(GEVR_CAMPAIGN_FAILED_FILE);
    } else {
        printf("note=\n");
    }
}

static void printRun(void)
{
    const gevrModInfo *mod = gevrModActive();

    osEepromSetPath();
    printf("campaign=%d active=%s setting=%s\n", VrCampaign, mod ? mod->m.id : "-", VrCampaignMod[0] ? VrCampaignMod : "-");
    printf("save=%s\n", eepromPath);
    printf("tag=%s ge-tag=%s\n", ghostCampaignTag(VrCampaign), ghostCampaignTag(GEVR_CAMPAIGN_GE));
}

int main(int argc, char **argv)
{
    char why[300] = "";
    const char *cmd = argc > 1 ? argv[1] : "";

    if (!strcmp(cmd, "sha") && argc > 2) {
        /* fed in uneven pieces, so every block boundary is crossed */
        static const size_t pieces[] = { 1, 3, 63, 64, 65, 127, 1000 };
        size_t len, at = 0, i = 0;
        char *data = slurp(argv[2], &len);
        gevrSha256 s;
        uint8_t sum[32];
        char out[65];

        gevrSha256Init(&s);
        while (at < len) {
            size_t n = pieces[i++ % 7];

            if (n > len - at) n = len - at;
            gevrSha256Update(&s, data + at, n);
            at += n;
        }
        gevrSha256Final(&s, sum);
        hex(sum, out);
        printf("%s\n", out);
        free(data);
        return 0;
    }
    if (!strcmp(cmd, "manifest") && argc > 2) {
        size_t len;
        char *text = slurp(argv[2], &len);
        gevrModManifest m;

        if (gevrModParseManifest(text, len, &m, why, sizeof(why)) != 0) {
            printf("FAIL %s\n", why);
        } else {
            printf("OK id=%s title=%s by=%s version=%s api=%d kind=%d base=%d coop=%d affects=%d modes=%u play=%u site=%s\n",
                   m.id, m.title, m.by, m.version, m.api, m.kind, m.base, m.coop, m.affectsPlay, m.modes, m.playModes, m.site);
            /* what each session is told: VR, flat, and no player (the dedicated server) */
            printf("vr=%s\nflat=%s\nserver=%s\n", gevrModPlayModeRefusal(m.playModes, GEVR_MOD_PLAY_VR) ? gevrModPlayModeRefusal(m.playModes, GEVR_MOD_PLAY_VR) : "-",
                   gevrModPlayModeRefusal(m.playModes, GEVR_MOD_PLAY_FLAT) ? gevrModPlayModeRefusal(m.playModes, GEVR_MOD_PLAY_FLAT) : "-",
                   gevrModPlayModeRefusal(m.playModes, 0) ? "refused" : "-");
        }
        free(text);
        return 0;
    }
    if (!strcmp(cmd, "romlayout") && argc > 2) {
        /* romlayout <layout.json>: a "rom" pack's layout as the game reads it */
        size_t len;
        char *text = slurp(argv[2], &len);
        struct gevrRomLayout L;
        gevrModRomFacts facts;

        if (gevrModParseRomLayout(text, len, &L, &facts, why, sizeof(why)) != 0) {
            printf("FAIL %s\n", why);
        } else {
            printf("OK name=%s tag=%s variant=%d patch=%s title=%s code=%s crc=%02x%02x romsize=%x imagesrom=%x "
                   "numimages=%u stride=%u mask=%x raw2=%x/%x raw3=%x/%x chrs=%x/%u piece0=%x/%x/%x mpcharcount=%u\n",
                   L.name, L.tag, L.variant, facts.patch, L.title, L.code, L.crc[0], L.crc[7], L.romsize, L.imagesrom,
                   L.numimages, L.imagestride, L.imagemask, L.raw[2][0], L.raw[2][1], L.raw[3][0], L.raw[3][1],
                   L.chrs, L.numchrs, L.pieces[0].vram, L.pieces[0].rom, L.pieces[0].len, L.mpcharcount);
            /* the list fields, element by element at their widths */
            printf("bond8=%u/%u held=%d/%d/%d itemas=%u/%u/%u/%u gadget=%u/%u caseammo=%u headpools=%x footsteps=%u\n",
                   L.bond[8][0], L.bond[8][1], L.heldprops[0], L.heldprops[2], L.heldprops[31], L.itemas[0][0],
                   L.itemas[0][1], L.itemas[1][0], L.itemas[1][1], L.gadgetuse[0], L.gadgetuse[1], L.caseammo,
                   L.headpools, L.footsteps);
        }
        free(text);
        return 0;
    }
    if (!strcmp(cmd, "rombuild") && argc > 3) {
        /* rombuild <CampaignMod> <base> [fail]: gevrModBoot, then the cartridge romdataInit builds */
        size_t len;
        char *base = slurp(argv[3], &len);
        uint32_t outLen = 0;
        uint8_t *out;

        strncpy(VrCampaignMod, argv[2], GEVR_MOD_ID_MAX);
        VrCampaignMod[GEVR_MOD_ID_MAX] = '\0';
        VrCampaign = GEVR_CAMPAIGN_GE;
        gevrModBoot();
        printf("layout=%s\n", gevrModRomLayout() ? gevrModRomLayout()->name : "-");
        out = gevrModRomBuild((const uint8_t *)base, (uint32_t)len, &outLen, why, sizeof(why));
        if (out) {
            gevrSha256 s;
            uint8_t sum[32];
            char text[65];

            gevrSha256Init(&s);
            gevrSha256Update(&s, out, outLen);
            gevrSha256Final(&s, sum);
            hex(sum, text);
            printf("built %u %s\n", outLen, text);
            free(out);
        } else {
            printf("FAIL %s\n", why);
        }
        if (argc > 4) {
            gevrModRomFailed(argv[4]);   /* romdataInit's: the cartridge didn't bind */
        }
        free(base);
        printRun();
        printNote();
        return 0;
    }
    if (!strcmp(cmd, "install") && argc > 2) {
        gevrModInfo info;
        int rc;

        cancelAt = argc > 3 ? atoi(argv[3]) : 101;
        rc = gevrModInstallZip(argv[2], &info, progress, NULL, why, sizeof(why));
        if (rc == 0) printInfo(&info);
        else printf("%s %s\n", rc == -2 ? "CANCELLED" : "FAIL", why);
        return 0;
    }
    if (!strcmp(cmd, "load") && argc > 2) {
        gevrModInfo info;

        if (gevrModLoad(argv[2], &info, why, sizeof(why)) == 0) printInfo(&info);
        else printf("FAIL %s\n", why);
        return 0;
    }
    if (!strcmp(cmd, "remove") && argc > 2) {
        if (gevrModRemove(argv[2], why, sizeof(why)) == 0) printf("OK\n");
        else printf("FAIL %s\n", why);
        return 0;
    }
    if (!strcmp(cmd, "list")) {
        char ids[16][GEVR_MOD_ID_MAX + 1];
        const int n = gevrModList(ids, 16);
        int i;

        for (i = 0; i < n; i++) printf("%s%s", i ? " " : "", ids[i]);
        printf("\n");
        return 0;
    }
    if (!strcmp(cmd, "play") && argc > 2) {
        /* play <CampaignMod> [zip]: the launcher's choice before the game starts
         * (the lobby's content check), and again after an update installed in
         * this process, within the same second */
        gevrModInfo info;
        const gevrModInfo *mod;
        char sum[65];

        strncpy(VrCampaignMod, argv[2], GEVR_MOD_ID_MAX);
        VrCampaignMod[GEVR_MOD_ID_MAX] = '\0';
        mod = gevrModPlay();
        if (mod) hex(mod->content, sum);
        printf("play=%s %s %s\n", mod ? mod->m.id : "-", mod ? mod->m.version : "-", mod ? sum : "-");
        if (argc > 3) {
            if (gevrModInstallZip(argv[3], &info, NULL, NULL, why, sizeof(why)) != 0) printf("FAIL %s\n", why);
            mod = gevrModPlay();
            if (mod) hex(mod->content, sum);
            printf("play=%s %s %s\n", mod ? mod->m.id : "-", mod ? mod->m.version : "-", mod ? sum : "-");
        }
        return 0;
    }
    if (!strcmp(cmd, "session")) {
        /* session: this build's play mode at each Play mode, and what it can switch to */
        VrPlayMode = 1;
        printf("stereo=%u ", gevrModSessionPlayMode());
        VrPlayMode = 0;
        printf("screen=%u build=%u\n", gevrModSessionPlayMode(), gevrModBuildPlayModes());
        VrPlayMode = 1;
        return 0;
    }
    if (!strcmp(cmd, "boot") && argc > 3) {
        /* boot <CampaignMod or -> <Campaign> [basefail]; PLAY_MODE=flat in the
         * environment plays on the flat screen (Play mode 0) */
        const char *mode = getenv("PLAY_MODE");
        VrPlayMode = mode && !strcmp(mode, "flat") ? 0 : 1;
        strncpy(VrCampaignMod, strcmp(argv[2], "-") ? argv[2] : "", GEVR_MOD_ID_MAX);
        VrCampaignMod[GEVR_MOD_ID_MAX] = '\0';
        VrCampaign = atoi(argv[3]);
        gevrModBoot();
        if (argc > 4) {
            gevrModBaseFailed(argv[4]);
            VrCampaign = GEVR_CAMPAIGN_GE;   /* romdataInit's fallback */
        }
        printRun();
        printNote();
        return 0;
    }
    fprintf(stderr, "usage: sha|manifest|install|load|remove|list|boot\n");
    return 2;
}
