/*
 * Bind a supported hack cartridge into the engine
 * tables. Retail US keeps the generated manifest; this runs only after
 * gevrRomLayoutMatchHeader has accepted the file.
 */

#include "gevr_romlayout.h"
#include "gevr_romcheck.h"

#include <stdlib.h>
#include <string.h>

#include "ob.h"
#include "image.h"
#include "chrobjdata.h"
#include "front.h"
#include "gun.h"
#include "propobj.h"
#include "bg.h"
#include "bgfog.h"
#include "system.h"

extern fileentry file_resource_table[];
extern resource_lookup_data_entry resource_lookup_data_array[];
extern s32 file_entry_max;
extern const s32 gevrFileSlots;   /* ob.c: the rows its lookup arrays hold (OBJ_INDEX_MAX) */
extern u8 *g_RomFile;
extern GunModelFileRecord gitem_structs[];

#define GEVR_ITEMS_AT  0x12b94u
#define GEVR_ITEM_ROW  56u
#define GEVR_FOLDER_AT 0x8002abe4u
#define GEVR_FOLDER_ROW 28u
#define GEVR_FOLDER_CAP 48

/*
 * animation_table_ptrs1[] and ptrs2[] (initanitable.c) in the data segment:
 * an animation's record as its offset in the animation segment, a guard's then
 * an aircraft's. A hack that rebuilt the segment moved them (DAB geconvert.c
 * animRecord(): TND64 moved every record but the first, by 4 to 0x528 bytes).
 */
#define GEVR_ANIM_TABLE1_AT  0x80029d6cu
#define GEVR_ANIM_TABLE2_AT  0x8002a04cu

#define GEVR_CAST_AT 0x8002b600u
#define GEVR_CAST_CAP 128
static struct intro_char g_Cast[GEVR_CAST_CAP];
static int g_CastCount;

static struct gevrDataWindow g_Window;
static uint32_t g_AnimTable1[GEVR_ANIM_TABLE1_CAP], g_AnimTable2[GEVR_ANIM_TABLE2_CAP];
static int g_AnimCount1, g_AnimCount2;
static char g_FolderLabel[GEVR_FOLDER_CAP][8];
static char g_FolderBrief[GEVR_FOLDER_CAP][24];

static uint32_t be32at(const uint8_t *p)
{
	return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

static uint16_t be16at(const uint8_t *p)
{
	return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

static float bef32(const uint8_t *p)
{
	uint32_t bits = be32at(p);
	float f;

	memcpy(&f, &bits, 4);
	return f;
}

static const uint8_t *atVram(uint32_t vram, uint32_t need)
{
	return gevrRomDataBytes(&g_Window, vram, need);
}

/*
 * N64 intro_char rows are 20 bytes, independent of host enum layout.
 * Goldfinger and Footsteps hacks recast the intro, and a ROM hack pack reads
 * its own too (any hack may change it; one that left GoldenEye's reads the
 * same rows). A pack whose table doesn't read keeps the compiled one.
 */
static int readCastTable(const struct gevrRomLayout *L)
{
    int i;
    const int pack = gevrRomPackLayout() != NULL;
    g_CastCount = 0;
    if (gevrRomCampaign() != GEVR_CAMPAIGN_GF64 && !L->footsteps && !pack) return 1;
    for (i = 0; i < GEVR_CAST_CAP; i++) {
        const uint8_t *row = atVram(GEVR_CAST_AT + 20u * (uint32_t)i, 20);
        int32_t body, head;
        if (!row) break;
        body = (int32_t)be32at(row);
        head = (int32_t)be32at(row + 4);
        memset(&g_Cast[i], 0, sizeof(g_Cast[i]));
        g_Cast[i].body = body;
        if (body == -1) {
            if (i < 2) break; /* index 1 starts the automatic cast */
            g_CastCount = i;
            return 1;
        }
        if (body < 0 || (uint32_t)body >= L->numchrs ||
            (head != HEAD_FIXED && head != HEAD_RANDOM &&
             (head < 0 || (uint32_t)head >= L->numchrs))) break;
        g_Cast[i].head = head;
        g_Cast[i].text1 = (s16)be16at(row + 8);
        g_Cast[i].text2 = (s16)be16at(row + 10);
        g_Cast[i].text3 = (s16)be16at(row + 12);
        g_Cast[i].RESERVED = (s16)be16at(row + 14);
        g_Cast[i].flag = (s32)be32at(row + 16);
    }
    sysLogHackData("%s cast table is invalid or unterminated", L->tag);
    g_CastCount = 0;
    return pack;
}

const struct intro_char *gevrRomCastTable(void)
{
    return (gevrRomCampaign() == GEVR_CAMPAIGN_GF64 || gevrRomFootsteps() || gevrRomPackLayout())
        && gevrRomIsVariant() && g_CastCount ? g_Cast : NULL;
}

/*
 * Wreck's Mirror Mode runs the watch clock backwards: "subu t4,t2,t3" where
 * GoldenEye adds the frame's ticks (ROM 0xBBF14, bondview2.c). Read from the
 * cartridge, so a pack of it does too.
 */
static int g_WatchReversed;

int gevrRomWatchReversed(void)
{
	return g_WatchReversed && gevrRomIsVariant();
}

static void readWatchClock(const uint8_t *rom, uint32_t romLen)
{
	static const uint8_t reversed[16] = {
		0x8c, 0x4a, 0x00, 0x00, 0x3c, 0x0d, 0x80, 0x03, 0x01, 0x4b, 0x60, 0x23, 0xac, 0x4c, 0x00, 0x00,
	};

	g_WatchReversed = romLen >= 0xbbf0cu + 16 && !memcmp(rom + 0xbbf0cu, reversed, 16);
}

static const char *vramString(uint32_t ptr)
{
	const uint8_t *s;
	uint32_t i;

	s = ptr >= GEVR_DATA_VRAM ? atVram(ptr, 1) : NULL;
	if (!s) {
		return "";
	}
	for (i = 0; i < 96; i++) {
		if (!atVram(ptr + i, 1)) {
			return "";
		}
		if (s[i] == 0) {
			return (const char *)s;
		}
	}
	return "";
}

static void copyText(char *dst, size_t dstLen, const char *src)
{
	size_t i;

	if (!dstLen) {
		return;
	}
	if (!src) {
		dst[0] = 0;
		return;
	}
	for (i = 0; i + 1 < dstLen && src[i]; i++) {
		dst[i] = src[i];
	}
	dst[i] = 0;
}

/*
 * The hack's own file table, kept: obInit() rebinds the table after
 * romdataInit has run, and must put these rows back rather than the retail
 * manifest's offsets (gevrRomBindFileTable).
 */
#define GEVR_FILE_ROWS 1024
static struct gevrRomFileRow g_FileRows[GEVR_FILE_ROWS];
static int g_FileRowCount;
static uint32_t g_FileRomLen;

/*
 * Each slot takes the hack's row whole: its address, its size and its name,
 * as the cartridge's own table gives them. Goldfinger renames 487 of 725, and
 * its code and data look files up by those names, so fileGetIndex finds them
 * in the table itself and a retail name the hack dropped is not found.
 */
static int bindFiles(void)
{
	int i;
	int bound = 0;

	/*
	 * A hack with more files than GoldenEye's 725 (Mario Characters: 734 and
	 * its end row) widens the table to its own end, within the arrays' room.
	 */
	for (i = 0; i < g_FileRowCount; i++) {
		if ((s32)g_FileRows[i].index >= file_entry_max && (s32)g_FileRows[i].index < gevrFileSlots) {
			file_entry_max = (s32)g_FileRows[i].index + 1;
		}
	}
	for (i = 0; i < g_FileRowCount; i++) {
		const struct gevrRomFileRow *row = &g_FileRows[i];
		fileentry *slot;

		if (row->index == 0 || (s32)row->index >= file_entry_max) {
			continue;
		}
		slot = &file_resource_table[row->index];
		if (!row->size || (uint64_t)row->addr + row->size > g_FileRomLen || !g_RomFile) {
			slot->hw_address = NULL;
			resource_lookup_data_array[row->index].rom_size = 0;
			continue;
		}
		slot->hw_address = g_RomFile + row->addr;
		resource_lookup_data_array[row->index].rom_size = row->size;
		if (row->name && row->name[0]) {
			slot->filename = (char *)row->name;
		}
		bound++;
	}
	return bound;
}

int gevrRomRebindVariantFiles(void)
{
	int bound;

	if (!gevrRomIsVariant() || !g_FileRowCount) {
		return 0;
	}
	bound = bindFiles();
	sysLogPrintf(LOG_NOTE, "rom: %s file table bound, %d of %d rows",
			gevrRomActiveLayout()->tag, bound, g_FileRowCount);
	return 1;
}

/*
 * Lamps: the hacks' check_if_imageID_is_light (7F0BB630) returns bit 23 of
 * the image's 4-byte row instead of GoldenEye's list of ten ids, so a
 * GoldenEye lamp number no longer darkens the hack's room and its own lamps
 * break (Goldfinger flags 121, 1211, 1345, 1823, 2004, 2056, 3406, 3729).
 */
static uint8_t *g_LampBits;
static uint32_t g_LampImages;

int gevrRomImageIsLamp(int image)
{
	if (!g_LampBits || !gevrRomIsVariant()) {
		return -1;
	}
	return image >= 0 && (uint32_t)image < g_LampImages && (g_LampBits[image >> 3] >> (image & 7)) & 1;
}

static void clearLamps(void)
{
	free(g_LampBits);
	g_LampBits = NULL;
	g_LampImages = 0;
}

/*
 * The Editor's split image table: the 4-byte image rows lose the 8-byte
 * row's bytes 4-5 (the detail tile's flag3-flag6, tex.c), so it keeps them
 * in a table of its own, one big-endian half per image, and rewrites tex.c
 * (7F0CCC70) to read it: "lui t9,hi; ...; ori t9,t9,lo" where retail loads
 * g_Textures. Enemy Xenias, TND64 and Mario Characters set images 21 and 22
 * (0x38D2), as GoldenEye's own rows do. Read from the hack's own code, so
 * any Editor hack has it; 0 when the code is GoldenEye's.
 */
#define GEVR_IMAGEMETA_LUI 0x7f0ccc70u
#define GEVR_IMAGEMETA_ORI 0x7f0ccc80u

static const uint8_t *codeAt(const uint8_t *rom, uint32_t romLen, uint32_t va, uint32_t need);

static const uint8_t *imageMetaTable(const uint8_t *rom, uint32_t romLen, uint32_t count)
{
	const uint8_t *lui = codeAt(rom, romLen, GEVR_IMAGEMETA_LUI, 4);
	const uint8_t *ori = codeAt(rom, romLen, GEVR_IMAGEMETA_ORI, 4);
	uint32_t hi, lo, reg, at;
	const uint8_t *table;

	if (!lui || !ori || (be32at(lui) >> 26) != 0x0f || (be32at(ori) >> 26) != 0x0d) {
		return NULL;
	}
	reg = (be32at(lui) >> 16) & 31;
	if (((be32at(ori) >> 16) & 31) != reg || ((be32at(ori) >> 21) & 31) != reg) {
		return NULL;
	}
	hi = be32at(lui) & 0xffffu;
	lo = be32at(ori) & 0xffffu;
	at = (hi << 16) | lo;
	table = codeAt(rom, romLen, at, 2 * count);
	if (!table) {
		sysLogHackData("the image detail table at %08X does not fit", at);
	}
	return table;
}

static int installImages(const struct gevrRomLayout *L, const uint8_t *rom, uint32_t romLen)
{
	const uint8_t *meta;
	uint32_t detailed = 0;
	struct image_entry *entries;
	const uint8_t *table;
	uint32_t i;
	uint32_t bytes;

	bytes = gevrRomImageBankBytes(g_Window.bytes, g_Window.len, L);
	if (!bytes) {
		return 0;
	}
	table = atVram(L->images, L->imagestride * L->numimages);
	if (!table) {
		return 0;
	}
	entries = (struct image_entry *)calloc((size_t)L->numimages + 1, sizeof(*entries));
	if (!entries) {
		return 0;
	}
	clearLamps();
	meta = L->imagestride == 4 ? imageMetaTable(rom, romLen, L->numimages) : NULL;
	if (L->imagestride == 4) {
		g_LampBits = (uint8_t *)calloc((L->numimages + 7) / 8, 1);
		g_LampImages = g_LampBits ? L->numimages : 0;
	}
	for (i = 0; i < L->numimages; i++) {
		uint32_t word = be32at(table + L->imagestride * i);
		uint32_t hitSound = 0;
		uint32_t hitTexture = 0;
		uint32_t size = 0;

		gevrRomDecodeImage(word, L->imagestride, L->imagemask, &hitSound, &hitTexture, &size);
		entries[i].hitSound = (u8)hitSound;
		entries[i].hitTexture = hitTexture;
		entries[i].dataoffset = size;
		if (g_LampBits && (word >> 23) & 1u) {
			g_LampBits[i >> 3] |= (uint8_t)(1u << (i & 7));
		}
		if (L->imagestride == 8) {
			/* bytes 4-5 of the 8-byte row, as image.h's bitfields lay them out */
			const uint8_t *row = table + 8 * i;

			entries[i].flag3 = row[4] >> 4;
			entries[i].flag4 = row[4] & 15;
			entries[i].flag5 = row[5] >> 4;
			entries[i].flag6 = row[5] & 15;
		} else if (meta) {
			entries[i].flag3 = meta[2 * i] >> 4;
			entries[i].flag4 = meta[2 * i] & 15;
			entries[i].flag5 = meta[2 * i + 1] >> 4;
			entries[i].flag6 = meta[2 * i + 1] & 15;
			detailed += meta[2 * i] || meta[2 * i + 1];
		}
	}
	entries[L->numimages].dataoffset = 0xffff;
	gevrRomSetImageBankBytes(bytes);
	gevrTextureUse(entries, (s32)L->numimages);
	sysLogPrintf(LOG_NOTE, "rom: %s images %u (%u with detail tiles), bank %u bytes", L->tag, L->numimages,
		detailed, bytes);
	return 1;
}

/*
 * The skeletons a model header may name, by where GoldenEye's data segment
 * keeps them. The skeletons themselves are compiled into the port; a hack
 * reuses GoldenEye's (Goldfinger names no other), so its headers point at
 * these addresses. 0 is a head, which has none.
 */
extern struct ModelSkeleton skeleton_cctv, skeleton_console_one_screen, skeleton_console_four_screen,
	skeleton_tv_holder, skeleton_rotating_stuff, skeleton_eyelid_door, skeleton_iris_door,
	skeleton_walletbond, skeleton_car, skeleton_flying, skeleton_door, skeleton_tank, skeleton_hat,
	skeleton_standard_object, skeleton_prop_weapon, skeleton_suit_lf_hand, skeleton_standard_gun,
	skeleton_gun_revolver, skeleton_gun_kf7, skeleton_g_weapon, skeleton_guard;

static const struct {
	uint32_t vram;
	struct ModelSkeleton *skeleton;
} g_Skeletons[] = {
	{ 0x8003a05c, &skeleton_cctv },
	{ 0x8003a070, &skeleton_console_one_screen },
	{ 0x8003a084, &skeleton_console_four_screen },
	{ 0x8003a0b0, &skeleton_tv_holder },
	{ 0x8003a0e0, &skeleton_rotating_stuff },
	{ 0x8003a100, &skeleton_eyelid_door },
	{ 0x8003a15c, &skeleton_iris_door },
	{ 0x8003a170, &skeleton_walletbond },
	{ 0x8003a19c, &skeleton_car },
	{ 0x8003a1c8, &skeleton_flying },
	{ 0x8003a1dc, &skeleton_door },
	{ 0x8003a208, &skeleton_tank },
	{ 0x8003a21c, &skeleton_hat },
	{ 0x8003c4d8, &skeleton_standard_object },
	{ 0x8003c4fc, &skeleton_prop_weapon },
	{ 0x8003c6e4, &skeleton_suit_lf_hand },
	{ 0x8003c714, &skeleton_standard_gun },
	{ 0x8003c76c, &skeleton_gun_revolver },
	{ 0x8003c7ac, &skeleton_gun_kf7 },
	{ 0x8003d390, &skeleton_g_weapon },
	{ 0x8003d400, &skeleton_guard },
};

/*
 * The fields of the N64 ModelFileHeader at vram that a load needs before the
 * file lands: its skeleton, switch, matrix, record and texture counts and its
 * radius. The model converter (gevr_model.c) lays the file out from these
 * counts, so a header from another cartridge's model mis-converts it.
 */
static int readHeader(uint32_t vram, struct ModelFileHeader *dst)
{
	const uint8_t *h = atVram(vram, 0x18);
	uint32_t skel;
	size_t i;

	if (!h) {
		return 0;
	}
	skel = be32at(h + 4);
	dst->Skeleton = NULL;
	if (skel) {
		for (i = 0; i < sizeof(g_Skeletons) / sizeof(g_Skeletons[0]); i++) {
			if (g_Skeletons[i].vram == skel) {
				dst->Skeleton = g_Skeletons[i].skeleton;
				break;
			}
		}
		if (!dst->Skeleton) {
			sysLogHackData("header at %08x names skeleton %08x, not one of GoldenEye's",
					vram, skel);
			return 0;
		}
	}
	dst->numSwitches = (s16)be16at(h + 12);
	dst->numMatrices = (s16)be16at(h + 14);
	dst->BoundingVolumeRadius = bef32(h + 16);
	dst->numRecords = (s16)be16at(h + 20);
	dst->numtextures = (s16)be16at(h + 22);
	return 1;
}

static int installCharacters(const struct gevrRomLayout *L)
{
	struct ChrModelFileRecord *records;
	struct ModelFileHeader *headers;
	const uint8_t *table;
	uint32_t i;

	if (!L->numchrs || L->chrs < GEVR_DATA_VRAM) {
		return 0;
	}
	table = atVram(L->chrs, 20u * L->numchrs);
	if (!table) {
		return 0;
	}
	records = (struct ChrModelFileRecord *)calloc((size_t)L->numchrs + 1, sizeof(*records));
	headers = (struct ModelFileHeader *)calloc(L->numchrs, sizeof(*headers));
	if (!records || !headers) {
		free(records);
		free(headers);
		return 0;
	}
	for (i = 0; i < L->numchrs; i++) {
		const uint8_t *row = table + 20u * i;
		uint32_t flags = be32at(row + 16);
		const char *name = vramString(be32at(row + 4));

		if (!readHeader(be32at(row), &headers[i])) {
			sysLogHackData("character %u (%s) has no usable header", i, name);
			free(records);
			free(headers);
			return 0;
		}
		records[i].header = &headers[i];
		records[i].filename = (char *)name;
		records[i].scale = bef32(row + 8);
		records[i].pov = bef32(row + 12);
		records[i].isMale = (u8)((flags >> 24) & 1u);
		records[i].hasHead = (u8)((flags >> 16) & 1u);
	}
	records[L->numchrs].scale = 1.0f;
	c_item_entries = records;
	g_GevrChrCount = (s32)L->numchrs;
	sysLogPrintf(LOG_NOTE, "rom: %s characters %u", L->tag, L->numchrs);
	return 1;
}

/*
 * PitemZ_entries and object_explosion_details, both by prop number. A hack's
 * own table may be longer than GoldenEye's 340 (Goldfinger's is 416, most of
 * them renamed) and every row's header is its own.
 */
static int installProps(const struct gevrRomLayout *L)
{
	struct ItemModelFileRecord *records;
	struct ModelFileHeader *headers;
	ExplosionDetailsRecord *explosions;
	const uint8_t *table;
	const uint8_t *blast;
	uint32_t i;

	if (!L->numprops || L->props < GEVR_DATA_VRAM) {
		return 0;
	}
	table = atVram(L->props, 12u * L->numprops);
	blast = atVram(L->explosions, 14u * L->numprops);
	if (!table || !blast) {
		return 0;
	}
	records = (struct ItemModelFileRecord *)calloc((size_t)L->numprops + 1, sizeof(*records));
	headers = (struct ModelFileHeader *)calloc(L->numprops, sizeof(*headers));
	explosions = (ExplosionDetailsRecord *)calloc(L->numprops, sizeof(*explosions));
	if (!records || !headers || !explosions) {
		free(records);
		free(headers);
		free(explosions);
		return 0;
	}
	for (i = 0; i < L->numprops; i++) {
		const uint8_t *row = table + 12u * i;
		const uint8_t *seeds = blast + 14u * i;
		int k;

		if (!readHeader(be32at(row), &headers[i])) {
			sysLogHackData("prop %u (%s) has no usable header", i, vramString(be32at(row + 4)));
			free(records);
			free(headers);
			free(explosions);
			return 0;
		}
		records[i].header = &headers[i];
		records[i].filename = (char *)vramString(be32at(row + 4));
		records[i].scale = bef32(row + 8);
		explosions[i].TypeID = (s16)be16at(seeds);
		for (k = 0; k < 6; k++) {
			explosions[i].Seed[k] = (s16)be16at(seeds + 2 + 2 * k);
		}
	}
	records[L->numprops].filename = "";
	records[L->numprops].scale = 1.0f;
	PitemZ_entries = records;
	object_explosion_details = explosions;
	g_GevrPropCount = (s32)L->numprops;
	sysLogPrintf(LOG_NOTE, "rom: %s props %u", L->tag, L->numprops);
	return 1;
}

/*
 * The hand items' headers. A hack keeps GoldenEye's gun file names but puts
 * its own models in them (Goldfinger's GtaserZ is its Luger), so each
 * compiled header takes the counts of the hack's row that names the same
 * file. Every loader copies these (gun.c, the watch arm, the weapon wheel,
 * held guns), so they all lay the hack's model out right.
 */
static int installItemHeaders(void)
{
	static struct ModelFileHeader hdrs[ITEM_IDS_MAX];
	static const char *names[ITEM_IDS_MAX];
	int k;
	int done = 0;
	int renamed = 0;

	/* Read every row first: the compiled headers are written only when all of them are good. */
	for (k = 1; k < ITEM_IDS_MAX; k++) {
		const uint8_t *row = atVram(GEVR_DATA_VRAM + GEVR_ITEMS_AT + GEVR_ITEM_ROW * (uint32_t)k, 8);

		names[k] = NULL;
		if (!row || !be32at(row) || !be32at(row + 4) || !vramString(be32at(row + 4))[0]) {
			continue;
		}
		memset(&hdrs[k], 0, sizeof(hdrs[k]));
		if (!readHeader(be32at(row), &hdrs[k])) {
			sysLogHackData("item %d (%s) has no usable header", k, vramString(be32at(row + 4)));
			return 0;
		}
		names[k] = vramString(be32at(row + 4));
	}
	for (k = 1; k < ITEM_IDS_MAX; k++) {
		int j;

		if (!names[k]) {
			continue;
		}
		for (j = 1; j < ITEM_IDS_MAX; j++) {
			ModelFileHeader *dst = gitem_structs[j].item_header;

			if (!dst || !gitem_structs[j].item_file_name
					|| strcmp(gitem_structs[j].item_file_name, names[k]) != 0) {
				continue;
			}
			dst->Skeleton = hdrs[k].Skeleton;
			dst->numSwitches = hdrs[k].numSwitches;
			dst->numMatrices = hdrs[k].numMatrices;
			dst->BoundingVolumeRadius = hdrs[k].BoundingVolumeRadius;
			dst->numRecords = hdrs[k].numRecords;
			dst->numtextures = hdrs[k].numtextures;
			done++;
		}
	}
	/*
	 * A row whose file no item of GoldenEye's has is the hack's own file for
	 * that item (Mario Characters renamed them: item 1, the fist, is its
	 * Garmr1Z): the item loads it, by the hack's name, with its header, as
	 * the cartridge's own code would.
	 */
	for (k = 1; k < ITEM_IDS_MAX; k++) {
		ModelFileHeader *dst = gitem_structs[k].item_header;
		int j, known = 0;

		if (!names[k] || !dst || !gitem_structs[k].item_file_name) {
			continue;
		}
		for (j = 1; j < ITEM_IDS_MAX && !known; j++) {
			known = gitem_structs[j].item_file_name && strcmp(gitem_structs[j].item_file_name, names[k]) == 0;
		}
		if (known) {
			continue;
		}
		gitem_structs[k].item_file_name = (char *)names[k];
		dst->Skeleton = hdrs[k].Skeleton;
		dst->numSwitches = hdrs[k].numSwitches;
		dst->numMatrices = hdrs[k].numMatrices;
		dst->BoundingVolumeRadius = hdrs[k].BoundingVolumeRadius;
		dst->numRecords = hdrs[k].numRecords;
		dst->numtextures = hdrs[k].numtextures;
		renamed++;
	}
	/*
	 * Mario Characters' scripts rename hand items' files in its data segment
	 * ("Gun 04 uses Gwppk1Z"): every item named there is read from there, so a
	 * rename reaches the next load.
	 */
	for (k = 1; k < ITEM_IDS_MAX && gevrRomActiveLayout()->footsteps; k++) {
		if (names[k] && gitem_structs[k].item_file_name
				&& strcmp(gitem_structs[k].item_file_name, names[k]) == 0) {
			gitem_structs[k].item_file_name = (char *)names[k];
		}
	}
	sysLogPrintf(LOG_NOTE, "rom: %d hand item headers from the hack, %d items on files of its own", done, renamed);
	return 1;
}

static void installFolder(void)
{
	const int limit = gevrRomMissionLimit();
	int n = 0;
	uint32_t row;

	memset(mission_folder_setup_entries, 0, sizeof(mission_folder_setup_entries));
	for (row = 0; n < GEVR_FOLDER_CAP - 1; row++) {
		const uint8_t *p = atVram(GEVR_FOLDER_AT + GEVR_FOLDER_ROW * row, GEVR_FOLDER_ROW);
		uint32_t strPtr;
		uint16_t folderText;
		int32_t type;
		int32_t mission;
		uint32_t briefPtr;
		const char *label;
		const char *brief;
		struct mission_folder_setup *dst;

		if (!p) {
			break;
		}
		strPtr = be32at(p);
		if (!strPtr) {
			break;
		}
		folderText = be16at(p + 4);
		type = (int32_t)be32at(p + 16);
		mission = (int32_t)be32at(p + 20);
		if (type == MISSION_PART && mission >= limit) {
			continue;
		}
		if (!folderText) {
			continue;
		}
		if (type != MISSION_PART && n > 0
				&& mission_folder_setup_entries[n - 1].type != MISSION_PART) {
			n--;
		}
		label = vramString(strPtr);
		briefPtr = be32at(p + 24);
		brief = NULL;
		if (type == MISSION_PART && briefPtr) {
			brief = vramString(briefPtr);
		}
		copyText(g_FolderLabel[n], sizeof(g_FolderLabel[n]), label);
		dst = &mission_folder_setup_entries[n];
		dst->string_ptr = g_FolderLabel[n];
		dst->folder_text_preset = folderText;
		dst->icon_text_preset = be16at(p + 6);
		dst->stage_id = (s32)be32at(p + 8);
		dst->unknown = (s32)be32at(p + 12);
		dst->type = type;
		dst->mission_num = type == MISSION_PART ? mission : -1;
		if (brief && brief[0]) {
			copyText(g_FolderBrief[n], sizeof(g_FolderBrief[n]), brief);
			dst->briefing_name_ptr = g_FolderBrief[n];
		}
		n++;
	}
	if (n > 0 && mission_folder_setup_entries[n - 1].type != MISSION_PART) {
		memset(&mission_folder_setup_entries[n - 1], 0, sizeof(mission_folder_setup_entries[0]));
		n--;
	}
	sysLogPrintf(LOG_NOTE, "rom: mission folder %d rows, limit %d", n, limit);
}

static void installItems(void)
{
	const char *names[32];
	int item;

	for (item = 0; item < 32; item++) {
		/* GEVR_ITEMS_AT is an offset into the data segment, not an address */
		const uint8_t *row = atVram(GEVR_DATA_VRAM + GEVR_ITEMS_AT + GEVR_ITEM_ROW * (uint32_t)item, 8);
		uint32_t namePtr;
		const uint8_t *text;

		names[item] = NULL;
		if (!row) {
			continue;
		}
		namePtr = be32at(row + 4);
		text = (const uint8_t *)vramString(namePtr);
		if (text && text[0]) {
			names[item] = (const char *)text;
		}
	}
	gevrRomBuildItemMap(names, 32);
}

/*
 * Goldfinger's bodyChooseHead() (7F0235AC), read off its code: a record's
 * head of -1 or -2 picks a pool, each pool a list for men and one for women,
 * and the head is the pool's list at (start + (seed bits 16-17, men only))
 * modulo its length. Mario Characters grows it to four pools (heads -1 to
 * -4: guards, scientists, hostages, civilians), takes seed bits 16-19 and
 * gives women the offset too (L->headmask, L->headwomen). The eight starts are drawn at level init (7F000F88),
 * one random number shifted right a bit per entry. The tables sit in the
 * game code, which the cartridge keeps unpacked at 0x34B30 (TLB-paged), and
 * are indexed 4 * male + 4 + head: 3 and 2 the women's pools -1 and -2, 7
 * and 6 the men's (0 and 4 for pool -4). Lengths at L->headpools, the
 * lists' addresses after them, eight bytes a pool.
 */
#define GEVR_CODE_ROM   0x34b30u
#define GEVR_CODE_VRAM  0x7f000000u
#define GEVR_CODE_LEN   0xe2d51u
#define GEVR_POOL_MAX   32

static uint8_t g_PoolLen[8];
static uint8_t g_PoolStart[8];
static uint8_t g_PoolHeads[8][GEVR_POOL_MAX];
static int g_HasPools;
static uint8_t g_PoolMask, g_PoolWomen;

extern u64 g_randomSeed;
u32 randomGetNext(void);

static const uint8_t *codeAt(const uint8_t *rom, uint32_t romLen, uint32_t va, uint32_t need)
{
	if (va < GEVR_CODE_VRAM || va - GEVR_CODE_VRAM + need > GEVR_CODE_LEN
			|| GEVR_CODE_ROM + (va - GEVR_CODE_VRAM) + need > romLen) {
		return NULL;
	}
	return rom + GEVR_CODE_ROM + (va - GEVR_CODE_VRAM);
}

/*
 * language.c's langGetLangBankIndexFromStagenum as the cartridge compiles
 * it: "addiu t6,a0,-first; sltiu at,t6,n; ...; lui at,hi; addu; lw t6,lo(at);
 * jr t6", each case "jr ra; addiu v0,zero,bank". Mario Characters widens it
 * to 48 stages and names banks for its own (42 Lsho, 44 Leld, 47 Llue...);
 * GoldenEye, Goldfinger and TND decode to the switch language.c has.
 */
#define GEVR_LANGSWITCH_AT 0x7f0c15e0u
#define GEVR_LANG_STAGES   64
static int8_t g_LangBank[GEVR_LANG_STAGES];
static int g_HasLangBanks;

static void installLangBanks(const uint8_t *rom, uint32_t romLen)
{
	const uint8_t *fn = codeAt(rom, romLen, GEVR_LANGSWITCH_AT, 0x1c);
	uint32_t first, count, table, i;
	int named = 0;

	g_HasLangBanks = 0;
	memset(g_LangBank, -1, sizeof(g_LangBank));
	if (!fn || (be32at(fn) & 0xffff0000u) != 0x248e0000u || (be32at(fn + 4) & 0xffff0000u) != 0x2dc10000u
			|| (be32at(fn + 0x10) & 0xffff0000u) != 0x3c010000u || (be32at(fn + 0x18) & 0xffff0000u) != 0x8c2e0000u) {
		sysLogHackData("the text bank switch is not at %08X", GEVR_LANGSWITCH_AT);
		return;
	}
	first = (uint32_t)-(int16_t)be16at(fn + 2);
	count = be16at(fn + 6);
	table = ((uint32_t)be16at(fn + 0x12) << 16) + (uint32_t)(int32_t)(int16_t)be16at(fn + 0x1a);
	if (first + count > GEVR_LANG_STAGES || !atVram(table, 4 * count)) {
		sysLogHackData("text bank switch stages %u+%u at %08X do not fit", first, count, table);
		return;
	}
	for (i = 0; i < count; i++) {
		/* Mario's added cases are stubs in the data segment, just before the table (0x8005BB00) */
		const uint32_t to = be32at(atVram(table + 4 * i, 4));
		const uint8_t *c = codeAt(rom, romLen, to, 8);

		if (!c) {
			c = atVram(to, 8);
		}

		/* bank 0 is the null row: no stage bank (Mario's stage 21) */
		if (c && be32at(c) == 0x03e00008u && (be32at(c + 4) & 0xffff0000u) == 0x24020000u
				&& be16at(c + 6) > 0 && be16at(c + 6) < 45) {
			g_LangBank[first + i] = (int8_t)be16at(c + 6);
			named++;
		}
	}
	g_HasLangBanks = 1;
	sysLogPrintf(LOG_NOTE, "rom: text banks for %d of stages %u-%u", named, first, first + count - 1);
}

int gevrRomLangBank(int stage)
{
	if (!g_HasLangBanks) {
		return -2;
	}
	return stage >= 0 && stage < GEVR_LANG_STAGES ? g_LangBank[stage] : -1;
}

static void installHeadPools(const struct gevrRomLayout *L, const uint8_t *rom, uint32_t romLen)
{
	const uint8_t *len = L->headpools ? codeAt(rom, romLen, L->headpools, 40) : NULL;
	int i;

	g_HasPools = 0;
	memset(g_PoolLen, 0, sizeof(g_PoolLen));
	if (!len) {
		return;
	}
	g_PoolMask = L->headmask ? L->headmask : 3;
	g_PoolWomen = L->headwomen;
	for (i = 0; i < 8; i++) {
		/* entry i = 4 * male + 4 + head: 3 and 7 are pool 0 (head -1), 2 and 6 pool 1 (-2), ... 0 and 4 pool 3 (-4) */
		const int pool = 3 - (i & 3);
		const int male = i >> 2;
		const uint8_t *list;
		uint32_t ptr;

		if (!len[i]) {
			continue;
		}
		ptr = be32at(len + 8 + 8 * pool + 4 * male);
		list = codeAt(rom, romLen, ptr, len[i]);
		if (!list || len[i] > GEVR_POOL_MAX) {
			sysLogHackData("head pool %d (%s) is not where its code says", pool, male ? "men" : "women");
			return;
		}
		g_PoolLen[i] = len[i];
		memcpy(g_PoolHeads[i], list, len[i]);
	}
	g_HasPools = 1;
	sysLogPrintf(LOG_NOTE, "rom: head pools men %d/%d/%d/%d, women %d/%d/%d/%d", g_PoolLen[7], g_PoolLen[6],
			g_PoolLen[5], g_PoolLen[4], g_PoolLen[3], g_PoolLen[2], g_PoolLen[1], g_PoolLen[0]);
}

int gevrRomHeadPoolsLevelInit(void)
{
	u32 r;
	int i;

	if (!g_HasPools || !gevrRomIsVariant()) {
		return 0;
	}
	r = randomGetNext();
	for (i = 0; i < 8; i++) {
		g_PoolStart[i] = g_PoolLen[i] ? (uint8_t)(r % g_PoolLen[i]) : 0;
		r >>= 1;
	}
	return 1;
}

int gevrRomChooseHead(int male, int head)
{
	int i;
	int at;
	int pick;

	if (!g_HasPools || !gevrRomIsVariant()) {
		return -1;
	}
	if (head < -4 || head > -1) {
		head = -1;
	}
	i = 4 * (male ? 1 : 0) + 4 + head;
	if (!g_PoolLen[i]) {
		/* Goldfinger has no women in its second pool; its code would divide by zero */
		i = 4 * (male ? 1 : 0) + 3;
		if (!g_PoolLen[i]) {
			return -1;
		}
	}
	at = g_PoolStart[i] + (male || g_PoolWomen ? (int)((g_randomSeed >> 16) & g_PoolMask) : 0);
	pick = g_PoolHeads[i][at % g_PoolLen[i]];
	randomGetNext();
	return pick;
}

static struct headHat *g_Hats;
static int g_HatFirst, g_HatCount;

/* chrRender()'s hat fits: six floats a hat, six hats a head */
static void installHats(const struct gevrRomLayout *L)
{
	const uint8_t *p = L->hats ? atVram(L->hats, 24u * 6u * L->hatcount) : NULL;
	uint32_t i;

	free(g_Hats);
	g_Hats = NULL;
	if (!p) {
		return;
	}
	g_Hats = (struct headHat *)calloc(6u * L->hatcount, sizeof(*g_Hats));
	if (!g_Hats) {
		return;
	}
	for (i = 0; i < 6u * L->hatcount; i++) {
		g_Hats[i].xoffset = bef32(p + 24 * i);
		g_Hats[i].yoffset = bef32(p + 24 * i + 4);
		g_Hats[i].zoffset = bef32(p + 24 * i + 8);
		g_Hats[i].xsize = bef32(p + 24 * i + 12);
		g_Hats[i].ysize = bef32(p + 24 * i + 16);
		g_Hats[i].zsize = bef32(p + 24 * i + 20);
	}
	g_HatFirst = (int)L->hatfirst;
	g_HatCount = (int)L->hatcount;
}

struct headHat *gevrRomHeadHats(int *first, int *count)
{
	if (!g_Hats || !gevrRomIsVariant()) {
		return NULL;
	}
	*first = g_HatFirst;
	*count = g_HatCount;
	return g_Hats;
}

/* the four casing models a gun's stats may name, by their data-segment address */
extern struct ModelFileHeader cartridge_header, cartrifle_header, cartblue_header, cartshell_header;

/*
 * The hand guns' stats. A hack keeps GoldenEye's rows in place and edits
 * them, and its item k is bound to the US item on k's gun file (installItems),
 * so row k's stats go into that item's: Goldfinger's Luger, on GtaserZ, fires
 * with the Luger's numbers rather than the taser's. 112 bytes on the
 * cartridge, one pointer (the casing it ejects).
 */
static void installItemStats(void)
{
	int k;
	int done = 0;

	for (k = 1; k < 32 && k < ITEM_IDS_MAX; k++) {
		const uint8_t *row = atVram(GEVR_DATA_VRAM + GEVR_ITEMS_AT + GEVR_ITEM_ROW * (uint32_t)k, 16);
		const int host = gevrRomItemHost(k);
		const uint8_t *s;
		WeaponStats *dst;
		uint32_t casing;

		if (!row || host <= 0 || host >= ITEM_IDS_MAX || !gitem_structs[host].item_weapon_stats) {
			continue;
		}
		s = atVram(be32at(row + 12), 0x70);
		if (!s) {
			continue;
		}
		dst = gitem_structs[host].item_weapon_stats;
		casing = be32at(s + 40);
		dst->MuzzleFlashExtension = bef32(s + 0);
		dst->PosX = bef32(s + 4);
		dst->PosY = bef32(s + 8);
		dst->PosZ = bef32(s + 12);
		dst->PlayX = bef32(s + 16);
		dst->PlayY = bef32(s + 20);
		dst->PlayZ = bef32(s + 24);
		dst->AmmoType = (s32)be32at(s + 28);
		dst->MagSize = (s16)be16at(s + 32);
		dst->AutomaticFiringRate = s[34];
		dst->SingleFiringRate = (s8)s[35];
		dst->ObjectsShootThrough = s[36];
		dst->SoundTriggerRate = s[37];
		dst->Sound = be16at(s + 38);
		dst->ptr_cartridge_struct = casing == 0x8003cb60 ? &cartridge_header
				: casing == 0x8003cb80 ? &cartrifle_header
				: casing == 0x8003cba0 ? &cartblue_header
				: casing == 0x8003cbc0 ? &cartshell_header : NULL;
		dst->DestructionAmount = bef32(s + 44);
		dst->Inaccuracy = bef32(s + 48);
		dst->Zoom = bef32(s + 52);
		dst->CrosshairSpeed = bef32(s + 56);
		dst->AimLockSpeed = bef32(s + 60);
		dst->Sway = bef32(s + 64);
		dst->RecoilSpeed = (s32)be32at(s + 68);
		dst->RecoilBack = bef32(s + 72);
		dst->RecoilUp = bef32(s + 76);
		dst->BoltRecoilBack = bef32(s + 80);
		dst->LoudnessMin = bef32(s + 84);
		dst->LoudnessMax = bef32(s + 88);
		dst->NoiseIncreasePerShot = bef32(s + 92);
		dst->NoiseDecayLinearTime = bef32(s + 96);
		dst->NoiseDecayScaledTime = bef32(s + 100);
		dst->ForceOfImpact = bef32(s + 104);
		dst->BitFlags = be32at(s + 108);
		done++;
	}
	sysLogPrintf(LOG_NOTE, "rom: %d gun stats rows from the hack", done);
}

/*
 * A row of the hack's data segment into a host row of the same layout, field
 * by field: '4' a word, '2' a halfword, '1' a byte (bgfog.h's records hold no
 * pointers, so the N64 and host layouts match).
 */
static void swapRow(uint8_t *dst, const uint8_t *src, const char *fields)
{
	for (; *fields; fields++) {
		if (*fields == '4') {
			uint32_t w = be32at(src);

			memcpy(dst, &w, 4);
			dst += 4;
			src += 4;
		} else if (*fields == '2') {
			uint16_t h = be16at(src);

			memcpy(dst, &h, 2);
			dst += 2;
			src += 2;
		} else {
			*dst++ = *src++;
		}
	}
}

/* rows up to and including the one whose first word is 0 (after the first row) */
static uint32_t hackRows(uint32_t at, uint32_t row, uint32_t cap)
{
	uint32_t n;

	for (n = 0; n < cap; n++) {
		const uint8_t *p = atVram(at + row * n, row);

		if (!p) {
			return 0;
		}
		if (n > 0 && be32at(p) == 0) {
			return n + 1;
		}
	}
	return 0;
}

#define GEVR_LEVELINFO_AT  0x8004448cu
#define GEVR_LEVELINFO_ROWS 38
#define GEVR_SETUPNAMES_AT   0x800374e4u   /* chraidata.c setup_text_pointers, by stage */
#define GEVR_SETUPNAMES_ROWS 59
#define GEVR_FOG_AT        0x80044e10u
#define GEVR_FOG_ROW       92u
#define GEVR_FOGLESS_ROW   56u
#define GEVR_MUSIC_AT      0x8004eb10u
#define GEVR_TARGETTIMES_AT 0x8002b564u
/* bgfog.h: SkyBoxRecord; EnvironmentRecord is Id, VisibilityRecord (7 words), FogRecord (2), the sky */
#define GEVR_SKY_FIELDS     "1111" "4" "22" "444" "1111" "4" "22" "444" "4"
#define GEVR_FOG_FIELDS     "4" "4444444" "44" GEVR_SKY_FIELDS
#define GEVR_FOGLESS_FIELDS "4" GEVR_SKY_FIELDS

static uint32_t fieldBytes(const char *fields)
{
	uint32_t n = 0;

	for (; *fields; fields++) {
		n += (uint32_t)(*fields - '0');
	}
	return n;
}

struct gevrMusicRow { s16 stage_id, main_music, bg_sound, xtrack; }; /* music_0D2720.c's struct music_setup */
extern struct levelentry levelinfotable[];
extern char *setup_text_pointers[];
extern EnvironmentRecord fog_tables[];
extern EnvironmentFoglessRecord fog_tables2[];
extern struct gevrMusicRow music_setup_entries[];
extern s16 random_tracks[];
/* their room in music_0D2720.c, end rows included (Mario Characters has 35 levels with music and 54 tracks) */
extern const int gevrMusicRowsMax, gevrRandomTracksMax;

/*
 * The per-level tables GoldenEye compiles in, which a hack edits in its data
 * segment: each level's render scale, visibility and BG/clipping files
 * (Goldfinger's Dam is drawn at 1.0, GoldenEye's at 0.23), the fog and
 * fogless skies, the music and the cheats' target times. Same row counts as
 * GoldenEye's, so they are written in place; a table that would not fit is
 * left as GoldenEye's and logged.
 */
#define GEVR_LT_LEVELS 1u
#define GEVR_LT_SETUPS 2u
#define GEVR_LT_FOG    4u
#define GEVR_LT_MUSIC  8u
#define GEVR_LT_TIMES  16u
#define GEVR_LT_ALL    31u

static void installLevelTables(const struct gevrRomLayout *L, unsigned parts)
{
	const uint8_t *p;
	uint32_t i, rows, cap;

	for (i = 0; i < GEVR_LEVELINFO_ROWS && (parts & GEVR_LT_LEVELS); i++) {
		p = atVram(GEVR_LEVELINFO_AT + 24u * i, 24);
		if (!p || (s32)be32at(p) < 0 || (s32)be32at(p) >= 100) {
			sysLogHackData("level table row %u is level %d, not %d; left as GoldenEye's",
					i, p ? (s32)be32at(p) : -1, levelinfotable[i].levelID);
			continue;
		}
		if ((s32)be32at(p) != levelinfotable[i].levelID) {
			/* a row the hack gave another level (Mario Characters' row 37: level 21 where
			 * GoldenEye's has LEVELID_MAX): a stage finds its row by id (bg.c load_bg_file),
			 * so the row is that level's, as on the cartridge: a note (system.h) */
			sysLogHackNote("level table row %u is level %d where GoldenEye's is %d; a stage finds its row by id, "
					"as on the cartridge", i, (s32)be32at(p), levelinfotable[i].levelID);
			levelinfotable[i].levelID = (s32)be32at(p);
		}
		if (vramString(be32at(p + 4))[0]) {
			levelinfotable[i].bg_seg_filename = (void *)vramString(be32at(p + 4));
		}
		if (vramString(be32at(p + 8))[0]) {
			levelinfotable[i].bg_stan_filename = (void *)vramString(be32at(p + 8));
		}
		levelinfotable[i].levelscale = bef32(p + 12);
		levelinfotable[i].visibility = bef32(p + 16);
		levelinfotable[i].unknownfloat = bef32(p + 20);
	}

	/*
	 * A stage's setup file goes with its BG: TND's last mission (stage 25,
	 * Train's slot) is UsetupcatZ on its own 4-tile floor. Loading retail's
	 * UsetuptraZ there left the intro camera's pad off the floor (report
	 * ebcf7d40). A null row is the hack's own: the stage has no setup.
	 */
	/* Installed only when every row reads as a setup name (U...Z) or null,
	 * so a hack laid out differently keeps GoldenEye's table whole instead
	 * of losing stages' setups to stray words. */
	for (i = 0; i < GEVR_SETUPNAMES_ROWS && (parts & GEVR_LT_SETUPS); i++) {
		const char *name;
		size_t len;

		p = atVram(GEVR_SETUPNAMES_AT + 4u * i, 4);
		if (!p) {
			break;
		}
		if (!be32at(p)) {
			continue;
		}
		name = vramString(be32at(p));
		len = strlen(name);
		/* Mario Characters' added setups have no Z (Usetupark3, Usetupdam2) */
		if (len < 3 || name[0] != 'U') {
			break;
		}
	}
	if (!(parts & GEVR_LT_SETUPS)) {
	} else if (i < GEVR_SETUPNAMES_ROWS) {
		sysLogHackData("setup name table row %u is not a setup name; left as GoldenEye's", i);
	} else {
		for (i = 0; i < GEVR_SETUPNAMES_ROWS; i++) {
			uint32_t ptr = be32at(atVram(GEVR_SETUPNAMES_AT + 4u * i, 4));

			setup_text_pointers[i] = ptr ? (char *)vramString(ptr) : NULL;
		}
	}

	for (cap = 1; fog_tables[cap - 1].Id != 0 || cap == 1; cap++) {
	}
	rows = hackRows(GEVR_FOG_AT, GEVR_FOG_ROW, 256);
	if (!(parts & GEVR_LT_FOG)) {
	} else if (fieldBytes(GEVR_FOG_FIELDS) != GEVR_FOG_ROW || sizeof(EnvironmentRecord) != GEVR_FOG_ROW
			|| fieldBytes(GEVR_FOGLESS_FIELDS) != GEVR_FOGLESS_ROW
			|| sizeof(EnvironmentFoglessRecord) != GEVR_FOGLESS_ROW) {
		sysLogHackData("fog record layout is not the N64's; fog left as GoldenEye's");
	} else if (rows && rows <= cap) {
		const uint32_t fogless = GEVR_FOG_AT + GEVR_FOG_ROW * rows;
		uint32_t cap2, rows2;

		for (i = 0; i < rows; i++) {
			swapRow((uint8_t *)&fog_tables[i], atVram(GEVR_FOG_AT + GEVR_FOG_ROW * i, GEVR_FOG_ROW), GEVR_FOG_FIELDS);
		}
		for (cap2 = 1; fog_tables2[cap2 - 1].Id != 0 || cap2 == 1; cap2++) {
		}
		rows2 = hackRows(fogless, GEVR_FOGLESS_ROW, 64);
		if (rows2 && rows2 <= cap2) {
			for (i = 0; i < rows2; i++) {
				swapRow((uint8_t *)&fog_tables2[i], atVram(fogless + GEVR_FOGLESS_ROW * i, GEVR_FOGLESS_ROW),
						GEVR_FOGLESS_FIELDS);
			}
		} else {
			sysLogHackData("fogless table has %u rows, room for %u", rows2, cap2);
		}
	} else {
		sysLogHackData("fog table has %u rows, room for %u", rows, cap);
	}

	cap = (uint32_t)gevrMusicRowsMax - 1;   /* rows before the end row */
	for (rows = 0; rows <= cap && (parts & GEVR_LT_MUSIC); rows++) {
		p = atVram(GEVR_MUSIC_AT + 8u * rows, 8);
		if (!p || be16at(p) == 0) {
			break;
		}
	}
	if (!(parts & GEVR_LT_MUSIC)) {
	} else if (p && rows <= cap) {
		for (i = 0; i <= rows; i++) {
			p = atVram(GEVR_MUSIC_AT + 8u * i, 8);
			music_setup_entries[i].stage_id = (s16)be16at(p);
			music_setup_entries[i].main_music = (s16)be16at(p + 2);
			music_setup_entries[i].bg_sound = (s16)be16at(p + 4);
			music_setup_entries[i].xtrack = (s16)be16at(p + 6);
		}
		/*
		 * random_tracks follow the end row (Mario Characters moved them:
		 * L->randomtracks), ended by M_NONE (0), not -1: the copy stops at
		 * the hack's 0 and keeps the array's last slot 0 (a scan for -1 ran
		 * off the array and over the file table).
		 */
		const uint32_t tracks = L->randomtracks ? L->randomtracks : GEVR_MUSIC_AT + 8u * (rows + 1);

		cap = (uint32_t)gevrRandomTracksMax - 1;
		for (i = 0; i < cap; i++) {
			p = atVram(tracks + 2u * i, 2);
			if (!p || be16at(p) == 0) {
				break;
			}
			random_tracks[i] = (s16)be16at(p);
		}
		for (; i < cap; i++) {
			random_tracks[i] = 0;   /* a shorter list ends where the hack's does */
		}
	} else {
		sysLogHackData("music table does not fit the port's %u rows", cap);
	}

	p = atVram(GEVR_TARGETTIMES_AT, sizeof(solo_target_time_array));
	if (p && (parts & GEVR_LT_TIMES)) {
		for (i = 0; i < 20 * 3; i++) {
			solo_target_time_array[i / 3][i % 3] = (s16)be16at(p + 2 * i);
		}
	}
	if (parts == GEVR_LT_ALL) {
		sysLogPrintf(LOG_NOTE, "rom: level scales, fog, music and target times from the hack");
	}
}

#define GEVR_MEMSTRINGS_AT   0x800241bcu   /* boss.c memallocstringtable: {s32 id; char *string} */
#define GEVR_MEMSTRING_ROWS  48

static struct { s32 id; char text[64]; } g_MemStrings[GEVR_MEMSTRING_ROWS];
static uint32_t g_MemStringCount;

/*
 * Each stage's memory split. Goldfinger grows every one for the Expansion
 * Pak: its Ramirez Cartel, in Dam's slot, has -mgfx200 -mvtx200 -mt800 -ma475
 * where GoldenEye's Dam has -mgfx70 -mvtx50 -mt625 -ma275. With GoldenEye's,
 * the Cartel's rooms did not fit the room heap (missing walls) and its
 * textures overflowed the pool (flicker). Rows end with the id 0 default.
 */
extern struct MP_selectable_chars mp_chr_setup[];
extern const s32 gevrMpCharRows;   /* front.c */

/*
 * The hack's multiplayer characters (layout mpchars, mpcharcount): its 12-byte
 * rows (name, gender, portrait, body, head, eye height) over front.c's, as far
 * as the port's table goes (GoldenEye's 64; the lobby offers 64). A co-op
 * teammate's body and head are its lobby character's row, which in a hack
 * names the hack's own characters (Goldfinger in GoldenEye's place, TND and
 * Mario Characters moved and longer).
 */
static void installMpChars(const struct gevrRomLayout *L)
{
	uint32_t i, n;

	if (!L->mpchars || !L->mpcharcount) {
		return;
	}
	n = L->mpcharcount < (uint32_t)gevrMpCharRows ? L->mpcharcount : (uint32_t)gevrMpCharRows;
	if (!atVram(L->mpchars, 12u * n)) {
		sysLogHackData("%s multiplayer characters are not at %08X", L->name, L->mpchars);
		return;
	}
	for (i = 0; i < n; i++) {
		const uint8_t *r = atVram(L->mpchars + 12u * i, 12);

		mp_chr_setup[i].text_preset = be16at(r);
		mp_chr_setup[i].gender = r[2];
		mp_chr_setup[i].select_photo = r[3];
		mp_chr_setup[i].body = (s16)be16at(r + 4);
		mp_chr_setup[i].head = (s16)be16at(r + 6);
		mp_chr_setup[i].pov = bef32(r + 8);
	}
	sysLogPrintf(LOG_NOTE, "rom: %u of its %u multiplayer characters", n, (unsigned)L->mpcharcount);
}

static void installMemStrings(const struct gevrRomLayout *L)
{
	/* Mario Characters gives every level a solo and a multiplayer row, moved (L->memstrings) */
	const uint32_t at = L->memstrings ? L->memstrings : GEVR_MEMSTRINGS_AT;
	uint32_t i, rows = hackRows(at, 8, GEVR_MEMSTRING_ROWS);

	g_MemStringCount = 0;
	for (i = 0; i < rows; i++) {
		const uint8_t *p = atVram(at + 8u * i, 8);
		const char *s = vramString(be32at(p + 4));

		if (!*s) {
			sysLogHackData("memory string %u unreadable; stages keep GoldenEye's", i);
			return;
		}
		g_MemStrings[i].id = (s32)be32at(p);
		copyText(g_MemStrings[i].text, sizeof g_MemStrings[i].text, s);
	}
	g_MemStringCount = rows;
	sysLogPrintf(LOG_NOTE, "rom: %u stage memory strings from the hack", rows);
}

/* boss.c's lookup on the hack's rows: the multiplayer row (stage + 400) first, then the stage, then the default */
const char *gevrRomStageMemString(int stage, int multi)
{
	uint32_t i;

	if (!gevrRomIsVariant() || !g_MemStringCount) {
		return NULL;
	}
	for (i = 0; multi && i < g_MemStringCount; i++) {
		if (g_MemStrings[i].id == stage + 400) {
			return g_MemStrings[i].text;
		}
	}
	for (i = 0; i < g_MemStringCount; i++) {
		if (g_MemStrings[i].id == stage) {
			return g_MemStrings[i].text;
		}
	}
	return g_MemStrings[g_MemStringCount - 1].text;
}

/* a table of the hack's animation records, to its 0 */
static int readAnimTable(uint32_t at, uint32_t *dst, int cap)
{
	int n = 0;

	while (n < cap) {
		const uint8_t *p = atVram(at + 4u * (uint32_t)n, 4);

		if (!p || be32at(p) == 0) {
			break;
		}
		dst[n++] = be32at(p);
	}
	if (n == cap) {
		const uint8_t *p = atVram(at + 4u * (uint32_t)n, 4);

		if (p && be32at(p) != 0) {
			/* the scripts' ids past the cap find no animation: initanitable.c's guard skips them */
			sysLogHackData("the animation table at 0x%08X runs past %d records; the rest are not bound",
					at, cap);
		}
	}
	return n;
}

static void installAnimTables(const struct gevrRomLayout *L)
{
	g_AnimCount1 = readAnimTable(L->animtable1 ? L->animtable1 : GEVR_ANIM_TABLE1_AT, g_AnimTable1, GEVR_ANIM_TABLE1_CAP);
	g_AnimCount2 = readAnimTable(L->animtable2 ? L->animtable2 : GEVR_ANIM_TABLE2_AT, g_AnimTable2, GEVR_ANIM_TABLE2_CAP);
	sysLogPrintf(LOG_NOTE, "rom: %d guard and %d aircraft animation records from the hack", g_AnimCount1, g_AnimCount2);
}

int gevrRomAnimTables(const uint32_t **ptrs1, int *count1, const uint32_t **ptrs2, int *count2)
{
	if (!gevrRomIsVariant() || g_AnimCount1 == 0) {
		return 0;
	}
	*ptrs1 = g_AnimTable1;
	*count1 = g_AnimCount1;
	*ptrs2 = g_AnimTable2;
	*count2 = g_AnimCount2;
	return 1;
}

/*
 * bheadUpdatePos's (1 - 0.93): GoldenEye's 0.07, Mario Characters' 0.055,
 * which its scripts set ("POV Height") to lower or raise the view.
 */
#define GEVR_HEADPOS_AT 0x800552fcu
float g_GevrHeadPosOut = -1.0f;

/*
 * A Footsteps campaign's scripts write the cartridge's memory
 * (gevr_footsteps.c): the window is that memory, from its data segment to the
 * end of its Expansion Pak pieces. A string the binder's tables point at
 * changes in place; a value it copied into a host table is read again below.
 */
/* The window's length from GEVR_DATA_VRAM (the PC input script's windowdump), 0 with no hack bound. */
uint32_t gevrRomWindowLength(void)
{
	return g_Window.bytes ? g_Window.len : 0;
}

uint8_t *gevrRomWindowBytes(uint32_t vram, uint32_t need)
{
	if (!gevrRomIsVariant() || !g_Window.bytes) {
		return NULL;
	}
	return (uint8_t *)gevrRomDataBytes(&g_Window, vram, need);
}

static int touches(uint32_t vram, uint32_t len, uint32_t at, uint32_t size)
{
	return vram < at + size && at < vram + len;
}

/* one character row again: its header, file, scale, eye height and flags */
static void refreshCharacter(const struct gevrRomLayout *L, uint32_t i)
{
	const uint8_t *row = atVram(L->chrs + 20u * i, 20);
	struct ChrModelFileRecord *r = &c_item_entries[i];
	struct ModelFileHeader h;
	uint32_t flags;

	if (!row || !r->header) {
		return;
	}
	memset(&h, 0, sizeof(h));
	if (readHeader(be32at(row), &h)) {
		r->header->Skeleton = h.Skeleton;
		r->header->numSwitches = h.numSwitches;
		r->header->numMatrices = h.numMatrices;
		r->header->BoundingVolumeRadius = h.BoundingVolumeRadius;
		r->header->numRecords = h.numRecords;
		r->header->numtextures = h.numtextures;
	}
	flags = be32at(row + 16);
	r->filename = (char *)vramString(be32at(row + 4));
	r->scale = bef32(row + 8);
	r->pov = bef32(row + 12);
	r->isMale = (u8)((flags >> 24) & 1u);
	r->hasHead = (u8)((flags >> 16) & 1u);
}

void gevrRomWindowChanged(uint32_t vram, uint32_t len)
{
	const struct gevrRomLayout *L = gevrRomActiveLayout();
	unsigned parts = 0;
	uint32_t i;

	if (!L->footsteps || !gevrRomIsVariant() || !g_Window.bytes || !len) {
		return;
	}
	if (L->numchrs && touches(vram, len, L->chrs, 20u * L->numchrs)) {
		for (i = 0; i < L->numchrs; i++) {
			if (touches(vram, len, L->chrs + 20u * i, 20)) {
				refreshCharacter(L, i);
			}
		}
	}
	if (touches(vram, len, GEVR_FOLDER_AT, GEVR_FOLDER_ROW * GEVR_FOLDER_CAP)) {
		installFolder();
	}
	if (touches(vram, len, GEVR_CAST_AT, 20u * GEVR_CAST_CAP)) {
		readCastTable(L);
	}
	if (L->hats && touches(vram, len, L->hats, 24u * 6u * L->hatcount)) {
		installHats(L);
	}
	if (touches(vram, len, GEVR_HEADPOS_AT, 4)) {
		g_GevrHeadPosOut = bef32(atVram(GEVR_HEADPOS_AT, 4));
	}
	parts |= touches(vram, len, GEVR_LEVELINFO_AT, 24u * GEVR_LEVELINFO_ROWS) ? GEVR_LT_LEVELS : 0;
	parts |= touches(vram, len, GEVR_SETUPNAMES_AT, 4u * GEVR_SETUPNAMES_ROWS) ? GEVR_LT_SETUPS : 0;
	parts |= touches(vram, len, GEVR_FOG_AT, GEVR_FOG_ROW * 64u) ? GEVR_LT_FOG : 0;
	parts |= touches(vram, len, GEVR_MUSIC_AT, 8u * (uint32_t)gevrMusicRowsMax) ? GEVR_LT_MUSIC : 0;
	parts |= L->randomtracks && touches(vram, len, L->randomtracks, 2u * (uint32_t)gevrRandomTracksMax)
			? GEVR_LT_MUSIC : 0;
	parts |= touches(vram, len, GEVR_TARGETTIMES_AT, 6u * 20u) ? GEVR_LT_TIMES : 0;
	if (parts) {
		installLevelTables(L, parts);
	}
}

int gevrRomApplyVariant(const uint8_t *rom, uint32_t romLen)
{
	const struct gevrRomLayout *L = gevrRomActiveLayout();
	unsigned char *inflated = NULL;
	unsigned int inflatedLen = 0;
	int ok = 0;
	unsigned int cap;

	g_FileRowCount = 0;
	g_MemStringCount = 0;
	g_AnimCount1 = g_AnimCount2 = 0;
	g_CastCount = 0;
	g_HasLangBanks = 0;
	clearLamps();
	gevrRomClearItemMap();
	if (!rom || !L || !L->variant || romLen < GEVR_DATA_ROM + 3) {
		return 0;
	}
	for (cap = 2u * 1024u * 1024u; cap <= 8u * 1024u * 1024u; cap *= 2u) {
		free(inflated);
		inflated = (unsigned char *)malloc(cap);
		if (!inflated) {
			return 0;
		}
		if (gevrInflate1172(rom + GEVR_DATA_ROM, romLen - GEVR_DATA_ROM,
				inflated, cap, &inflatedLen) == 0) {
			break;
		}
		inflatedLen = 0;
	}
	if (!inflatedLen) {
		sysLogHackData("%s data segment did not inflate", L->name);
		free(inflated);
		return 0;
	}
	gevrRomDataFree(&g_Window);
	if (!gevrRomDataMount(&g_Window, inflated, inflatedLen, rom, romLen, L)) {
		sysLogHackData("%s expansion pieces did not fit", L->name);
		free(inflated);
		return 0;
	}
	free(inflated);
	inflated = NULL;
	if (!readCastTable(L)) {
		gevrRomDataFree(&g_Window);
		return 0;
	}
	readWatchClock(rom, romLen);

	{
		struct image_entry *savedTex = g_Textures;
		s32 savedCount = gevrTextureCount();
		struct ChrModelFileRecord *savedChr = c_item_entries;
		struct ItemModelFileRecord *savedProps = PitemZ_entries;
		ExplosionDetailsRecord *savedBlast = object_explosion_details;
		s32 savedPropCount = g_GevrPropCount;
		s32 savedChrCount = g_GevrChrCount;

		g_FileRowCount = gevrRomParseFiles(g_Window.bytes, g_Window.len, g_FileRows, GEVR_FILE_ROWS);
		g_FileRomLen = romLen;
		/*
		 * The file table and the hand items' compiled headers are written
		 * last, so a failure here leaves both retail.
		 */
		if (g_FileRowCount < 3 || !installImages(L, rom, romLen) || !installCharacters(L) || !installProps(L)
				|| !installItemHeaders()) {
			if (g_Textures != savedTex) {
				struct image_entry *hack = g_Textures;

				gevrTextureUse(savedTex, savedCount);
				free(hack);
			}
			if (c_item_entries != savedChr && c_item_entries) {
				struct ModelFileHeader *headers = c_item_entries[0].header;

				free(c_item_entries);
				free(headers);
				c_item_entries = savedChr;
				g_GevrChrCount = savedChrCount;
			}
			if (PitemZ_entries != savedProps) {
				free(PitemZ_entries[0].header);
				free(PitemZ_entries);
				free(object_explosion_details);
				PitemZ_entries = savedProps;
				object_explosion_details = savedBlast;
				g_GevrPropCount = savedPropCount;
			}
			clearLamps();
			sysLogHackData("%s tables did not bind", L->name);
			g_FileRowCount = 0;
			gevrRomDataFree(&g_Window);
			gevrRomClearItemMap();
			return 0;
		}
	}
	gevrRomRebindVariantFiles();
	installFolder();
	installItems();
	installItemStats();
	installHeadPools(L, rom, romLen);
	installLangBanks(rom, romLen);
	installHats(L);
	installLevelTables(L, GEVR_LT_ALL);
	g_GevrHeadPosOut = -1.0f;
	if (L->footsteps && atVram(GEVR_HEADPOS_AT, 4)) {
		g_GevrHeadPosOut = bef32(atVram(GEVR_HEADPOS_AT, 4));
	}
	installMemStrings(L);
	installMpChars(L);
	installAnimTables(L);
	ok = 1;
	sysLogPrintf(LOG_NOTE, "rom: %s ready (%u bytes)", L->name, romLen);
	return ok;
}
