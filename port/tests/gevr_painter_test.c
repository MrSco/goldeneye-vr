/* Painter's sections (issue #440, gevr_model.h) on a ROM model, through the production
 * converter. test_watch_painter.py runs it per model:
 *   gevr_painter_test FILE NAME SWITCHES TEXTURES
 * It converts the decompressed cartridge file with gevrModelConvert, prints each section:
 *   S list first last reach
 * and then expands each list's texture markers as tex.c's texLoadFromGdl does (each command
 * copied; gevrPainterMarker before a marker, gevrPainterListDone before G_ENDDL), printing
 * where the tags land, counted in markers (the list's G_ENDDL is the marker after its last):
 *   T list begin end tex...   (the textures of the markers between them)
 * Nothing of the ROM is kept. */
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ultra64.h>
#include <PR/gbi.h>
#include <bondtypes.h>
#include <bondconstants.h>
#include "gevr_model.h"

void sysLogPrintf(s32 level, const char *fmt, ...)
{
	va_list ap;
	(void)level;
	if (getenv("GEVR_PAINTER_LOG")) {
		va_start(ap, fmt);
		vfprintf(stderr, fmt, ap);
		fputc('\n', stderr);
		va_end(ap);
	}
}
void sysFatalError(const char *fmt, ...)
{
	(void)fmt;
	abort();
}
s32 gevrHandPatchWants(const char *name) { (void)name; return 0; }
void gevrHandPatchNoteNode(u32 src, u32 dst) { (void)src; (void)dst; }
void gevrHandPatchNoteMarker(u32 tex, u32 w0) { (void)tex; (void)w0; }
void gevrHandPatchNoteTexture(u32 slot, u32 tex) { (void)slot; (void)tex; }
s32 gevrHandPatchDropsTexture(const char *name, u32 tex) { (void)name; (void)tex; return 0; }

int main(int argc, char **argv)
{
	static ModelFileHeader header;
	FILE *f;
	long len;
	u32 cap, size;
	u8 *file;
	s32 i;

	assert(argc == 5);
	f = fopen(argv[1], "rb");
	assert(f);
	fseek(f, 0, SEEK_END);
	len = ftell(f);
	rewind(f);
	cap = (u32)len * 3 + 0x10000;
	file = calloc(1, cap);
	assert(file && fread(file, 1, (size_t)len, f) == (size_t)len);
	fclose(f);

	gevrModelPendingHeader = &header;   /* as load_object_fill_header sets it */
	size = gevrModelConvert(file, (u32)len, cap, atoi(argv[3]), atoi(argv[4]), argv[2]);
	gevrModelPendingHeader = NULL;
	assert(size != 0);

	for (i = 0; i < gevrPainterCount(); i++) {
		const struct gevrPainterSection *s = gevrPainterGet(i);
		printf("S %u %d %d %u\n", s->list, s->first, s->last, s->reach);
	}
	assert(gevrPainterGet(gevrPainterCount()) == NULL);

	/* another model's header: nothing is marked */
	{
		static ModelFileHeader other;
		Gfx out[4];
		if (gevrPainterCount() > 0) {
			gevrPainterListBegin(&other, gevrPainterGet(0)->list);
			assert(gevrPainterMarker(out) == out && gevrPainterListDone(out) == out);
			gevrPainterListEnd();
		}
	}

	for (i = 0; i < gevrPainterCount(); i++) {
		const struct gevrPainterSection *s = gevrPainterGet(i);
		const Gfx *in = (const Gfx *)(file + s->list);
		Gfx *expanded = calloc(8192 + 64, sizeof(Gfx)), *out = expanded;
		s32 marker = -1, begin = -1, end = -1, k, tags = 0;

		gevrPainterListBegin(&header, s->list);
		for (k = 0; k < 8192; k++, in++) {
			const u8 op = (u8)(in->words.w0 >> 24);
			Gfx *was = out;

			if (op == 0xc0) {
				out = gevrPainterMarker(out);
				marker++;
			} else if (op == 0xb8) {
				out = gevrPainterListDone(out);
				marker++;
			}
			for (; was < out; was++) {
				const u32 tag = (u32)was->words.w1;
				assert((u8)(was->words.w0 >> 24) == G_NOOP);
				assert((tag & 0xffff0000u) == VR_PAINTER_BEGIN);
				if (tag & 0xffff) {
					assert(begin < 0 && (tag & 0xffff) == s->reach);
					begin = marker;
				} else {
					assert(begin >= 0 && end < 0);
					end = marker;
				}
				tags++;
			}
			*(out++) = *in;
			if (op == 0xb8) {
				break;
			}
		}
		gevrPainterListEnd();
		assert(tags == 2);
		printf("T %u %d %d", s->list, begin, end);
		/* the textures of the markers between the tags, as the list names them */
		for (in = (const Gfx *)(file + s->list), marker = -1, k = 0; k < 8192; k++, in++) {
			const u8 op = (u8)(in->words.w0 >> 24);
			if (op == 0xb8) break;
			if (op == 0xc0 && ++marker >= begin && marker < end) printf(" %03x", (u32)(in->words.w1 & 0xfff));
		}
		printf("\n");
		free(expanded);
	}
	free(file);
	return 0;
}
