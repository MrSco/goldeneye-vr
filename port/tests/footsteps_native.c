/*
 * The Footsteps patch's script commands (src/game/gevr_footsteps.c) on a
 * real Mario Characters V3.17 cartridge: romcampaign_native.c binds it,
 * then this runs commands from its own level scripts and prints what they
 * changed in the port's tables. test_footsteps.py checks the lines after
 * "== footsteps". No ROM data is kept here.
 *
 * usage: footsteps_native <mario.z64> 4 <commands.txt>
 *   commands.txt: every 2B command of its setups, "<hex byte> <PRINT text>" a line
 */
#define main romcampaign_main
#include "romcampaign_native.c"
#undef main

#include "bondview.h"
#include "cheat.h"
#include "objective_status.h"
#include "gevr_footsteps.h"
#include "chrai.h"
#include "propobj.h"
#include <snd.h>

static struct player s_player;
struct player *g_CurrentPlayer = &s_player;
u8 g_CheatPlayerTextRelated[0x4C];
u8 g_CheatActivated[CHEAT_MAX];
struct objective_entry *objective_ptrs[OBJECTIVES_MAX];
OBJECTIVESTATUS objectiveStatuses[OBJECTIVES_MAX];
u16 mTrack2Vol = 0x7fff;
s32 selected_stage = LEVELID_DAM;
f32 g_GlobalTimerDelta = 1.0f;
s32 g_ClockTimer = 2;
static s32 s_removed, s_killed, s_sounds;

/* what the engine calls in the game, stood in for */
f32 toxic_gas_sound_timer = 5.0f;
s32 activate_gas_sound_timer;
f32 gasTimeToFullOpacity = 3600.0f;
u32 gasDoesDamageFlag = 1;
ALBank *g_musicSfxBufferPtr;
EnvironmentRecord *g_EnvironmentMainp, *g_EnvironmentAltp;
static u8 s_retail0D[] = { 0x04 };   /* stands in for GoldenEye's own list 0x000D: not the cartridge's */
/* as many rows as the game's (chraidata.c): a hack's own global lists bind into the free ones */
AIListRecord g_GlobalAILists[GEVR_GLOBAL_AILISTS_ROWS] = { { (AIRecord *)s_retail0D, 0x0d }, { NULL, 0 } };
const int gevrGlobalAiListsRows = GEVR_GLOBAL_AILISTS_ROWS;

/* A teammate's memory: the game's own global lists, as before any bind. A
 * bind points them into the cartridge's window, which applying the variant
 * again frees (the game applies it once a run; this harness more than once) */
static void freshGlobalLists(void)
{
	g_GlobalAILists[0].ailist = (AIRecord *)s_retail0D;
	g_GlobalAILists[1].ailist = NULL;   /* the rows a bind added go with it */
	g_GlobalAILists[1].ID = 0;
}
CheatInfo g_CheatInfo[17];   /* cheats 1-16 in their rows, as cheat.c has them; the end row */
const s32 gevrCheatInfoCount = 17;

ALSoundState *sndPlaySfx(struct ALBankAlt_s *soundBank, s16 soundIndex, ALSoundState *pendingState)
{
	(void)soundBank;
	(void)soundIndex;
	(void)pendingState;
	s_sounds++;
	return NULL;
}

void chrobjSndCreatePostEventDefault(ALSoundState *state, coord3d *pos)
{
	(void)state;
	(void)pos;
}

void bondinvRemoveItemByID(ITEM_IDS weaponnum)
{
	(void)weaponnum;
	s_removed++;
}

void bondviewKillCurrentPlayer(void)
{
	s_killed++;
}

/* the setup's records (loadobjectmodel.c): one object stands in for each, for Tomorrow Never Dies 64's moves */
static ObjectRecord s_record;
static PropRecord s_recordProp;
static s32 s_recordIndex = -1;

ObjectRecord *setupGetPtrToCommandByIndex(s32 index)
{
	s_record.prop = &s_recordProp;
	s_recordIndex = index;
	return index >= 0 ? &s_record : NULL;
}

static s32 run(u8 arg, const char *text)
{
	u8 cmd[300];

	memset(cmd, 0, sizeof(cmd));
	cmd[0] = 0x2b;
	cmd[1] = arg;
	if (text) {
		cmd[2] = 0xad;
		strncpy((char *)cmd + 3, text, sizeof(cmd) - 4);
	}
	return gevrFootstepsCommand(cmd);
}

static s32 musicX(s32 stage)
{
	s32 i;

	for (i = 0; music_setup_entries[i].stage_id; i++) {
		if (music_setup_entries[i].stage_id == stage) {
			return music_setup_entries[i].xtrack;
		}
	}
	return -1;
}

/* hex text to bytes; returns how many */
static u32 hexBytes(const char *hex, u8 *out, u32 cap)
{
	u32 k = 0;

	while (hex[0] && hex[1] && hex[0] != '\n' && hex[0] != '\r' && k < cap) {
		unsigned v;

		sscanf(hex, "%2x", &v);
		out[k++] = (u8)v;
		hex += 2;
	}
	return k;
}

/*
 * Tomorrow Never Dies 64 (#400): each list of its setups through the binder
 * (gevrRomAiPrepareSetup) as gevr_setup.c gives it them, then its kept hooks run
 * as chrai.c's TRYFindCover runs them. Lines: "S <setup> <file hex>", "R <count>
 * <start>... <end>", "L <list id> <list hex>".
 */
static s32 tndHooks(const char *path)
{
	static char row[0x100000];
	static u8 file[0x40000], list[0x10000];
	static u32 starts[4096];
	struct gevrRomSetupRecords recs = { file, 0, starts, 0 };
	char setup[40] = "";
	FILE *f = fopen(path, "r");
	s32 lists = 0;

	if (!f) {
		return 2;
	}
	while (fgets(row, sizeof(row), f)) {
		if (row[0] == 'S') {
			char *hex;

			sscanf(row + 2, "%39s", setup);
			hex = strchr(row + 2, ' ');
			recs.size = hex ? hexBytes(hex + 1, file, sizeof(file)) : 0;
		} else if (row[0] == 'R') {
			char *end;
			u32 count = (u32)strtoul(row + 2, &end, 10), k;

			for (k = 0; k <= count && k < 4096; k++) {
				starts[k] = (u32)strtoul(end, &end, 10);
			}
			recs.count = count < 4096 ? count : 0;
		} else if (row[0] == 'L') {
			unsigned id;
			char *hex;
			u32 len, at, n;
			s32 gotos = 0;

			if (sscanf(row + 2, "%x", &id) != 1 || !(hex = strchr(row + 2, ' '))) {
				continue;
			}
			len = hexBytes(hex + 1, list, sizeof(list));
			for (at = 0; at < len && (n = gevrRomAiCommandLength(list, len, at)) && list[at] != 0x04; at += n) {
				gotos -= list[at] == 0x00;
			}
			len = gevrRomAiPrepareSetup(list, len, gevrRomAiHooks(), &recs);
			lists++;
			for (at = 0; at < len && (n = gevrRomAiCommandLength(list, len, at)) && list[at] != 0x04; at += n) {
				const char *text = at + 2 < len && list[at + 2] == 0xad ? (const char *)list + at + 3 : "";

				gotos += list[at] == 0x00;
				if (list[at] != 0x2b || (list[at + 1] != 0xfc && list[at + 1] != 0xfe)) {
					continue;
				}
				printf("tnd keep %s %04x %02x %s\n", setup, id, list[at + 1], text);
				if (list[at + 1] == 0xfc) {
					const s32 before = s_removed;

					gevrFootstepsCommand(list + at);
					printf("tnd take %s %d\n", setup, s_removed - before);
				} else if (!strncmp(text, "8007A0B0+P00000870+E", 20)) {
					/* the item it names in Bond's right hand, then a gun that is none of them */
					s32 held, other;

					s_player.hands[0].weaponnum = (ITEM_IDS)strtoul(text + 20, NULL, 16);
					held = gevrFootstepsCommand(list + at);
					s_player.hands[0].weaponnum = ITEM_AK47;
					other = gevrFootstepsCommand(list + at);
					printf("tnd hand %s %.8s %d %d\n", setup, text + 20, held, other);
				} else {
					memset(&s_record.runtime_pos, 0, sizeof(s_record.runtime_pos));
					g_GlobalTimerDelta = 2.0f;
					gevrFootstepsCommand(list + at);
					printf("tnd nudge %s %d %.3f %.3f %.3f\n", setup, s_recordIndex, s_record.runtime_pos.x,
							s_record.runtime_pos.y, s_record.runtime_pos.z);
				}
			}
			/* GotoNexts the binder wrote, for a record check true of the file */
			if (gotos) {
				printf("tnd goto %s %04x %d\n", setup, id, gotos);
			}
		}
	}
	fclose(f);
	printf("tnd lists %d\n", lists);
	return 0;
}

int main(int argc, char **argv)
{
	static struct objective_entry obj;
	FILE *f;
	char line[300];
	s32 n = 0;

	if (romcampaign_main(argc, argv) != 0 || argc < 4) {
		return 1;
	}
	printf("== footsteps\n");
	if (gevrRomAiHooks()) {
		return tndHooks(argv[3]);
	}

	/* "Gun 02 uses Gknife1Z": item 2's file renamed in its data segment, as the item reads it */
	printf("fs item2 %s\n", gitem_structs[2].item_file_name);
	run(0xfe, "800537A0+C6666666A");
	printf("fs item2poked %s\n", gitem_structs[2].item_file_name);
	run(0xfe, "800537A0+C6665315A");
	printf("fs item2back %s\n", gitem_structs[2].item_file_name);

	/* Tiny Mode: its solo slot's scale (character 122, row + 8) */
	run(0xfe, "80703950+C3F080000");
	printf("fs scale122 %.5f\n", c_item_entries[122].scale);
	run(0xfe, "80703950+C3F800000");
	printf("fs scale122back %.4f\n", c_item_entries[122].scale);

	/* POV Height */
	run(0xfe, "800552FC+C3D6147AE");
	printf("fs headpos %.4f\n", g_GevrHeadPosOut);

	/* a cheat's bit copied to its own word, then tested (Play as Luigi: cheat 8) */
	g_CheatActivated[8] = 1;
	run(0xfd, "800696A8++8004E657+C00000001");
	printf("fs luigi %d\n", run(0xfe, "8004E654+E00000001+R07"));
	g_CheatActivated[8] = 0;
	run(0xfd, "800696A8++8004E657+C00000001");
	printf("fs noluigi %d\n", run(0xfe, "8004E654+E00000001+R07"));

	/* Bond's fields through g_CurrentPlayer */
	s_player.bondhealth = 0.5f;
	run(0xfe, "8007A0B0+P000000DC+C3F800000");
	printf("fs health %.3f\n", s_player.bondhealth);
	run(0xfe, "8007A0B0+P0000041C+C00000006");
	printf("fs bondtype %d\n", s_player.bondtype);
	s_player.bondarmour = 0.25f;
	printf("fs armourlow %d\n", run(0xfe, "8007A0B0+P000000E0+L3F000000+R05"));
	run(0xfd, "8007A0B0+P000000DC++8007A0B0+P000000E0+AF");
	printf("fs armoursum %.3f\n", s_player.bondarmour);
	run(0xfe, "8007A0B0+P000000E0+A3F800000FT");
	printf("fs armourtick %.3f\n", s_player.bondarmour);

	/* the stage's X track, and the music volume back */
	run(0x31, NULL);
	printf("fs xtrack %d\n", musicX(LEVELID_DAM));
	mTrack2Vol = 0x7fff;
	gevrFootstepsStageStart(LEVELID_DAM);
	mTrack2Vol = 0;
	run(0x00, NULL);
	printf("fs volume %d\n", mTrack2Vol);

	/* objectives: AI 0x36 flips one, the briefing then counts it */
	objective_ptrs[2] = &obj;
	obj.difficulty = 0;
	printf("fs objshown %d %d\n", gevrFootstepsObjectiveDifficulty(2, 0), gevrFootstepsObjectiveDifficulty(2, 4));
	gevrFootstepsToggleObjective(2);
	printf("fs objflipped %d %d %d\n", gevrFootstepsObjectiveDifficulty(2, 0), gevrFootstepsObjectiveDifficulty(2, 4),
			obj.difficulty);
	run(0xfe, "80075D60+A00000001");
	printf("fs objstatus %d\n", objectiveStatuses[2]);

	/* items and Bond's death */
	run(0xfc, "FF");   /* the cartridge reads hex in capitals */
	run(0xfb, NULL);
	printf("fs removed %d killed %d\n", s_removed, s_killed);

	/* its cheat rows, its global list 0x000D, its cheat rewiring, AI 0xFB */
	{
		s32 i;

		for (i = 0; i < 16; i++) {
			g_CheatInfo[i].cheat_id = (u8)(i + 1);
		}
	}
	gevrFootstepsBind();
	printf("fs cheats %04x %x %04x %x %04x %x %04x %x\n", g_CheatInfo[7].text_bank_id, g_CheatInfo[7].maskfield,
			g_CheatInfo[8].text_bank_id, g_CheatInfo[8].maskfield, g_CheatInfo[12].text_bank_id, g_CheatInfo[12].maskfield,
			g_CheatInfo[15].text_bank_id, g_CheatInfo[15].maskfield);
	{
		/*
		 * The bound list read as chrai.c reads a global list (d310ItemSize: a PRINT
		 * is its one byte) gives the cartridge's commands, its PRINTs' strings left
		 * out (report 90f1cb48: the cartridge's own bytes read that way took "no go!"
		 * for commands and the game spun in the list without a yield).
		 */
		const u8 *bound = (const u8 *)g_GlobalAILists[0].ailist;
		const u8 *cart = gevrRomWindowBytes(0x800372e0u, 2048);
		u32 b = 0, c = 0, prints = 0, same = bound != s_retail0D && cart != NULL;

		while (same) {
			const u32 nb = bound[b] == AI_PRINT ? 1 : gevrRomAiCommandLength(bound, 4096, b);
			const u32 nc = gevrRomAiCommandLength(cart, 2048, c);

			if (!nb || !nc || bound[b] != cart[c]) {
				same = 0;
				break;
			}
			if (cart[c] == AI_PRINT) {
				prints++;
			} else if (nb != nc || memcmp(bound + b, cart + c, nb) != 0) {
				same = 0;
				break;
			}
			if (cart[c] == AI_EndList) {
				break;
			}
			b += nb;
			c += nc;
		}
		printf("fs list0d %d\n", same && prints > 0);
	}
	printf("fs effects %d %d %d %d %d %d %d\n", gevrFootstepsCheatEffect(1), gevrFootstepsCheatEffect(5),
			gevrFootstepsCheatEffect(6), gevrFootstepsCheatEffect(8), gevrFootstepsCheatEffect(9),
			gevrFootstepsCheatEffect(13), gevrFootstepsCheatEffect(16));
	printf("fs unlocks %d %d %d %d %d %d\n", gevrFootstepsCheatUnlockAs(7), gevrFootstepsCheatUnlockAs(8),
			gevrFootstepsCheatUnlockAs(9), gevrFootstepsCheatUnlockAs(13), gevrFootstepsCheatUnlockAs(16),
			gevrFootstepsCheatUnlockAs(14));
	gevrFootstepsFogFade();
	printf("fs fogfade %.1f %d %.1f %u\n", toxic_gas_sound_timer, activate_gas_sound_timer, gasTimeToFullOpacity,
			gasDoesDamageFlag);

	/* every command its levels have, once each */
	f = fopen(argv[3], "r");
	if (!f) {
		return 2;
	}
	while (fgets(line, sizeof(line), f)) {
		unsigned arg;
		char text[280] = "";

		line[strcspn(line, "\r\n")] = 0;
		if (sscanf(line, "%x %279[^\n]", &arg, text) >= 1) {
			run((u8)arg, text[0] ? text : NULL);
			n++;
		}
	}
	fclose(f);
	printf("fs ran %d\n", n);

	/*
	 * Co-op (net_coop.c NET_MSG_COOP_POKES): what the commands wrote, as a
	 * teammate gets it. A fresh bind is the teammate's memory; the host's bytes
	 * copied in give the same hash. Every command of every level writes 153
	 * ranges, which the log since the last send holds (no overflow: 0 taken
	 * with no room given, -1 would mean "send everything").
	 */
	{
		static u32 st[2048], ln[2048];
		s32 ranges = gevrFootstepsTouchedWrites(st, ln, 2048), i, total = 0, taken;
		u32 host = gevrFootstepsWrittenHash(0, 0xffffffffu), fresh, mate;
		u8 *saved, *at;

		taken = gevrFootstepsTakeWrites(st, ln, 0);
		gevrFootstepsTouchedWrites(st, ln, 2048);
		for (i = 0; i < ranges; i++) {
			total += (s32)ln[i];
		}
		saved = at = (u8 *)malloc((size_t)total + 1);
		for (i = 0; i < ranges; i++) {
			memcpy(at, gevrRomWindowBytes(st[i], ln[i]), ln[i]);
			at += ln[i];
		}
		freshGlobalLists();
		if (romcampaign_main(argc, argv) != 0) {
			return 5;
		}
		gevrFootstepsBind();
		fresh = gevrFootstepsWrittenHash(0, 0xffffffffu);
		for (i = 0, at = saved; i < ranges; i++) {
			gevrFootstepsApplyWrite(st[i], at, ln[i]);
			at += ln[i];
		}
		mate = gevrFootstepsWrittenHash(0, 0xffffffffu);
		printf("fs pokesync %d %d %d %d %d\n", ranges, total, taken, host == mate, fresh != host);
		free(saved);
	}

	/* every list of its setups, classified: a player-only cheat list or not (argv[5]) */
	if (argc > 5) {
		static char row[200000];
		static u8 bytes[100000];
		FILE *lf = fopen(argv[5], "r");
		s32 lists = 0, mine = 0;

		while (lf && fgets(row, sizeof(row), lf)) {
			char setup[40], *hex;
			unsigned id, k = 0;

			if (sscanf(row, "%39s %x", setup, &id) != 2 || !(hex = strrchr(row, ' '))) {
				continue;
			}
			for (hex++; hex[0] && hex[1] && hex[0] != '\n' && k < sizeof(bytes); hex += 2) {
				unsigned v;

				sscanf(hex, "%2x", &v);
				bytes[k++] = (u8)v;
			}
			/* the cache is by address: one buffer, so classify fresh each time */
			gevrFootstepsStageStart(LEVELID_DAM);
			if (gevrFootstepsPlayerList(bytes)) {
				printf("fs mine %s %04x\n", setup, id);
				mine++;
			}
			lists++;
		}
		if (lf) {
			fclose(lf);
		}
		printf("fs lists %d mine %d\n", lists, mine);
	}

	/* Temple's console list (page 2 of the mission select), in its order, on a freshly bound cartridge */
	if (argc > 4) {
		s32 i;

		freshGlobalLists();
		if (romcampaign_main(argc, argv) != 0) {
			return 3;
		}
		f = fopen(argv[4], "r");
		if (!f) {
			return 4;
		}
		while (fgets(line, sizeof(line), f)) {
			unsigned arg;
			char text[280] = "";

			line[strcspn(line, "\r\n")] = 0;
			if (sscanf(line, "%x %279[^\n]", &arg, text) >= 1) {
				run((u8)arg, text[0] ? text : NULL);
			}
		}
		fclose(f);
		for (i = 0; mission_folder_setup_entries[i].folder_text_preset; i++) {
			printf("fs page2 %d stage %d type %d mission %d text %04x %s\n", i, mission_folder_setup_entries[i].stage_id,
					mission_folder_setup_entries[i].type, mission_folder_setup_entries[i].mission_num,
					mission_folder_setup_entries[i].folder_text_preset,
					mission_folder_setup_entries[i].string_ptr ? mission_folder_setup_entries[i].string_ptr : "-");
		}
	}
	return 0;
}
