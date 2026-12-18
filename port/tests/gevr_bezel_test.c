/* The watch bezel's flat mapping (issue #440, port/src/gevr_bezel.c) on a ROM model, through
 * the production converter. test_watch_bezel.py runs it per model:
 *   gevr_bezel_test FILE NAME SWITCHES TEXTURES
 * It converts the decompressed cartridge file with gevrModelConvert, switches the pack
 * mapping on and off, and prints each vertex it moves:
 *   V x y z s0 t0 s1 t1      (cartridge s,t, then the flat ones)
 * and RINGS / FLAT / RESTORED / STALE lines for what it checked itself. Nothing of the ROM
 * is kept. */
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
#include "gevr_bezel.h"

void sysLogPrintf(s32 level, const char *fmt, ...)
{
	va_list ap;
	(void)level;
	if (getenv("GEVR_BEZEL_LOG")) {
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

static u8 *file;
static struct { Vertex *v; s32 n; } blocks[512];
static s32 numBlocks;

static void *at(const void *v)
{
	const uintptr_t x = (uintptr_t)v;
	return x != 0 && (x >> 24) == 5 ? file + (x & 0xffffff) : NULL;
}

static void add(Vertex *v, s32 n)
{
	s32 i;
	if (v == NULL || n <= 0) return;
	for (i = 0; i < numBlocks; i++) {
		if (blocks[i].v == v) return;
	}
	assert(numBlocks < 512);
	blocks[numBlocks].v = v;
	blocks[numBlocks++].n = n;
}

static void walk(ModelNode *n, s32 depth)
{
	assert(depth < 64);
	for (; n != NULL; n = at(n->Next)) {
		union ModelRoData *r = at(n->Data);
		if (r != NULL) {
			switch (n->Opcode & 0xff) {
			case MODELNODE_OPCODE_DL: add(at(r->DisplayList.Vertices), r->DisplayList.numVertices); break;
			case MODELNODE_OPCODE_DLPRIMARY: add(at(r->DisplayListPrimary.Vertices), r->DisplayListPrimary.numVertices); break;
			case MODELNODE_OPCODE_DLCOLLISION: add(at(r->DisplayListCollisions.Vertices), r->DisplayListCollisions.numVertices); break;
			default: break;
			}
		}
		walk(at(n->Child), depth + 1);
	}
}

/* every byte that differs from before is a ring vertex's s or t */
static s32 onlyST(const u8 *before, u32 size)
{
	u32 o;
	s32 b, ok;
	for (o = 0; o < size; o++) {
		if (file[o] == before[o]) continue;
		ok = 0;
		for (b = 0; b < numBlocks && !ok; b++) {
			const u8 *lo = (const u8 *)blocks[b].v, *hi = lo + 16 * blocks[b].n;
			if (file + o >= lo && file + o < hi) {
				const u32 in = (u32)((file + o - lo) % 16);
				ok = in >= offsetof(Vertex, s) && in < offsetof(Vertex, t) + 2;
			}
		}
		if (!ok) return 0;
	}
	return 1;
}

int main(int argc, char **argv)
{
	FILE *f;
	long len;
	u32 cap, size;
	u8 *before, *flat;
	s32 rings, mapped, b, i, moved = 0;
	Vertex *first = NULL;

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
	const s32 switches = atoi(argv[3]), textures = atoi(argv[4]);
	size = gevrModelConvert(file, (u32)len, cap, switches, textures, argv[2]);
	assert(size != 0);
	walk((ModelNode *)(file + switches * sizeof(uintptr_t) + textures * sizeof(ModelFileTextures)), 0);

	before = malloc(size);
	flat = malloc(size);
	memcpy(before, file, size);
	rings = gevrBezelCount(&mapped);
	printf("RINGS %d %d\n", rings, mapped);

	gevrBezelShowPack(1);
	gevrBezelCount(&mapped);
	printf("FLAT %d\n", mapped);
	assert(onlyST(before, size));
	memcpy(flat, file, size);
	for (b = 0; b < numBlocks; b++) {
		const Vertex *v = blocks[b].v, *w = (const Vertex *)(before + ((const u8 *)v - file));
		for (i = 0; i < blocks[b].n; i++) {
			if (v[i].s != w[i].s || v[i].t != w[i].t) {
				printf("V %d %d %d %d %d %d %d\n", v[i].coord.x, v[i].coord.y, v[i].coord.z, w[i].s, w[i].t, v[i].s, v[i].t);
				if (first == NULL) first = blocks[b].v + i;
				moved++;
			}
		}
	}
	/* once is enough: again changes nothing */
	gevrBezelShowPack(1);
	assert(memcmp(file, flat, size) == 0);
	/* without the pack: the cartridge's bytes, every one */
	gevrBezelShowPack(0);
	printf("RESTORED %d\n", memcmp(file, before, size) == 0);
	gevrBezelShowPack(1);
	assert(memcmp(file, flat, size) == 0);

	/* a ring whose file has gone (another model's bytes there now) is left alone and forgotten */
	if (first != NULL) {
		first->coord.x ^= 1;
		memcpy(before, file, size);
		gevrBezelShowPack(0);
		printf("STALE %d %d\n", memcmp(file, before, size) == 0, gevrBezelCount(NULL));
	}
	printf("MOVED %d\n", moved);
	free(before);
	free(flat);
	free(file);
	return 0;
}
