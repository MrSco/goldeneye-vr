/*
 * A hack's animation tables, bound and loaded as the game does, then read by
 * id as a level's script reads them (reports 3abf6bed/46430b0d: a hack with
 * 210 guard animations crashed when its cutscene played id 191 and up, past
 * the 8 spare slots).
 *
 * The binder's readAnimTable (inserted from gevr_romcampaign.c by
 * test_anim_table.py) reads fake tables from a fake data window; the real
 * initanitable.c (alloc_load_expand_ani_table, gevrAnimTable1Has/2Has) loads
 * them over a fake animation segment through the real gevr_romswap.c. No ROM
 * data is used.
 *
 * usage: anim_table_native retail
 *        anim_table_native hack <guard records> <aircraft records>
 * prints "check <name> ok|FAIL <detail>" lines and exits 1 on a failure.
 */
#include <ultra64.h>
#include <bondtypes.h>
#include "initanitable.h"
#include "gevr_romlayout.h"
#include "system.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* --- the log --------------------------------------------------------------- */

static int s_errors;

void sysLogPrintf(s32 level, const char *fmt, ...)
{
	va_list ap;

	printf("log %s ", level == LOG_ERROR ? "ERROR" : level == LOG_WARNING ? "WARNING" : "NOTE");
	va_start(ap, fmt);
	vprintf(fmt, ap);
	va_end(ap);
	printf("\n");
	/* an ERROR, or a "hack data: " line (system.h sysLogHackData): what the binder and loader say of a hack */
	s_errors += level == LOG_ERROR || strncmp(fmt, "hack data: ", 11) == 0;
}

void sysFatalError(const char *fmt, ...)
{
	printf("fatal %s\n", fmt);
	exit(2);
}

/* system.h sysFatalUnlessHack: "hack" plays an imported hack's tables (an id they do
 * not hold is hack data); "retail" is GoldenEye, where it would be v0.6.4's fatal */
static int s_hackRun;

int gevrModHackDataFallback(void)
{
	return s_hackRun;
}

/* --- the binder's reader, over a fake data window ------------------------- */

struct gevrDataWindow g_Window;

const uint8_t *gevrRomDataBytes(const struct gevrDataWindow *w, uint32_t address, uint32_t size)
{
	if (address < GEVR_DATA_VRAM || address - GEVR_DATA_VRAM + size > w->len) {
		return NULL;
	}
	return w->bytes + (address - GEVR_DATA_VRAM);
}

/* INSERT_BINDER */

static uint32_t g_AnimTable1[GEVR_ANIM_TABLE1_CAP], g_AnimTable2[GEVR_ANIM_TABLE2_CAP];
static int g_AnimCount1, g_AnimCount2, s_bound;

int gevrRomAnimTables(const uint32_t **ptrs1, int *count1, const uint32_t **ptrs2, int *count2)
{
	if (!s_bound) {
		return 0;
	}
	*ptrs1 = g_AnimTable1;
	*count1 = g_AnimCount1;
	*ptrs2 = g_AnimTable2;
	*count2 = g_AnimCount2;
	return 1;
}

/* --- what alloc_load_expand_ani_table calls -------------------------------- */

unsigned char *_animation_dataSegmentRomStart, *_animation_dataSegmentStart, *_animation_dataSegmentEnd;
unsigned char *_animation_entriesSegmentRomStart;

void osCreateMesgQueue(OSMesgQueue *mq, OSMesg *msg, s32 count) { (void)mq; (void)msg; (void)count; }
void initAnimationsBuffer(void *animBuffer, OSMesgQueue *mq, s32 unused) { (void)animBuffer; (void)mq; (void)unused; }
void *mempAllocBytesInBank(u32 bytes, u8 bank) { (void)bank; return calloc(bytes, 1); }
void romCopy(void *target, void *source, u32 len) { memcpy(target, source, len); }

/* --- the fake cartridge ------------------------------------------------------ */

#define RECORD_SIZE 0x2c   /* [4 x 6-byte descriptors][no stream][0x14-byte header] */
#define RECORD_MARK 0x00a00000u
#define TABLE1_AT   (GEVR_DATA_VRAM + 0x100u)

static void put32(u8 *p, u32 v)
{
	p[0] = (u8)(v >> 24);
	p[1] = (u8)(v >> 16);
	p[2] = (u8)(v >> 8);
	p[3] = (u8)v;
}

/* record r: its header's address field says r, so a slot shows which record it reached */
static u32 putRecord(u8 *seg, u32 r)
{
	u8 *p = seg + r * RECORD_SIZE;
	u32 header = r * RECORD_SIZE + 0x18;

	put32(p + 0x18, RECORD_MARK + r);           /* address */
	p[0x1c] = 0, p[0x1d] = 1;                   /* frames */
	put32(p + 0x20, r * RECORD_SIZE);           /* bitDescriptors */
	put32(p + 0x28, r * RECORD_SIZE + 0x18);    /* bitStream */
	return header;
}

static int s_failed;

static void check(const char *name, int ok, const char *fmt, ...)
{
	va_list ap;

	printf("check %s %s ", name, ok ? "ok" : "FAIL");
	va_start(ap, fmt);
	vprintf(fmt, ap);
	va_end(ap);
	printf("\n");
	s_failed |= !ok;
}

/* GoldenEye's rows, before the loader turns them into addresses */
static int s_ge1, s_ge2;
static uintptr_t s_geRows1[GEVR_ANIM_TABLE1_CAP + 1];

static void countRetail(void)
{
	while (animation_table_ptrs1[s_ge1] != 0) {
		s_geRows1[s_ge1] = animation_table_ptrs1[s_ge1];
		s_ge1++;
	}
	while (animation_table_ptrs2[s_ge2] != NULL) {
		s_ge2++;
	}
}

/* every id a script could name, -1 and the 16-bit ids past the table too */
static void checkIds(int n1, int n2, int marked, int aircraftFrom)
{
	int id, wrong1 = 0, wrong2 = 0, landed = 0, firstBad = -1;

	for (id = -2; id <= 0xffff; id++) {
		const int want1 = id >= 0 && id < n1 && !(id < s_ge1 && s_geRows1[id] == 1);
		const int want2 = id >= 0 && id < n2;

		if (gevrAnimTable1Has(id) != want1) {
			wrong1++;
			firstBad = firstBad < 0 ? id : firstBad;
		}
		if (gevrAnimTable2Has(id) != want2) {
			wrong2++;
		}
		if (want1 && marked) {
			const ModelAnimation *a = (const ModelAnimation *)animation_table_ptrs1[id];

			landed += a != NULL && (u32)a->address == RECORD_MARK + (u32)id;
		}
	}
	check("guard_ids", wrong1 == 0, "%d of the ids -2..65535 judged wrong, first %d; %d guard animations", wrong1,
			firstBad, n1);
	check("aircraft_ids", wrong2 == 0, "%d of the ids -2..65535 judged wrong; %d aircraft animations", wrong2, n2);
	if (marked) {
		int want = 0, landed2 = 0;

		for (id = 0; id < n1; id++) {
			want += !(id < s_ge1 && s_geRows1[id] == 1);
		}
		check("guard_slots", landed == want, "%d of %d guard animations reach their own record", landed, want);
		for (id = 0; id < n2; id++) {
			const ModelAnimation *a = animation_table_ptrs2[id];

			landed2 += a != NULL && (u32)a->address == RECORD_MARK + (u32)(aircraftFrom + id);
		}
		check("aircraft_slots", landed2 == n2, "%d of %d aircraft animations reach their own record", landed2, n2);
	}
}

int main(int argc, char **argv)
{
	static u8 retailSegment[0x10000];
	u8 *seg, *window;
	int want1, want2, n1, n2, i, errorsBefore;
	u32 segLen, table2At;

	countRetail();
	check("retail_rows", s_ge1 == 183 && s_ge2 == 3, "GoldenEye's tables hold %d and %d", s_ge1, s_ge2);

	if (argc >= 2 && strcmp(argv[1], "retail") == 0) {
		/* no hack bound: GoldenEye's own segment, its ids and nothing past them */
		_animation_dataSegmentStart = _animation_dataSegmentRomStart = retailSegment;
		_animation_dataSegmentEnd = retailSegment + sizeof(retailSegment);
		alloc_load_expand_ani_table();
		checkIds(s_ge1, s_ge2, 0, 0);
		return s_failed;
	}
	if (argc < 4 || strcmp(argv[1], "hack") != 0) {
		fprintf(stderr, "usage: anim_table_native retail | hack <guard> <aircraft>\n");
		return 2;
	}
	want1 = atoi(argv[2]);
	want2 = atoi(argv[3]);
	s_hackRun = 1;

	/* the hack's segment: every record moved, as TND64's are, then its own after GoldenEye's */
	segLen = (u32)(want1 + want2) * RECORD_SIZE;
	seg = calloc(segLen, 1);
	table2At = TABLE1_AT + 4u * (u32)want1 + 0x40u;
	window = calloc(table2At - GEVR_DATA_VRAM + 4u * (u32)want2 + 0x40u, 1);
	g_Window.bytes = window;
	g_Window.len = table2At - GEVR_DATA_VRAM + 4u * (u32)want2 + 0x40u;
	for (i = 0; i < want1; i++) {
		const u32 header = putRecord(seg, (u32)i);

		/* GoldenEye's null rows stay null (1) in the hack's table */
		put32(window + TABLE1_AT - GEVR_DATA_VRAM + 4u * (u32)i, i < s_ge1 && s_geRows1[i] == 1 ? 1u : header);
	}
	for (i = 0; i < want2; i++) {
		put32(window + table2At - GEVR_DATA_VRAM + 4u * (u32)i, putRecord(seg, (u32)(want1 + i)));
	}

	errorsBefore = s_errors;
	g_AnimCount1 = readAnimTable(TABLE1_AT, g_AnimTable1, GEVR_ANIM_TABLE1_CAP);
	g_AnimCount2 = readAnimTable(table2At, g_AnimTable2, GEVR_ANIM_TABLE2_CAP);
	n1 = want1 < GEVR_ANIM_TABLE1_CAP ? want1 : GEVR_ANIM_TABLE1_CAP;
	n2 = want2 < GEVR_ANIM_TABLE2_CAP ? want2 : GEVR_ANIM_TABLE2_CAP;
	check("binder_reads", g_AnimCount1 == n1 && g_AnimCount2 == n2, "%d and %d records of %d and %d (caps %d and %d)",
			g_AnimCount1, g_AnimCount2, want1, want2, GEVR_ANIM_TABLE1_CAP, GEVR_ANIM_TABLE2_CAP);
	check("binder_says_cut", (s_errors - errorsBefore) == (want1 > n1) + (want2 > n2),
			"%d hack data lines for %d tables cut at the cap", s_errors - errorsBefore, (want1 > n1) + (want2 > n2));
	s_bound = 1;

	_animation_dataSegmentStart = _animation_dataSegmentRomStart = seg;
	_animation_dataSegmentEnd = seg + segLen;
	errorsBefore = s_errors;
	alloc_load_expand_ani_table();
	check("loads_clean", s_errors == errorsBefore, "%d hack data lines loading the hack's segment", s_errors - errorsBefore);
	checkIds(n1, n2, 1, want1);   /* the aircraft's records follow every guard record the hack has */
	return s_failed;
}
