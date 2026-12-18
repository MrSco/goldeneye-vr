#ifndef GEVR_ROMLAYOUT_H
#define GEVR_ROMLAYOUT_H

/*
 * Measured layouts for Goldfinger 64 1.0, Tomorrow Never Dies 64
 * Expanded 06-22, Wreck's Mirror Mode (August 2017) and GoldenEye with
 * Mario Characters V3.17. The GF64/TND64
 * numbers come from perfect-dark-dabs-mod's g_Layouts (port/src/geconvert.c),
 * MIT License, Copyright (c) 2022 Ryan Dwyer, measurements by Dab. Mirror
 * Mode was measured from Wreck's patch; see docs/mirror-mode.md, and Mario
 * Characters from its V3.17 patch; see docs/mario-characters.md. This header
 * does not pull that converter in.
 *
 * Retail ge.z64 stays where it is. The hacks live beside it
 * (goldfinger64.z64, tnd64.z64, mirror.z64, mario.z64). The launcher campaign picks which file
 * romdataInit binds.
 */

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GEVR_DATA_VRAM 0x80020d90u
#define GEVR_DATA_ROM  0x21990u
#define GEVR_FILES_AT  0x252c4u

#define GEVR_CAMPAIGN_GE   0
#define GEVR_CAMPAIGN_GF64 1
#define GEVR_CAMPAIGN_TND64 2
#define GEVR_CAMPAIGN_MIRROR 3
#define GEVR_CAMPAIGN_MARIO 4
#define GEVR_CAMPAIGN_COUNT 5

#define GEVR_ROM_GF_FILE  "goldfinger64.z64"
#define GEVR_ROM_TND_FILE "tnd64.z64"
#define GEVR_ROM_MIRROR_FILE "mirror.z64"
#define GEVR_ROM_MARIO_FILE "mario.z64"
/* Written when a chosen campaign did not load; the launcher shows it and deletes it. */
#define GEVR_CAMPAIGN_FAILED_FILE "gevr_campaign_failed.txt"

struct gevrRomPiece {
	uint32_t vram;
	uint32_t rom;
	uint32_t len;
};

struct gevrRomLayout {
	const char *name;
	const char *tag;
	const char *title;
	const char *code;
	uint8_t crc[8];
	uint32_t romsize;
	int variant; /* 0 = retail US manifest */
	uint32_t images;
	uint32_t imagesrom;
	uint32_t numimages;
	uint32_t imagestride;
	uint32_t imagemask;
	uint32_t chrs;
	uint32_t numchrs;
	struct gevrRomPiece pieces[3];
	/* fonts, sound, music, gunbarrel: the eight banks g_MenuRaw copies */
	uint32_t raw[8][2];
	uint8_t bond[9][2]; /* body, head by CUFF_TYPES */
	int16_t heldprops[32];
	uint32_t animdata;
	uint32_t globalimages;
	uint32_t globalbytes;
	uint8_t nummissions; /* 0 = GoldenEye's twenty */
	uint8_t aihooks;
	uint8_t creditsafter;
	uint8_t advancebelow;
	uint8_t watchtint;
	uint8_t maleheads;
	uint8_t nolaser;
	/* PitemZ_entries and object_explosion_details (14-byte rows), a row a prop */
	uint32_t props, numprops;
	uint32_t explosions;
	/* bodyChooseHead()'s pool lengths in the game code (eight bytes, the lists' addresses after); 0 = GoldenEye's */
	uint32_t headpools;
	/* headHat_array: where each head wears each of the six hats, from head hatfirst, hatcount heads */
	uint32_t hats, hatfirst, hatcount;
	/* the gun-barrel intro's Bond (title.c), immediates at 7F009088 */
	uint32_t titlebody, titlehead;
	/* US items whose special cases the hack patched out, and the item that behaves as they now do
	 * (GEVR_ITEM_AS in bondconstants.h); a 0 row ends the list */
	uint8_t itemas[4][2];
	/* bgDetermineVisibleRooms' and sub_GAME_7F0B8D78's level tests (7F0B8B50, 7F0B8D84):
	 * the levelentry index that skips portal culling from room 9 (Cradle) and the one
	 * that draws room 0x23 first (Dam); 37 matches no level */
	uint8_t bgcradle, bgdam;
	/* gunTickHandState's use-on-object items (7F066D4C): GoldenEye's bomb defuser and datathief */
	uint8_t gadgetuse[2];
	/*
	 * Code patches, as the US items the port plays a hack's guns as (same gun
	 * file): the autogun fire tick mask (objTick, 7F04935C), the two guns that
	 * shoot through bulletproof glass (chrpropAddBulletHit, 7F03BC34), the item
	 * that explodes on a timer beside the timed mine (chrobjWeaponTick,
	 * 7F043F18), the weapon case's first ammo (give_weapon_case_items,
	 * 7F066F10) and the gun whose butt is the unarmed melee (gunTickHandState
	 * 7F065B14, gunUpdateAndFire 7F060A0C; 153 matches no item)
	 */
	uint8_t autogunmask;
	uint8_t glasspen[2];
	uint8_t timedcase;
	uint8_t caseammo;
	uint8_t buttmelee;
	/* Goldfinger drives a tank record whose model is not PtankZ as a car (bondview2.c) */
	uint8_t cars;
	/* Solo sequence numbers: TND moves the Aztec/Egypt difficulty gates. */
	uint8_t bonusmissions[2];
	/*
	 * The rarewarelogo segment's ROM address, 0 for GoldenEye's: TND64 keeps
	 * GoldenEye's logo byte for byte, right after its global image table
	 * (user: it crashed after the logo spun, its display lists read from
	 * GoldenEye's address).
	 */
	uint32_t rarelogo;
	/*
	 * Tables Mario Characters moved inside its data segment; 0 keeps
	 * GoldenEye's address: animation_table_ptrs1[] and ptrs2[]
	 * (initanitable.c), boss.c's memallocstringtable, and random_tracks
	 * (0: right after the music table's end row, as GoldenEye has it).
	 */
	uint32_t animtable1, animtable2;
	uint32_t memstrings;
	uint32_t randomtracks;
	/*
	 * bodyChooseHead()'s random offset into a pool (7F0235F4): GoldenEye and
	 * Goldfinger add (seed >> 16) & 3, Mario Characters & 15 (0 means 3).
	 * headwomen: the offset applies to women too (Mario Characters drops
	 * Goldfinger's men-only test at 7F0235F8).
	 */
	uint8_t headmask;
	uint8_t headwomen;
	/*
	 * Carnivorous' Footsteps patch drives the campaign (gevr_footsteps.c):
	 * its scripts' memory pokes (AI 0x2B with the PRINT after it), its
	 * reworked AI commands and hooks. Mario Characters; TND64 carries the
	 * same patch but its port drops the pokes (aihooks).
	 */
	uint8_t footsteps;
	/*
	 * Its multiplayer characters (front.c mp_chr_setup, 12-byte rows: name,
	 * gender, portrait, body, head, eye height) and how many its character
	 * select offers (7F011D50's count). 0: GoldenEye's compiled table. A co-op
	 * teammate's body is the row its lobby character names.
	 */
	uint32_t mpchars;
	uint8_t mpcharcount;
};

struct gevrDataWindow {
	uint8_t *bytes;
	uint32_t len;
};

struct gevrRomFileRow {
	uint32_t index;
	uint32_t addr;
	uint32_t size;
	const char *name; /* points into the data window, or "" */
};

void gevrRomCampaignSet(int campaign);
int gevrRomCampaign(void);
/* The campaign this machine plays: the loaded one, or before the game loads the launcher's (gevr_romload.c). */
int gevrRomPlayCampaign(void);
/* The file that campaign's start would load (the loader's own name list, as fsFullPath finds it), "" when
 * there is none: what "installed" means everywhere (gevr_romload.c). */
const char *gevrCampaignRomFile(int campaign);
/* Online co-op: every campaign. Mario Characters' level-script pokes reach the teammates as the bytes the
 * host's scripts wrote (net_coop.c NET_MSG_COOP_POKES). Deathmatch, Horde and bots stay GoldenEye's: they use
 * its multiplayer maps and tables. */
static inline int gevrCampaignCoop(int campaign)
{
	return campaign >= GEVR_CAMPAIGN_GE && campaign < GEVR_CAMPAIGN_COUNT;
}
int gevrRomIsVariant(void);
/* GoldenEye's own models and pictures: retail, or Mirror Mode's (flipped,
 * gevr_mirror.h). Bean and HD packs need them; Goldfinger's and TND's are
 * their own under GoldenEye's names. */
static inline int gevrCampaignRetailArt(int campaign)
{
	return campaign == GEVR_CAMPAIGN_GE || campaign == GEVR_CAMPAIGN_MIRROR;
}
/* A "rom" mod pack's cartridge is the hack's art, whatever its base. */
const struct gevrRomLayout *gevrRomPackLayout(void);
static inline int gevrRomRetailArt(void)
{
	return gevrCampaignRetailArt(gevrRomCampaign()) && !gevrRomPackLayout();
}
/*
 * The hack's own animation_table_ptrs1[] and ptrs2[] (initanitable.c), read
 * from its data segment by gevrRomApplyVariant: where in its animation segment
 * each animation's record is. 0 when no hack is bound.
 */
int gevrRomAnimTables(const uint32_t **ptrs1, int *count1, const uint32_t **ptrs2, int *count2);
/*
 * The most records the binder reads from each; initanitable.c's tables have
 * room for all of them and an end marker. A script's id is 16 bits, so no cap
 * covers every id a cartridge could name: one past the table is logged when
 * bound, and gevrAnimTable1Has/2Has turn it away when a script plays it.
 * GoldenEye has 183 and 3; the most a hack is known to have is 210 (report 3abf6bed).
 */
#define GEVR_ANIM_TABLE1_CAP 1024
#define GEVR_ANIM_TABLE2_CAP 16
/*
 * g_GlobalAILists' rows (chraidata.c), its end row included: one for every
 * global AI list id a script can name (0 to 1024, isGlobalAIListID) and the
 * end row, so every list a hack's table declares has one (gevr_footsteps.c
 * bindGlobalLists). GoldenEye has 18; Tower Project adds 00fd in the retail
 * table's end row (report 4f291d40).
 */
#define GEVR_GLOBAL_AILISTS_ROWS 1026
/* 1 when GexGuns was on but a hack campaign turned it off for this run; it is still saved as on. */
extern int gevrGexCampaignOff;
/* The campaign's row, or the "rom" mod pack's layout this run plays (gevrRomUsePackLayout). */
const struct gevrRomLayout *gevrRomActiveLayout(void);
/* A built-in campaign's row, NULL outside GEVR_CAMPAIGN_GE..COUNT-1. */
const struct gevrRomLayout *gevrRomCampaignLayout(int campaign);
/*
 * A "rom" mod pack's layout (docs/rom-hack-converter.md): it stands in for
 * the campaign's row until gevrRomCampaignSet; NULL puts the row back. The
 * campaign stays the pack's base, so saves, ghosts and the lobby go by the
 * mod as every mod campaign's do.
 */
void gevrRomUsePackLayout(const struct gevrRomLayout *layout);
/* 1 when the cartridge's header (title, code, CRC) and size are the layout's. */
int gevrRomLayoutHeaderOk(const struct gevrRomLayout *layout, const uint8_t *header, uint32_t size);

/* Title, code, size and the eight CRC bytes. NULL when nothing matches. */
const struct gevrRomLayout *gevrRomLayoutMatchHeader(const uint8_t *header, uint32_t size);

/* Inflated data segment, then the layout's Expansion Pak pieces. */
int gevrRomDataMount(struct gevrDataWindow *win,
		const uint8_t *inflated, uint32_t inflatedLen,
		const uint8_t *rom, uint32_t romLen,
		const struct gevrRomLayout *layout);
void gevrRomDataFree(struct gevrDataWindow *win);
const uint8_t *gevrRomDataBytes(const struct gevrDataWindow *win, uint32_t vram, uint32_t need);

/* File table at 0x252c4. Returns the number of files (rows minus the two sentinels). */
int gevrRomParseFiles(const uint8_t *data, uint32_t dataLen,
		struct gevrRomFileRow *out, int maxOut);

/* Top byte is hit sound / hit texture. Size is the word under the layout mask. */
void gevrRomDecodeImage(uint32_t word, uint32_t stride, uint32_t mask,
		uint32_t *hitSound, uint32_t *hitTexture, uint32_t *size);

/*
 * The cartridge's memory as a Footsteps campaign's scripts see it: its data
 * segment and Expansion Pak pieces, writable (NULL outside them or with no
 * hack bound). After writing, gevrRomWindowChanged reads the tables the
 * binder copied out of the range again.
 */
uint8_t *gevrRomWindowBytes(uint32_t vram, uint32_t need);
void gevrRomWindowChanged(uint32_t vram, uint32_t len);
int gevrRomFootsteps(void);
/* the cartridge runs the watch clock backwards (Mirror Mode; gevr_romcampaign.c) */
int gevrRomWatchReversed(void);
/* An AI list's bytes through its end command, by GoldenEye's command lengths; 0 if it does not end within max */
uint32_t gevrRomAiListLength(const uint8_t *code, uint32_t max);
uint32_t gevrRomAiCommandLength(const uint8_t *code, uint32_t max, uint32_t at);
/* bheadUpdatePos's (1 - 0.93) factor, the hack's own; -1 is GoldenEye's (bondhead.c) */
extern float g_GevrHeadPosOut;

/* Put the hack's file table back in file_resource_table (obInit rebinds it). */
int gevrRomRebindVariantFiles(void);

/* names[item] is the hack's gun file. Held props land on the US item that file is. */
void gevrRomClearItemMap(void);
void gevrRomBuildItemMap(const char *const *names, int count);
int gevrRomItemHost(int item);
int gevrRomHeldProp(int usItem); /* -2 = no override, -1 = nothing in the hand */

int gevrRomMissionLimit(void);
int gevrRomFinalMission(void);
int gevrRomBonusMission(int which);
int gevrRomAdvanceLimit(void);
int gevrRomCreditsAfter(void);
int gevrRomAdvanceBelow(void);
int gevrRomAiHooks(void);
int gevrRomBondOutfit(int cuff, int *body, int *head);
/* A hack's own random-head pools (Goldfinger): level init, and the head for a record's -1 or -2.
 * Both return 0 / -1 where the campaign has none, and GoldenEye's code runs. */
int gevrRomHeadPoolsLevelInit(void);
/* The cartridge's text bank for a stage (language.c's switch, decoded): -1 none, -2 GoldenEye's switch applies. */
int gevrRomLangBank(int stage);
/* The hack's own memory split for a stage (boss.c memallocstringtable), or NULL. */
const char *gevrRomStageMemString(int stage, int multi);
/* 1 or 0 when the hack flags its lamps in the image table; -1: GoldenEye's own list applies. */
int gevrRomImageIsLamp(int image);
int gevrRomChooseHead(int male, int head);
/* The hack's hat fits (struct headHat [count][6]) and the first head they cover; NULL for GoldenEye's. */
struct headHat *gevrRomHeadHats(int *first, int *count);
/* The intro's body and head in a hack campaign's character table; unchanged for GoldenEye. */
void gevrRomTitleBond(int *body, int *head);
/* Goldfinger's validated attract-cast records, including the end row.
 * NULL for campaigns that retain the retail cast. */
struct intro_char;
const struct intro_char *gevrRomCastTable(void);
/* The item whose behaviour applies in this campaign (bondconstants.h GEVR_ITEM_AS). */
int gevrItemAs(int item);
/* The campaign's own level special cases and gadget-use items (GoldenEye's for GoldenEye). */
int gevrRomBgCradle(void);
int gevrRomBgDam(void);
int gevrRomGadgetUse(int which);
int gevrRomAutogunMask(void);
int gevrRomGlassPen(int which);
int gevrRomTimedCase(void);
int gevrRomCaseAmmo(void);
int gevrRomButtMelee(void);
int gevrRomCars(void);

/* Sum of the image-row sizes, the span of the images bank. 0 when the table does not fit. */
uint32_t gevrRomImageBankBytes(const uint8_t *data, uint32_t dataLen,
		const struct gevrRomLayout *layout);
void gevrRomSetImageBankBytes(uint32_t bytes);
uint32_t gevrRomGetImageBankBytes(void);

/*
 * Walk one AI list. When dropHooks is set, TRYFindCover labels 0xfb-0xfe and
 * the PRINT after them are removed. TRYGiveMeItem's item byte is rewritten to
 * the US host. Returns the live length; dropped bytes are cleared.
 */
uint32_t gevrRomAiPrepare(uint8_t *code, uint32_t len, int dropHooks);

/*
 * A level's setup file as the cartridge has it (big-endian), and where each
 * of its object records starts: start[i] is record i's file offset, start[count]
 * the end of the last. The objects begin at start[0] (the header's fourth word).
 */
struct gevrRomSetupRecords {
	const uint8_t *file;
	uint32_t size;
	const uint32_t *start;
	uint32_t count;
};

/*
 * gevrRomAiPrepare with the level's setup. When dropHooks is set, the hooks
 * that are the game's own (DAB geconvert.c tndHookConvert) stay for
 * gevr_footsteps.c to run, and the rest go: Tomorrow Never Dies 64's check of
 * Bond's right hand (Party's bouncer lets him in only with nothing drawn,
 * #400), its take of an item from Bond (2B FC), its check of a setup record's
 * header (decided here: GotoNext or nothing) and its move of a record's
 * runtime_pos (Bazaar's jet, Parkhaus's BMW; the offset becomes the record's
 * index << 8 | its field). recs may be NULL: no record hook stays.
 */
uint32_t gevrRomAiPrepareSetup(uint8_t *code, uint32_t len, int dropHooks,
		const struct gevrRomSetupRecords *recs);

/* Bind a matched hack: data window, files, images, characters, mission folder. */
int gevrRomApplyVariant(const uint8_t *rom, uint32_t romLen);

#ifdef __cplusplus
}
#endif

#endif
