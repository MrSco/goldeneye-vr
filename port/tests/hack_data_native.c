/*
 * test_hack_data.py: a hack's sound banks and fonts, broken, through the port's own
 * converters (port/src/preprocess/segaudio.c, port/src/gevr_romswap.c).
 *
 * Each case prints "check <name> ok|FAIL <detail>" and the log lines it made
 * ("log hack <text>" for a "hack data: " line); a fatal error prints "fatal" and exits 2.
 * The cases run as an imported hack's (system.h gevrModHackDataFallback 1); with
 * "vanilla <case>" one case runs as GoldenEye or a built-in campaign does, whose
 * v0.6.4 fatal it must reach.
 */
#include <ultra64.h>
#include <PR/libaudio.h>
#include <bondtypes.h>
#include "system.h"
#include "preprocess.h"
#include "gevr_romswap.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* --- the log --------------------------------------------------------------- */

static int s_hack;

void sysLogPrintf(s32 level, const char *fmt, ...)
{
	va_list ap;
	const int hack = strncmp(fmt, "hack data: ", 11) == 0;

	printf("log %s ", hack ? "hack" : level == LOG_ERROR ? "ERROR" : level == LOG_WARNING ? "WARNING" : "NOTE");
	va_start(ap, fmt);
	vprintf(hack ? fmt + 11 : fmt, ap);
	va_end(ap);
	printf("\n");
	s_hack += hack;
}

void sysFatalError(const char *fmt, ...)
{
	printf("fatal %s\n", fmt);
	exit(2);
}

static int s_fallback = 1;   /* an imported hack's run; "vanilla": GoldenEye's */

int gevrModHackDataFallback(void) { return s_fallback; }

void *sysMemZeroAlloc(u32 size) { return calloc(size, 1); }
void *sysMemRealloc(void *ptr, u32 size) { return realloc(ptr, size); }
void *mempAllocBytesInBank(u32 bytes, u8 bank) { (void)bank; return calloc(bytes, 1); }

/* what gevr_romswap.c's animation half calls (anim_table_native.c has the same) */
unsigned char *_animation_dataSegmentRomStart, *_animation_dataSegmentStart, *_animation_dataSegmentEnd;
unsigned char *_animation_entriesSegmentRomStart;
void romCopy(void *target, void *source, u32 len) { memcpy(target, source, len); }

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

/* --- a cartridge sound bank, big-endian --------------------------------- */

static void put16(u8 *p, u32 v) { p[0] = (u8)(v >> 8); p[1] = (u8)v; }
static void put32(u8 *p, u32 v) { p[0] = (u8)(v >> 24); p[1] = (u8)(v >> 16); p[2] = (u8)(v >> 8); p[3] = (u8)v; }

/*
 * one bank, its instruments at inst[], one sound with an ADPCM wave and its book:
 *   0x00 bank file (revision, 1 bank, bank at 0x10)
 *   0x10 bank (instCount, percussion 0, instArray)
 *   0x40 instrument (one sound, at 0x60)
 *   0x60 sound (wavetable at 0x80)
 *   0x80 wavetable (ADPCM, book at 0xa0)
 *   0xa0 book (order, npredictors, coefficients)
 */
static u32 makeBank(u8 *b, s32 instCount, const u32 *inst, s32 order, s32 npredictors)
{
	s32 i;

	memset(b, 0, 0x200);
	put16(b + 0, 1);
	put16(b + 2, 1);
	put32(b + 4, 0x10);
	put16(b + 0x10, (u32)instCount);
	put32(b + 0x14, 22050);
	for (i = 0; i < instCount && i < 8; i++) {
		put32(b + 0x1c + 4 * i, inst[i]);
	}
	b[0x40] = 127;
	put16(b + 0x4e, 1);
	put32(b + 0x50, 0x60);
	put32(b + 0x68, 0x80);
	put32(b + 0x80, 0);
	put32(b + 0x84, 0x100);
	b[0x88] = AL_ADPCM_WAVE;
	put32(b + 0x90, 0xa0);
	put32(b + 0xa0, (u32)order);
	put32(b + 0xa4, (u32)npredictors);
	for (i = 0; i < 16; i++) {
		put16(b + 0xa8 + 2 * i, 0x100 + (u32)i);
	}
	return 0xc8;
}

static int bankCase(const char *name, s32 instCount, const u32 *inst, s32 order, s32 npredictors,
		int wantLines, int wantInsts, int wantOrder)
{
	u8 *src = calloc(0x200, 1);
	u32 size = makeBank(src, instCount, inst, order, npredictors), outSize = 0;
	int before = s_hack;
	u8 *dst = preprocessALBankFile(src, size, &outSize);
	ALBankFile *file = (ALBankFile *)dst;
	ALBank *bank = (ALBank *)(dst + (uintptr_t)file->bankArray[0]);
	ALInstrument *in0 = (ALInstrument *)(dst + (uintptr_t)bank->instArray[0]);
	ALSound *snd = (ALSound *)(dst + (uintptr_t)in0->soundArray[0]);
	ALWaveTable *wave = (ALWaveTable *)(dst + (uintptr_t)snd->wavetable);
	ALADPCMBook *book = (ALADPCMBook *)(dst + (uintptr_t)wave->waveInfo.adpcmWave.book);
	int nulls = 0, i;

	for (i = 0; i < bank->instCount; i++) {
		nulls += bank->instArray[i] == NULL;
	}
	/* wantLines -1: one or more (a count past the end reads the rest of the bank as entries, each a
	 * line of its own kind at most); wantInsts -1: any */
	check(name, (wantLines < 0 ? s_hack - before >= 1 : s_hack - before == wantLines)
			&& (wantInsts < 0 || bank->instCount - nulls == wantInsts) && book->order == wantOrder
			&& outSize > 0 && outSize <= size * 4,
			"%d hack data lines (want %d), %d of %d instruments kept (want %d), book order %d (want %d)",
			s_hack - before, wantLines, bank->instCount - nulls, bank->instCount, wantInsts, book->order, wantOrder);
	free(src);
	free(dst);
	return 0;
}

static void fontCase(void)
{
	/* a font segment shorter than its own kerning and character tables */
	u8 *seg = calloc(100, 1);
	int before = s_hack;
	struct font *f = gevrRomSwapFont(seg, 100, 0);

	check("font_short_segment", f != NULL && s_hack - before == 1, "%d hack data lines", s_hack - before);
	free(f);   /* mempAllocBytesInBank above: calloc (LeakSanitizer on Linux) */
	free(seg);
}

int main(int argc, char **argv)
{
	static const u32 good[1] = { 0x40 };
	static const u32 past[2] = { 0x40, 0x00ffff00 };
	static const u32 many[8] = { 0x40, 0x40, 0x40, 0x40, 0x40, 0x40, 0x40, 0x40 };
	const char *only = argc >= 3 && strcmp(argv[1], "vanilla") == 0 ? argv[2] : NULL;

	setvbuf(stdout, NULL, _IONBF, 0);   /* every line out before a stop */
	if (only) {
		s_fallback = 0;
	}
#define CASE(name) (!only || strcmp(only, name) == 0)
	if (CASE("bank_retail_shaped")) bankCase("bank_retail_shaped", 1, good, 2, 1, 0, 1, 2);
	if (CASE("bank_instrument_past_end")) bankCase("bank_instrument_past_end", 2, past, 2, 1, 1, 1, 2);
	if (CASE("bank_book_bad_order")) bankCase("bank_book_bad_order", 1, good, 9, 1, 1, 1, 2);
	if (CASE("bank_book_bad_predictors")) bankCase("bank_book_bad_predictors", 1, good, 2, 40, 1, 1, 2);
	if (CASE("bank_instrument_count_past_end")) bankCase("bank_instrument_count_past_end", 30000, many, 2, 1, -1, -1, 2);
	if (CASE("font_short_segment")) fontCase();
#undef CASE
	return s_failed;
}
