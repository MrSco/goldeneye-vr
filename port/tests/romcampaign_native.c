/*
 * Runs gevr_romcampaign.c's binder on a real hack ROM, against stand-ins for
 * the engine tables it writes, and prints what it bound. test_romcampaign.py
 * decodes the same ROM on its own and compares. No ROM data is kept here.
 *
 * usage: romcampaign_native <hack.z64> <campaign 1-4>
 *
 * It also rebuilds the hack's animation segment (gevr_romswap.c) from the
 * tables the binder read, and checks every one of GoldenEye's records there
 * against the hack's own: anim_tables.h holds GoldenEye's
 * animation_table_ptrs1/2, written by test_romcampaign.py from initanitable.c.
 */
#include <ultra64.h>
#include <bondtypes.h>
#include <bondconstants.h>
#include "chrobjdata.h"
#include "image.h"
#include "front.h"
#include "gun.h"
#include "propobj.h"
#include "bg.h"
#include "bgfog.h"
#include "ob.h"
#include "gevr_romlayout.h"
#include "gevr_romcheck.h"
#include "gevr_romswap.h"
#ifdef GEVR_TEST_ROMPACK
#include "gevr_modpack.h"
int VrCampaign;
char VrCampaignMod[GEVR_MOD_ID_MAX + 1];
#endif
#include <assets/animationtable_data.h>
#include "anim_tables.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* --- what the binder writes, shaped as the game's ------------------------- */

fileentry file_resource_table[1024];
resource_lookup_data_entry resource_lookup_data_array[1024];
s32 file_entry_max = 727; /* GoldenEye (US)'s table */
const s32 gevrFileSlots = 736; /* ob.c's OBJ_INDEX_MAX */
u8 *g_RomFile;
u32 g_RomFileSize;

static struct ModelFileHeader s_itemHeaders[ITEM_IDS_MAX];
GunModelFileRecord gitem_structs[ITEM_IDS_MAX];

static struct ChrModelFileRecord s_retailChrs[2];
struct ChrModelFileRecord *c_item_entries = s_retailChrs;
static struct ItemModelFileRecord s_retailProps[2];
struct ItemModelFileRecord *PitemZ_entries = s_retailProps;
static ExplosionDetailsRecord s_retailBlast[2];
ExplosionDetailsRecord *object_explosion_details = s_retailBlast;
s32 g_GevrPropCount = 1;
s32 g_GevrChrCount = 1;

static struct image_entry s_retailImages[2] = { { 0 }, { 0, 0, 0xffff } };
struct image_entry *g_Textures = s_retailImages;
static s32 s_textureCount = 1;
s32 gevrTextureCount(void) { return s_textureCount; }
void gevrTextureUse(struct image_entry *entries, s32 count) { g_Textures = entries; s_textureCount = count; }

struct mission_folder_setup mission_folder_setup_entries[48];
struct MP_selectable_chars mp_chr_setup[64];   /* front.c's, GoldenEye's 64 */
const s32 gevrMpCharRows = 64;
s16 solo_target_time_array[20][3];

/* bg.c's row order */
static const s32 s_levelIds[38] = {
	LEVELID_BUNKER1, LEVELID_SILO, LEVELID_STATUE, LEVELID_CONTROL, LEVELID_ARCHIVES, LEVELID_TRAIN,
	LEVELID_FRIGATE, LEVELID_BUNKER2, LEVELID_AZTEC, LEVELID_STREETS, LEVELID_DEPOT, LEVELID_COMPLEX,
	LEVELID_EGYPT, LEVELID_DAM, LEVELID_FACILITY, LEVELID_RUNWAY, LEVELID_SURFACE, LEVELID_JUNGLE,
	LEVELID_TEMPLE, LEVELID_CAVERNS, LEVELID_CITADEL, LEVELID_CRADLE, LEVELID_SHO, LEVELID_SURFACE2,
	LEVELID_ELD, LEVELID_BASEMENT, LEVELID_STACK, LEVELID_LUE, LEVELID_LIBRARY, LEVELID_RIT,
	LEVELID_CAVES, LEVELID_EAR, LEVELID_LEE, LEVELID_LIP, LEVELID_CUBA, LEVELID_WAX, LEVELID_PAM, LEVELID_MAX,
};
struct levelentry levelinfotable[38];
char *setup_text_pointers[59];
/*
 * Shaped as the game's (bgfog.c, music_0D2720.c): rows, then the end row the
 * binder finds, then CANARY rows it must never touch.
 */
#define CANARY 4
EnvironmentRecord fog_tables[48 + CANARY];          /* GoldenEye's 47 and the end row */
EnvironmentFoglessRecord fog_tables2[4 + CANARY];   /* 3 and the end row */
/* music_0D2720.c's room under GEVR: GoldenEye's 23 rows and 43 tracks, spares, the end rows */
#define MUSIC_ROWS 48
#define RANDOM_ROWS 64
struct gevrTestMusicRow { s16 stage_id, main_music, bg_sound, xtrack; } music_setup_entries[MUSIC_ROWS + CANARY];
s16 random_tracks[RANDOM_ROWS + CANARY];
const int gevrMusicRowsMax = MUSIC_ROWS, gevrRandomTracksMax = RANDOM_ROWS;

struct ModelFileHeader cartridge_header, cartrifle_header, cartblue_header, cartshell_header;

struct ModelSkeleton skeleton_cctv, skeleton_console_one_screen, skeleton_console_four_screen,
	skeleton_tv_holder, skeleton_rotating_stuff, skeleton_eyelid_door, skeleton_iris_door,
	skeleton_walletbond, skeleton_car, skeleton_flying, skeleton_door, skeleton_tank, skeleton_hat,
	skeleton_standard_object, skeleton_prop_weapon, skeleton_suit_lf_hand, skeleton_standard_gun,
	skeleton_gun_revolver, skeleton_gun_kf7, skeleton_g_weapon, skeleton_guard;

static const struct { struct ModelSkeleton *s; const char *name; } s_skeletonNames[] = {
	{ &skeleton_cctv, "cctv" }, { &skeleton_console_one_screen, "console_one_screen" },
	{ &skeleton_console_four_screen, "console_four_screen" }, { &skeleton_tv_holder, "tv_holder" },
	{ &skeleton_rotating_stuff, "rotating_stuff" }, { &skeleton_eyelid_door, "eyelid_door" },
	{ &skeleton_iris_door, "iris_door" }, { &skeleton_walletbond, "walletbond" }, { &skeleton_car, "car" },
	{ &skeleton_flying, "flying" }, { &skeleton_door, "door" }, { &skeleton_tank, "tank" },
	{ &skeleton_hat, "hat" }, { &skeleton_standard_object, "standard_object" },
	{ &skeleton_prop_weapon, "prop_weapon" }, { &skeleton_suit_lf_hand, "suit_lf_hand" },
	{ &skeleton_standard_gun, "standard_gun" }, { &skeleton_gun_revolver, "gun_revolver" },
	{ &skeleton_gun_kf7, "gun_kf7" }, { &skeleton_g_weapon, "g_weapon" }, { &skeleton_guard, "guard" },
};

void sysFatalError(const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
	abort();
}

void *mempAllocBytesInBank(u32 bytes, u8 bank)
{
	(void)bank;
	return calloc(1, bytes);
}

static uint32_t animBe32(const u8 *p) { return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]; }
static uint16_t animBe16(const u8 *p) { return (uint16_t)((p[0] << 8) | p[1]); }

/* the hack's animation records, at GoldenEye's offsets in the rebuilt segment */
static void animCheck(const u8 *rom, uint32_t romLen)
{
	static u32 ge[512], hk[512];
	const struct gevrRomLayout *L = gevrRomActiveLayout();
	const uint32_t *h1, *h2;
	int n1, n2, i, count = 0, moved = 0, ok = 0, bad = 0, appended = 0;
	u32 size = 0, segLen;
	u8 *seg;

	if (!gevrRomAnimTables(&h1, &n1, &h2, &n2)) {
		printf("animtables none\n");
		return;
	}
	for (i = 0; s_geAnim1[i] && i < n1; i++, count++) {
		ge[count] = s_geAnim1[i];
		hk[count] = h1[i];
		moved += ge[count] != hk[count];
	}
	for (i = 0; s_geAnim2[i] && i < n2; i++, count++) {
		ge[count] = s_geAnim2[i];
		hk[count] = h2[i];
		moved += ge[count] != hk[count];
	}
	/* the hack's animations past GoldenEye's (Mario Characters' three), kept where its bytes have them */
	for (i = (int)(sizeof(s_geAnim1) / 4) - 1; i < n1; i++, count++) {
		ge[count] = GEVR_ANIM_APPEND;
		hk[count] = h1[i];
		moved++;
		appended++;
	}
	printf("animtables %d %d %d %d moved %d\n", n1, n2, (int)(sizeof(s_geAnim1) / 4) - 1,
			(int)(sizeof(s_geAnim2) / 4) - 1, moved);
	if (!moved || !L || L->globalimages <= L->animdata || L->globalimages > romLen) {
		return;
	}
	segLen = L->globalimages - L->animdata;
	seg = gevrRomRebuildAnimationData(rom + L->animdata, segLen, ge, hk, (u32)count, &size);
	if (!seg) {
		printf("anim rebuild failed\n");
		return;
	}
	for (i = 0; i < count; i++) {
		const u8 *raw = rom + L->animdata + hk[i];
		const ModelAnimation *a;
		const ModelAnimBitField *d;
		uint32_t rawDesc;
		int k, good;

		if (ge[i] <= 1 || hk[i] <= 1) {
			continue;
		}
		a = (const ModelAnimation *)(seg + ge[i]);
		rawDesc = animBe32(raw + 8);
		good = a->address == (s32)animBe32(raw) && a->unk04 == animBe16(raw + 4) && a->unk06 == raw[6]
			&& a->unk07 == raw[7] && a->unk0C == animBe16(raw + 12) && a->unk0E == animBe16(raw + 14)
			&& a->bitDescriptors + 0x18 == a->bitStream && a->bitStream <= size
			&& rawDesc + 0x18 == animBe32(raw + 16) && rawDesc + 0x18 <= segLen;
		d = good ? (const ModelAnimBitField *)(seg + a->bitDescriptors) : NULL;
		for (k = 0; good && k < 4; k++) {
			const u8 *rd = rom + L->animdata + rawDesc + 6 * k;

			good = d[k].bitOffset == animBe16(rd) && d[k].bitCount == rd[2] && d[k].valueOffset == animBe16(rd + 4);
		}
		if (good) {
			ok++;
		} else {
			bad++;
			printf("animbad %d ge 0x%X hack 0x%X\n", i, ge[i], hk[i]);
		}
	}
	printf("anim %d %d\n", ok, bad);
	printf("animappend %d\n", appended);
	free(seg);
}

static const char *skeletonName(const struct ModelSkeleton *s)
{
	size_t i;

	if (!s) {
		return "none";
	}
	for (i = 0; i < sizeof(s_skeletonNames) / sizeof(s_skeletonNames[0]); i++) {
		if (s_skeletonNames[i].s == s) {
			return s_skeletonNames[i].name;
		}
	}
	return "?";
}

void sysLogPrintf(s32 level, const char *fmt, ...)
{
	va_list ap;

	(void)level;
	va_start(ap, fmt);
	fputs("log ", stdout);
	vprintf(fmt, ap);
	fputc('\n', stdout);
	va_end(ap);
}

/* GoldenEye's hand-item files at their US items (ITEM_FIST..ITEM_TASER), and the watch arm */
static const char *const s_gunFiles[32] = {
	NULL, "GfistZ", "GknifeZ", "GthrowknifeZ", "GwppkZ", "GwppksilZ", "Gtt33Z", "GskorpionZ",
	"Gak47Z", "GuziZ", "Gmp5kZ", "Gmp5ksilZ", "GspectreZ", "Gm16Z", "Gfnp90Z", "GshotgunZ",
	"GautoshotZ", "GsniperrifleZ", "GrugerZ", "GgoldengunZ", "GsilverwppkZ", "GgoldwppkZ", "GlaserZ", "GwatchlaserZ",
	"GgrenadelaunchZ", "GrocketlaunchZ", "GgrenadeZ", "GtimedmineZ", "GproximitymineZ", "GremotemineZ", "GtriggerZ", "GtaserZ",
};
static WeaponStats s_stats[32];

static void header(const char *what, int i, const struct ModelFileHeader *h)
{
	printf("%s %d %s %d %d %d %d\n", what, i, skeletonName(h->Skeleton),
			h->numSwitches, h->numMatrices, h->numRecords, h->numtextures);
}

int main(int argc, char **argv)
{
	FILE *f;
	long size;
	u8 *rom;
	int i;

	if (argc < 3 || !(f = fopen(argv[1], "rb"))) {
		return 2;
	}
	fseek(f, 0, SEEK_END);
	size = ftell(f);
	fseek(f, 0, SEEK_SET);
	rom = (u8 *)malloc((size_t)size);
	if (!rom || fread(rom, 1, (size_t)size, f) != (size_t)size) {
		return 2;
	}
	fclose(f);

	for (i = 0; i < 38; i++) {
		levelinfotable[i].levelID = s_levelIds[i];
		levelinfotable[i].bg_seg_filename = (void *)"retail";
		levelinfotable[i].bg_stan_filename = (void *)"retail";
	}
	for (i = 0; i < 59; i++) {
		setup_text_pointers[i] = "retail";
	}
	for (i = 0; i < 47; i++) {
		fog_tables[i].Id = 1;
	}
	for (i = 0; i < 3; i++) {
		fog_tables2[i].Id = 1;
	}
	for (i = 0; i < 23; i++) {
		music_setup_entries[i].stage_id = 1;
	}
	for (i = 0; i < 43; i++) {
		random_tracks[i] = 1;
	}
	for (i = 0; i < CANARY; i++) {
		fog_tables[48 + i].Id = 0x7777;
		fog_tables2[4 + i].Id = 0x7777;
		music_setup_entries[MUSIC_ROWS + i].stage_id = 0x777;
		random_tracks[RANDOM_ROWS + i] = 0x777;
	}
	for (i = 1; i < 32; i++) {
		gitem_structs[i].item_header = &s_itemHeaders[i];
		gitem_structs[i].item_file_name = (char *)s_gunFiles[i];
		gitem_structs[i].item_weapon_stats = &s_stats[i];
	}
	gitem_structs[ITEM_SUIT_LF_HAND].item_header = &s_itemHeaders[ITEM_SUIT_LF_HAND];
	gitem_structs[ITEM_SUIT_LF_HAND].item_file_name = "Csuit_lf_handZ";

	gevrRomNormaliseOrder(rom, (unsigned int)size);
	gevrRomCampaignSet(atoi(argv[2]));
#ifdef GEVR_TEST_ROMPACK
	if (argc > 3) {
		/* a "rom" mod pack's rom/layout.json (gevr_modpack.c), standing in for GoldenEye's row */
		static struct gevrRomLayout packLayout;
		static gevrModRomFacts facts;
		char why[256] = "";
		long n;
		char *json;
		FILE *jf = fopen(argv[3], "rb");

		if (!jf) {
			return 2;
		}
		fseek(jf, 0, SEEK_END);
		n = ftell(jf);
		fseek(jf, 0, SEEK_SET);
		json = (char *)malloc((size_t)n + 1);
		if (!json || fread(json, 1, (size_t)n, jf) != (size_t)n) {
			return 2;
		}
		fclose(jf);
		printf("pack %d %s\n", gevrModParseRomLayout(json, (size_t)n, &packLayout, &facts, why, sizeof(why)),
				why[0] ? why : "ok");
		gevrRomUsePackLayout(&packLayout);
		printf("match %s\n", gevrRomLayoutHeaderOk(&packLayout, rom, (uint32_t)size) ? "yes" : "no");
	} else
#endif
	printf("match %s\n", gevrRomLayoutMatchHeader(rom, (uint32_t)size) == gevrRomActiveLayout() ? "yes" : "no");
	g_RomFile = rom;
	g_RomFileSize = (u32)size;
	printf("apply %d\n", gevrRomApplyVariant(rom, (uint32_t)size));
	/* obInit's rebind (ob.c) must keep the hack's rows */
	printf("rebind %d\n", gevrRomRebindVariantFiles());
	printf("watch %d\n", gevrRomWatchReversed());
	animCheck(rom, (uint32_t)size);
	printf("rarelogo %u\n", gevrRomActiveLayout() ? gevrRomActiveLayout()->rarelogo : 0);

	printf("images %d\n", gevrTextureCount());
	for (i = 0; i < gevrTextureCount(); i++) {
		if (g_Textures[i].flag3 || g_Textures[i].flag4 || g_Textures[i].flag5 || g_Textures[i].flag6) {
			printf("detail %d %x%x%x%x\n", i, g_Textures[i].flag3, g_Textures[i].flag4, g_Textures[i].flag5,
				g_Textures[i].flag6);
		}
	}
	for (i = 0; c_item_entries[i].header; i++) {
		header("chr", i, c_item_entries[i].header);
		printf("chrname %d %s\n", i, c_item_entries[i].filename);
	}
	printf("props %d\n", g_GevrPropCount);
	for (i = 0; i < g_GevrPropCount; i++) {
		header("prop", i, PitemZ_entries[i].header);
		printf("propname %d %s\n", i, PitemZ_entries[i].filename);
		printf("blast %d %d %d %d\n", i, object_explosion_details[i].TypeID,
				object_explosion_details[i].Seed[0], object_explosion_details[i].Seed[5]);
	}
	for (i = 1; i < ITEM_IDS_MAX; i++) {
		if (gitem_structs[i].item_header) {
			header("item", i, gitem_structs[i].item_header);
			printf("itemname %d %s\n", i, gitem_structs[i].item_file_name);
		}
	}
	{
		int first = 0, count = 0;
		const struct headHat *hats = gevrRomHeadHats(&first, &count);

		printf("hats %d %d\n", hats ? first : -1, hats ? count : 0);
		for (i = 0; hats && i < count * 6; i++) {
			printf("hat %d %.4f %.4f %.4f %.4f %.4f %.4f\n", i, hats[i].xoffset, hats[i].yoffset,
					hats[i].zoffset, hats[i].xsize, hats[i].ysize, hats[i].zsize);
		}
	}
	/* the head pools (Goldfinger's, Mario Characters' four): a fixed seed, its level init, then picks */
	{
		extern u64 g_randomSeed;

		g_randomSeed = 0x0123456789ABCDEFULL;
		printf("poolinit %d\n", gevrRomHeadPoolsLevelInit());
		for (i = 0; i < 32; i++) {
			const int head = -1 - ((i >> 1) & 3);

			printf("pick %d %d %d %d\n", i, i & 1, head, gevrRomChooseHead(i & 1, head));
		}
	}
	for (i = 1; i < 32; i++) {
		printf("host %d %d\n", i, gevrRomItemHost(i));
	}
	for (i = 1; i < 32; i++) {
		const WeaponStats *s = &s_stats[i];
		const struct ModelFileHeader *c = s->ptr_cartridge_struct;

		printf("stats %d %d %d %d %d %d %d %s %.3f %.3f %.3f %d %.3f %.3f %u\n", i, s->AmmoType, s->MagSize,
				s->AutomaticFiringRate, s->SingleFiringRate, s->ObjectsShootThrough, s->Sound,
				c == &cartridge_header ? "cartridge" : c == &cartrifle_header ? "cartrifle"
				: c == &cartblue_header ? "cartblue" : c == &cartshell_header ? "cartshell" : "none",
				s->DestructionAmount, s->Inaccuracy, s->Zoom, s->RecoilSpeed, s->RecoilBack, s->ForceOfImpact,
				(unsigned)s->BitFlags);
	}
	for (i = 1; i < file_entry_max; i++) {
		if (file_resource_table[i].hw_address) {
			printf("file %d %s %ld %u\n", i, file_resource_table[i].filename,
					(long)(file_resource_table[i].hw_address - rom), resource_lookup_data_array[i].rom_size);
		}
	}
	for (i = 0; i < 38; i++) {
		printf("level %d %s %s %.6f %.6f %.6f\n", levelinfotable[i].levelID,
				(const char *)levelinfotable[i].bg_seg_filename, (const char *)levelinfotable[i].bg_stan_filename,
				levelinfotable[i].levelscale, levelinfotable[i].visibility, levelinfotable[i].unknownfloat);
	}
	for (i = 0; i < 59; i++) {
		printf("setupname %d %s\n", i, setup_text_pointers[i] ? setup_text_pointers[i] : "-");
	}
	for (i = 0; i < 48; i++) {
		const EnvironmentRecord *r = &fog_tables[i];

		printf("fog %d %u %.3f %.3f %.3f %.3f %u %d %d %d %d %d %.3f %d %d %.3f %d %.3f\n", i, (unsigned)r->Id,
				r->Visibility.BlendMultiplier, r->Visibility.FarFog, r->Visibility.Nfd.NearFog,
				r->Visibility.MinVisrange, (unsigned)r->Visibility.Intensity, r->Fog.FarIntensity,
				r->Sky.Red, r->Sky.Green, r->Sky.Blue, r->Sky.Clouds, r->Sky.CloudRepeat, r->Sky.SkyImageId,
				r->Sky.IsWater, r->Sky.WaterRepeat, r->Sky.WaterImageId, r->Sky.WaterConcavity);
	}
	for (i = 0; i < 4; i++) {
		const EnvironmentFoglessRecord *r = &fog_tables2[i];

		printf("fogless %d %u %d %d %d %d %.3f %d %.3f\n", i, (unsigned)r->Id, r->Red, r->Green, r->Blue,
				r->Clouds, r->CloudRepeat, r->IsWater, r->WaterRepeat);
	}
	for (i = 0; i < MUSIC_ROWS; i++) {
		printf("music %d %d %d %d %d\n", i, music_setup_entries[i].stage_id, music_setup_entries[i].main_music,
				music_setup_entries[i].bg_sound, music_setup_entries[i].xtrack);
	}
	{
		int intact = 1;

		for (i = 0; i < CANARY; i++) {
			intact &= fog_tables[48 + i].Id == 0x7777 && fog_tables2[4 + i].Id == 0x7777
				&& music_setup_entries[MUSIC_ROWS + i].stage_id == 0x777 && random_tracks[RANDOM_ROWS + i] == 0x777;
		}
		printf("canaries %d\n", intact);
	}
	for (i = 0; i < RANDOM_ROWS; i++) {
		printf("random %d %d\n", i, random_tracks[i]);
	}
	for (i = 0; i < 20; i++) {
		printf("times %d %d %d %d\n", i, solo_target_time_array[i][0], solo_target_time_array[i][1],
				solo_target_time_array[i][2]);
	}
	for (i = 0; mission_folder_setup_entries[i].folder_text_preset; i++) {
		printf("folder %d %s %d %d %d\n", i, mission_folder_setup_entries[i].string_ptr,
				mission_folder_setup_entries[i].stage_id, mission_folder_setup_entries[i].type,
				mission_folder_setup_entries[i].mission_num);
	}
	for (i = 0; i < gevrTextureCount() + 2; i++) {
		if (gevrRomImageIsLamp(i) != 0) {
			printf("lamp %d %d\n", i, gevrRomImageIsLamp(i));
		}
	}
	/* every level, the title, a stage with no row (the default) and two multiplayer lookups */
	for (i = 0; i < 38 + 4; i++) {
		static const int extra[4][2] = { { LEVELID_TITLE, 0 }, { 0x7f, 0 }, { LEVELID_BUNKER1, 1 }, { LEVELID_DAM, 1 } };
		int stage = i < 38 ? s_levelIds[i] : extra[i - 38][0];
		int multi = i < 38 ? 0 : extra[i - 38][1];
		const char *s = gevrRomStageMemString(stage, multi);

		printf("memstr %d %d %s\n", stage, multi, s ? s : "NULL");
	}
	for (i = 0; i < 64; i++) {
		printf("langbank %d %d\n", i, gevrRomLangBank(i));
	}
	for (i = 0; i < 64; i++) {
		printf("mpchar %d %u %u %u %d %d %.5f\n", i, mp_chr_setup[i].text_preset, mp_chr_setup[i].gender,
				mp_chr_setup[i].select_photo, mp_chr_setup[i].body, mp_chr_setup[i].head, mp_chr_setup[i].pov);
	}
	return 0;
}
