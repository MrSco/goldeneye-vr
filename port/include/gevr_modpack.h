/*
 * Mod packs (docs/mod-system.md): the manifest, install from a zip, the
 * installed list, and the mod campaign this run plays. One C module for
 * every build (the headset, PC, Apple, Android phones, the dedicated
 * server); the launchers' file pickers only hand it a zip.
 *
 * An installed mod is $S/texture-packs/mods/<id>/ holding mod.json,
 * files.sha256 and the files it lists. A mod campaign is a base cartridge
 * (VrCampaign) plus the mod's id (VrCampaignMod, ini CampaignMod=).
 */
#ifndef GEVR_MODPACK_H
#define GEVR_MODPACK_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GEVR_MOD_FORMAT 1
#define GEVR_MOD_API_MIN 1   /* the API versions this build runs */
#define GEVR_MOD_API_MAX 1
#define GEVR_MOD_ID_MAX 32
#define GEVR_MOD_TITLE_MAX 48
#define GEVR_MOD_VERSION_MAX 24
#define GEVR_MOD_SITE_MAX 200

/* Install limits (docs/mod-system.md, Installing). */
#define GEVR_MOD_MAX_FILES 10000
#define GEVR_MOD_MAX_FILE_BYTES (256LL << 20)
#define GEVR_MOD_MAX_TOTAL_BYTES (2LL << 30)
#define GEVR_MOD_MAX_MANIFEST_BYTES (64 << 10)
#define GEVR_MOD_MAX_LIST_BYTES (2 << 20)

enum { GEVR_MOD_CAMPAIGN = 1, GEVR_MOD_OVERLAY = 2, GEVR_MOD_ROM = 3 };
/* What the CAMPAIGN row lists: a campaign mod, or a ROM hack pack ("rom": its
 * cartridge is the player's GoldenEye with the pack's patch, docs/rom-hack-converter.md) */
static inline int gevrModKindCampaign(int kind)
{
    return kind == GEVR_MOD_CAMPAIGN || kind == GEVR_MOD_ROM;
}
enum { GEVR_MOD_MODE_COOP = 1, GEVR_MOD_MODE_DEATHMATCH = 2, GEVR_MOD_MODE_HORDE = 4 };
/* How a session plays (manifest "playModes"; docs/mod-system.md, Play modes) */
enum { GEVR_MOD_PLAY_VR = 1, GEVR_MOD_PLAY_FLAT = 2, GEVR_MOD_PLAY_ALL = 3 };

typedef struct gevrModManifest {
    int format;
    int api;
    int kind;          /* GEVR_MOD_CAMPAIGN / GEVR_MOD_OVERLAY / GEVR_MOD_ROM */
    int base;          /* GEVR_CAMPAIGN_* */
    int coop;
    int affectsPlay;
    unsigned modes;    /* GEVR_MOD_MODE_* */
    unsigned playModes; /* GEVR_MOD_PLAY_*: where it runs; GEVR_MOD_PLAY_ALL when the manifest says nothing */
    char id[GEVR_MOD_ID_MAX + 1];
    char title[GEVR_MOD_TITLE_MAX + 1];
    char by[GEVR_MOD_TITLE_MAX + 1];
    char version[GEVR_MOD_VERSION_MAX + 1];
    char site[GEVR_MOD_SITE_MAX + 1];
} gevrModManifest;

typedef struct gevrModInfo {
    gevrModManifest m;
    uint8_t content[32];   /* the content ID: SHA-256 of files.sha256 */
} gevrModInfo;

/* Each returns 0, or -1 with a sentence in why (-2: cancelled). */
int gevrModParseManifest(const char *json, size_t len, gevrModManifest *out, char *why, size_t whyLen);
/* Checks everything before anything is in place; a failure leaves the
 * installed mods as they were. progress(percent, ud) returning 0 cancels. */
int gevrModInstallZip(const char *zipPath, gevrModInfo *out, int (*progress)(int percent, void *ud), void *ud,
                      char *why, size_t whyLen);
/* The same from an open file (a picker's: Windows' wide path, Android's
 * descriptor); it must be seekable. The caller closes it. */
void gevrRomLocalTitle(gevrModInfo *info, const char *label);
int gevrRomInstallMemory(const void *data, size_t len, gevrModInfo *out, char *why, size_t whyLen);
int gevrModInstallZipFile(FILE *f, gevrModInfo *out, int (*progress)(int percent, void *ud), void *ud,
                          char *why, size_t whyLen);
int gevrModLoad(const char *id, gevrModInfo *out, char *why, size_t whyLen);
int gevrModRemove(const char *id, char *why, size_t whyLen);
/* The installed mods' ids (folder names), sorted; returns how many (at most max). */
int gevrModList(char (*ids)[GEVR_MOD_ID_MAX + 1], int max);
int gevrModIdValid(const char *id);
/* "ge", "gf", "tnd", "mirror", "mario" -> GEVR_CAMPAIGN_*, or -1 */
int gevrModBaseCampaign(const char *base);
/* How this session plays: GEVR_MOD_PLAY_VR in stereo VR (a headset's or PC
 * VR's Play mode), GEVR_MOD_PLAY_FLAT on a screen (a flat build, or a
 * headset's flat screen); 0 with no player of its own (the dedicated server).
 * The same split as net_core.c's input class (NET_INPUT_VR or not). */
unsigned gevrModSessionPlayMode(void);
/* The play modes this build can switch to (a headset: both; a flat build: flat). */
static inline unsigned gevrModBuildPlayModes(void)
{
#if defined(GEVR_HEADLESS) || (defined(ANDROID) && !defined(GEVR_MOBILE)) || defined(GEVR_PCVR)
    return GEVR_MOD_PLAY_ALL;
#else
    return GEVR_MOD_PLAY_FLAT;
#endif
}
/* NULL when a mod of playModes (a manifest's; 0 reads as both) runs in mode
 * (0: no player, anything runs), else why not: "This mod is for VR" or
 * "This mod is for flat screen". Inline, so the launcher and net_core.c share
 * it without the installer. */
static inline const char *gevrModPlayModeRefusal(unsigned playModes, unsigned mode)
{
    const unsigned modes = playModes ? playModes : GEVR_MOD_PLAY_ALL;

    if (!mode || (modes & mode)) {
        return NULL;
    }
    return (modes & GEVR_MOD_PLAY_VR) ? "This mod is for VR" : "This mod is for flat screen";
}
/* $S/texture-packs/mods, resolved at boot (gevrModBoot) */
const char *gevrModsRoot(void);

/* The launcher, on its own thread before it lists, installs or removes:
 * resolves the mods folder (fsFullPath isn't thread-safe) and tidies a
 * crash's leftovers. gevrModBoot does it too. */
void gevrModStartup(void);
/* romdataInit (gevr_romload.c), first: tidies the mods folder and, when
 * VrCampaignMod names a campaign mod, checks it and sets VrCampaign to its
 * cartridge. A mod that can't run, or not in this session's play mode, is
 * off for this run, with the launcher's note (GEVR_CAMPAIGN_FAILED_FILE). */
void gevrModBoot(void);
/* romdataInit, when the cartridge did not load: the mod is off too. */
void gevrModBaseFailed(const char *campaignName);
/* The mod campaign this machine plays, for the lobby's content check and
 * presence: this run's, or before the game starts the launcher's choice
 * (VrCampaignMod), as gevrRomPlayCampaign does for the cartridge. NULL: none,
 * or one that can't be read. */
const gevrModInfo *gevrModPlay(void);
/* The mod campaign this run plays, or NULL. */
const gevrModInfo *gevrModActive(void);

/* ---- "rom" packs (docs/rom-hack-converter.md) ---- */

#define GEVR_MOD_ROM_MAX_BYTES (64u << 20)   /* the biggest N64 cartridge; a patch is no bigger */

/* What rom/layout.json says beside the layout: the strings it points at and the checks. */
typedef struct gevrModRomFacts {
    char name[GEVR_MOD_TITLE_MAX + 1];
    char title[21];      /* the header's name (0x20) */
    char code[5];        /* the header's game code (0x3b) */
    char patch[64];      /* the patch file, in rom/ */
    uint8_t source[32];  /* SHA-256 of the GoldenEye the patch applies to */
    uint8_t target[32];  /* SHA-256 of the cartridge it builds */
} gevrModRomFacts;

struct gevrRomLayout;
/* rom/layout.json: GoldenEye's row with the fields it names, checked to fit the
 * cartridge; out's strings point into facts. 0, or -1 with a sentence. */
int gevrModParseRomLayout(const char *json, size_t len, struct gevrRomLayout *out, gevrModRomFacts *facts,
                          char *why, size_t whyLen);
/* The "rom" pack this run plays: its layout (gevrModBoot read it), or NULL. */
const struct gevrRomLayout *gevrModRomLayout(void);
/* Its cartridge (romdataInit): the pack's patch on base (the player's
 * GoldenEye, z64 order), both checked against the pack's SHA-256s.
 * malloc'd; NULL with a sentence. */
uint8_t *gevrModRomBuild(const uint8_t *base, uint32_t baseLen, uint32_t *outLen, char *why, size_t whyLen);
/* romdataInit, when the cartridge didn't build or bind: the pack is off for
 * this run, and the launcher says why (GEVR_CAMPAIGN_FAILED_FILE). */
void gevrModRomFailed(const char *why);

/* ---- community ROM hacks: no crash reports, and out at unsupported data ----
 *
 * An imported community ROM hack is a "rom" pack (GEVR_MOD_ROM): a local
 * import (id rom-<hash>, by "Local import") or a published pack ZIP. The
 * built-in campaigns (GoldenEye, Goldfinger 64, TND64, Mirror Mode, Mario
 * Characters, and the art sets: Bean, GoldenEye X, the Community Edition) are
 * no pack and are supported as before (owner, 2026-12-18: "we support the
 * hacks we support").
 *
 * GEVR_HACK_RUN_FILE: written when such a run starts (gevrModBoot), so the
 * next start's crash reporter (port/pc/pc_reports.cpp, LogReporter.java)
 * judges the dead run by its own record: "<pid> <ms since 1970>", then
 * name=, id=, hash= (the cartridge's SHA-256), source= lines.
 *
 * GEVR_HACK_STOPPED_FILE: a hack run that stopped. Written by the game when
 * a "hack data: " line (a fallback for data the port can't play) ends the
 * session (reason=data, or reason=host when the party's host ended it), or
 * by the crash reporter for a crash (reason=crash). The next start puts the
 * campaign back to GoldenEye if it still names that hack, and shows why
 * (vr_menus.cpp gevrHackStoppedAtBoot). Both live in the log's folder
 * (gevrModRunPath). */
#define GEVR_HACK_RUN_FILE "gevr_run_hack.txt"
#define GEVR_HACK_STOPPED_FILE "gevr_hack_stopped.txt"
#define GEVR_HACK_DATA_PREFIX "hack data: "
typedef struct gevrHackRun {
    char name[GEVR_MOD_TITLE_MAX + 1];
    char id[GEVR_MOD_ID_MAX + 1];
    char hash[65];                  /* the cartridge's SHA-256, hex */
    char source[GEVR_MOD_SITE_MAX + 128];
    char reason[16];                /* GEVR_HACK_STOPPED_FILE's: "data", "host" or "crash" */
    char line[256];                 /* ... and the "hack data: " line, if one */
} gevrHackRun;
/* A file beside the game's log: the folder the crash reporters read. */
void gevrModRunPath(char *out, size_t n, const char *name);
/* 1 with out filled when this run plays an imported community ROM hack. */
int gevrModHackRun(gevrHackRun *out);
/* Every log line (system.c sysLogPrintf): a hack run's first "hack data: "
 * line asks for the session to end (gevrModHackStop). */
void gevrModLogLine(const char *msg);
/* The host ended the party's session for its hack's data (net_core.c). */
void gevrModHackStopRemote(void);
/* 0 none; 1 this game's "hack data: " line; 2 the host's. Asked once per run:
 * a second line, or one during the exit, changes nothing. */
int gevrModHackStop(void);
/* GEVR_HACK_STOPPED_FILE for this run's hack (reason "data" or "host"); 0, or -1. */
int gevrModHackStopWrite(void);
/* GEVR_HACK_STOPPED_FILE read back: 1 with out filled, 0 none. */
int gevrModHackStoppedRead(gevrHackRun *out);
void gevrModHackStoppedClear(void);

#ifdef __cplusplus
}
#endif

#endif
