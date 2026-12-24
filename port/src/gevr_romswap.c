/*
 * Byte-order passes over cartridge data. See gevr_romswap.h.
 */

#include <stdlib.h>
#include <string.h>
#include <ultra64.h>
#include <memp.h>
#include <bondtypes.h>
#include <assets/animationtable_data.h>
#include "platform.h"
#include "system.h"
#include "gevr_romswap.h"

void gevrRomSwapBriefing(u8 *data, u32 size)
{
	u32 i;
	for (i = 0; i + sizeof(u16) <= size; i += sizeof(u16)) {
		u16 value;
		memcpy(&value, data + i, sizeof(value));
		value = PD_BE16(value);
		memcpy(data + i, &value, sizeof(value));
	}
}

/* ----------------------------------------------------------------- fonts */

/*
 * A font segment on the cartridge:
 *
 *   s32 kerning[13 * 13];
 *   struct { s32 index, baseline, height, width, kerningindex; u32 pixeldata; } chars[94];
 *   u8  pixels[];
 *
 * pixeldata is a byte offset from the start of the segment, which the game
 * turned into a pointer by adding the base of its RAM copy. That worked
 * because a cartridge fontchar and a RAM one were the same 24 bytes. The host
 * fontchar ends in an 8-byte pointer and is 32 bytes, and the chars array
 * itself moves to an 8-byte boundary, so the characters are rebuilt one field
 * at a time into a host-layout font and the pointers resolved here.
 *
 * A pixeldata of 0 is kept as the segment base, which is what base + 0 gave
 * on the cartridge; nothing draws such a character but the pointer stays
 * valid either way.
 */
#define FONT_NUM_CHARS   94
#define FONT_NUM_KERNING (13 * 13)

struct gevrCartFontChar {
	s32 index;
	s32 baseline;
	s32 height;
	s32 width;
	s32 kerningindex;
	u32 pixeldata;
};

struct font *gevrRomSwapFont(const u8 *src, u32 srclen, u8 bank)
{
	const u32 cartCharsOfs  = FONT_NUM_KERNING * sizeof(s32);
	const u32 cartPixelsOfs = cartCharsOfs + FONT_NUM_CHARS * sizeof(struct gevrCartFontChar);
	const s32 *cartKerning;
	const struct gevrCartFontChar *cartChars;
	struct font *font;
	u8 *pixels;
	u32 pixelsLen;
	s32 i;
	u8 *padded = NULL;

	if (srclen < cartPixelsOfs) {
		/* GoldenEye and the built-in campaigns stop as v0.6.4 did (system.h); a hack's
		 * font segment shorter than its own tables: what is missing reads as zeros, so
		 * those characters draw nothing */
		sysFatalUnlessHack("gevrRomSwapFont: segment is %u bytes, smaller than its tables (%u)", srclen, cartPixelsOfs);
		sysLogHackData("font segment is %u bytes, smaller than its tables (%u); the rest read as zeros", srclen, cartPixelsOfs);
		padded = (u8 *)calloc(1, cartPixelsOfs);
		if (!padded) {
			sysFatalError("gevrRomSwapFont: out of memory");
		}
		memcpy(padded, src, srclen);
		src = padded;
		srclen = cartPixelsOfs;
	}
	cartKerning = (const s32 *)src;
	cartChars = (const struct gevrCartFontChar *)(src + cartCharsOfs);

	pixelsLen = srclen - cartPixelsOfs;
	font = mempAllocBytesInBank(sizeof(struct font) + pixelsLen, bank);
	pixels = (u8 *)font + sizeof(struct font);

	for (i = 0; i < FONT_NUM_KERNING; i++) {
		font->kerning[i] = PD_BE32(cartKerning[i]);
	}

	for (i = 0; i < FONT_NUM_CHARS; i++) {
		const struct gevrCartFontChar *c = &cartChars[i];
		const u32 ofs = PD_BE32(c->pixeldata);

		font->chars[i].index        = PD_BE32(c->index);
		font->chars[i].baseline     = PD_BE32(c->baseline);
		font->chars[i].height       = PD_BE32(c->height);
		font->chars[i].width        = PD_BE32(c->width);
		font->chars[i].kerningindex = PD_BE32(c->kerningindex);

		if (ofs == 0) {
			font->chars[i].pixeldata = (u8 *)font;
		} else if (ofs < cartPixelsOfs || ofs >= srclen) {
			sysLogHackData("font char %d pixel offset 0x%X is outside the pixel data (0x%X..0x%X); it draws nothing",
					i, ofs, cartPixelsOfs, srclen);
			font->chars[i].pixeldata = (u8 *)font;
		} else {
			font->chars[i].pixeldata = pixels + (ofs - cartPixelsOfs);
		}
	}

	memcpy(pixels, src + cartPixelsOfs, pixelsLen);
	free(padded);

	sysLogPrintf(LOG_NOTE, "font: %u-byte cartridge font -> %u-byte host font (%u bytes of pixels) at %p, first char %d x %d",
			srclen, (u32)(sizeof(struct font) + pixelsLen), pixelsLen, (void *)font, font->chars[0].width, font->chars[0].height);

	return font;
}

/* ------------------------------------------------------------ text banks */

void gevrRomSwapLangBank(u8 *data, u32 size, const char *name)
{
	u32 *table = (u32 *)data;
	const u32 words = size / 4;
	u32 first = size;   /* where the strings start: the smallest non-zero offset */
	u32 count, i;

	for (i = 0; i < words; i++) {
		const u32 ofs = PD_BE32(table[i]);

		if (ofs != 0 && ofs < first) {
			first = ofs;
		}

		if (i * 4 >= first) {
			break; /* into the strings */
		}
	}

	count = first / 4;
	if (count > words) {
		count = words;
	}

	for (i = 0; i < count; i++) {
		table[i] = PD_BE32(table[i]);
	}

	sysLogPrintf(LOG_NOTE, "text: %s, %u bytes, %u slots", name ? name : "?", size, count);
}

/* ------------------------------------------------------------ animations */

/*
 * Every animation header in the segment, by cartridge offset. Generated from
 * the PTR_ANIM_* defines; the null placeholders (value 1) are not in it.
 */
static const u32 gevrAnimHeaderOffsets[] = {
#include "gevr_anim_offsets.inc"
};

/*
 * How one animation is laid out in the segment, verified against the
 * cartridge for five animations:
 *
 *   [ 4 x 6-byte ModelAnimBitField ][ root-motion bitstream ][ 0x14-byte header ]
 *     ^ header->bitDescriptors        ^ header->bitStream     ^ PTR_ANIM_*
 *
 * Both fields are offsets from the segment base, and bitDescriptors + 0x18 is
 * always bitStream. Only the first 0x14 bytes of ModelAnimation exist on the
 * cartridge; the fields after bitStream are not stored.
 */
#define ANIM_HEADER_SIZE      0x14
#define ANIM_NUM_DESCRIPTORS  4
#define ANIM_DESCRIPTORS_SIZE (ANIM_NUM_DESCRIPTORS * sizeof(ModelAnimBitField))

static void gevrSwapAnimHeader(ModelAnimation *h)
{
	h->address        = PD_BE32(h->address);
	h->unk04          = PD_BE16(h->unk04);
	h->bitDescriptors = PD_BE32(h->bitDescriptors);
	h->unk0C          = PD_BE16(h->unk0C);
	h->unk0E          = PD_BE16(h->unk0E);
	h->bitStream      = PD_BE32(h->bitStream);
}

static void gevrSwapAnimDescriptors(ModelAnimBitField *d)
{
	s32 i;

	for (i = 0; i < ANIM_NUM_DESCRIPTORS; i++) {
		d[i].bitOffset   = PD_BE16(d[i].bitOffset);
		d[i].valueOffset = PD_BE16(d[i].valueOffset);
	}
}

/* swaps the headers at `offsets` and their descriptor blocks; returns how many were bad */
static u32 gevrSwapAnimRecords(u8 *data, u32 size, const u32 *offsets, u32 count)
{
	/*
	 * Several tables can name the same animation. Swapping a block twice
	 * would put its bytes back, so each block is marked off as it is done.
	 * Headers and descriptor blocks are 4-byte aligned, so one flag per
	 * 4 bytes covers them.
	 */
	u8 *done = calloc(size / 4 + 1, 1);
	u32 headers = 0, descriptors = 0, bad = 0;
	u32 i;

	if (!done) {
		sysFatalError("gevrRomSwapAnimationData: out of memory");
	}

	for (i = 0; i < count; i++) {
		const u32 ofs = offsets[i];
		ModelAnimation *h;

		if (ofs + ANIM_HEADER_SIZE > size) {
			sysLogPrintf(LOG_ERROR, "anim: header %u at 0x%X runs past the segment (%u bytes)", i, ofs, size);
			bad++;
			continue;
		}

		h = (ModelAnimation *)(data + ofs);

		if (!done[ofs / 4]) {
			gevrSwapAnimHeader(h);
			done[ofs / 4] = 1;
			headers++;
		}

		if (h->bitDescriptors + ANIM_DESCRIPTORS_SIZE > size
				|| h->bitDescriptors + ANIM_DESCRIPTORS_SIZE != h->bitStream
				|| h->bitStream > ofs) {
			/*
			 * The invariant that ties the three parts together does not hold,
			 * so either the swap or the layout above is wrong for this one.
			 * Say so rather than swap descriptors at a bogus offset.
			 */
			sysLogPrintf(LOG_ERROR, "anim: header 0x%X decodes to descriptors 0x%X stream 0x%X frames %u - not the expected layout",
					ofs, h->bitDescriptors, h->bitStream, h->unk04);
			bad++;
			continue;
		}

		if (!done[h->bitDescriptors / 4]) {
			gevrSwapAnimDescriptors((ModelAnimBitField *)(data + h->bitDescriptors));
			done[h->bitDescriptors / 4] = 1;
			descriptors++;
		}
	}

	free(done);

	sysLogPrintf(bad ? LOG_ERROR : LOG_NOTE, "anim: swapped %u headers and %u descriptor blocks in %u bytes, %u bad",
			headers, descriptors, size, bad);
	return bad;
}

void gevrRomSwapAnimationData(u8 *data, u32 size)
{
	gevrSwapAnimRecords(data, size, gevrAnimHeaderOffsets, ARRAYCOUNT(gevrAnimHeaderOffsets));
}

u8 *gevrRomRebuildAnimationData(const u8 *hack, u32 hackSize, u32 *geOfs, const u32 *hackOfs, u32 count,
		u32 *outSize)
{
	u32 base = 0, i, nh = 0, copied = 0, missing = 0, bad;
	u32 *headers;
	u8 *out;

	/* the hack's bytes go after the last of GoldenEye's headers */
	for (i = 0; i < ARRAYCOUNT(gevrAnimHeaderOffsets); i++) {
		if (gevrAnimHeaderOffsets[i] + ANIM_HEADER_SIZE > base) {
			base = gevrAnimHeaderOffsets[i] + ANIM_HEADER_SIZE;
		}
	}
	base = (base + 15) & ~15u;
	out = calloc(base + hackSize, 1);
	headers = malloc((count ? count : 1) * sizeof(u32));
	if (!out || !headers) {
		free(out);
		free(headers);
		return NULL;
	}
	memcpy(out + base, hack, hackSize);

	/* the hack's records swapped where its tables say (null rows are 1: one byte in) */
	for (i = 0; i < count; i++) {
		if (geOfs[i] > 1 && hackOfs[i] > 1) {
			headers[nh++] = hackOfs[i];
		}
	}
	bad = gevrSwapAnimRecords(out + base, hackSize, headers, nh);
	free(headers);

	/* and each at GoldenEye's offset for it, its descriptors and stream moved with the bytes */
	for (i = 0; i < count; i++) {
		ModelAnimation *h;

		if (geOfs[i] <= 1 || geOfs[i] == GEVR_ANIM_APPEND) {
			continue;
		}
		if (hackOfs[i] <= 1 || geOfs[i] + ANIM_HEADER_SIZE > base || hackOfs[i] + ANIM_HEADER_SIZE > hackSize) {
			missing++;
			continue;
		}
		memcpy(out + geOfs[i], out + base + hackOfs[i], ANIM_HEADER_SIZE);
		h = (ModelAnimation *)(out + geOfs[i]);
		h->bitDescriptors += base;
		h->bitStream += base;
		copied++;
	}
	/* the hack's own animations, after every copy has read its source header */
	for (i = 0; i < count; i++) {
		ModelAnimation *h;

		if (geOfs[i] != GEVR_ANIM_APPEND) {
			continue;
		}
		if (hackOfs[i] <= 1 || hackOfs[i] + ANIM_HEADER_SIZE > hackSize) {
			geOfs[i] = 0;
			missing++;
			continue;
		}
		h = (ModelAnimation *)(out + base + hackOfs[i]);
		h->bitDescriptors += base;
		h->bitStream += base;
		geOfs[i] = base + hackOfs[i];
		copied++;
	}
	sysLogPrintf(bad || missing ? LOG_ERROR : LOG_NOTE,
			"anim: the hack's segment rebuilt at GoldenEye's offsets: %u records, %u missing, %u bad, %u + %u bytes",
			copied, missing, bad, base, hackSize);
	*outSize = base + hackSize;
	return out;
}

/*
 * DAB geconvert.c g_RomPatches[] (port/licenses/dabs-mod.txt): faults in
 * GoldenEye's own data that the community found in the XBLA release's copy of
 * the same data and mended in its Community Edition; none is a change of
 * design. Dab makes them on the HD look's copies only; here every look takes
 * them, so the players of one game load the same stage whatever look each
 * plays in (the network protocol moves with them at the release).
 */
static const struct {
	const char *name;
	u32 at;
	u8 n;
	u8 old[4], fix[4];
} s_romFixes[] = {
	/* Bunker II: two tiles meeting on the stairs (room 0x14, y 93) are
	 * unlinked from both sides, and a body stops at the edge as at a wall;
	 * each link names the other tile */
	{ "Tbg_sevb_all_p_stanZ", 0x65c2, 2, { 0x00, 0x00 }, { 0x0c, 0xcd } },
	{ "Tbg_sevb_all_p_stanZ", 0x6612, 2, { 0x00, 0x00 }, { 0x0c, 0xc4 } },
	/* Silo: armour 59 gives half, as the others do, drawn as the full suit */
	{ "UsetupsiloZ", 0x4efc, 2, { 0x00, 0x73 }, { 0x00, 0x74 } },
	/* Control: the blast door on pad 146 (object 184) slides up without its
	 * clip to the box, through the ceiling (DOORFLAG_0004) */
	{ "UsetupcontrolZ", 0xb8d4, 4, { 0x00, 0x00, 0x00, 0x04 }, { 0x00, 0x04, 0x00, 0x04 } },
	/* Surface: a guard's pair of Klobbs (guard_try_spawning_item, 0xBF: prop,
	 * item, a big-endian u32 of flags, label) without the paired flag, which
	 * Surface 2 and Runway give theirs (0x80000000 and 0x90000000). Dab's row
	 * names the byte after each flag word's first, 0x10794 and 0x107a3: the
	 * first set a wrong bit and the second never matched */
	{ "UsetupsevxZ", 0x10793, 1, { 0x00 }, { 0x80 } },
	{ "UsetupsevxZ", 0x107a2, 1, { 0x10 }, { 0x90 } },
	/* Surface and Surface 2: the path pad by the outside railing (288, 279)
	 * stands past the rail, at z -5001, off the tile it names; -4968 is on
	 * the tile beside its neighbour */
	{ "UsetupsevxZ", 0x31b0, 4, { 0xc5, 0x9c, 0x48, 0x00 }, { 0xc5, 0x9b, 0x40, 0x00 } },
	{ "UsetupsevxbZ", 0x3024, 4, { 0xc5, 0x9c, 0x48, 0x00 }, { 0xc5, 0x9b, 0x40, 0x00 } },
	/* Egyptian: the Golden Gun's glass case, four door_win panes (objects
	 * 45-48, pads 53-56) that sink into the plinth, lacked DOORFLAG_0004 as
	 * Control's blast door did, so a pane was not clipped to its box as it
	 * went down */
	{ "UsetupcrypZ", 0x4b5c, 2, { 0x00, 0x08 }, { 0x00, 0x0c } },
	{ "UsetupcrypZ", 0x4c5c, 2, { 0x00, 0x08 }, { 0x00, 0x0c } },
	{ "UsetupcrypZ", 0x4d5c, 2, { 0x00, 0x08 }, { 0x00, 0x0c } },
	{ "UsetupcrypZ", 0x4e5c, 2, { 0x00, 0x08 }, { 0x00, 0x0c } },
};

int gevrRomFixData(const char *name, u8 *data, u32 size)
{
	int made = 0;

	if (name == NULL || data == NULL) {
		return 0;
	}

	for (size_t i = 0; i < sizeof(s_romFixes) / sizeof(s_romFixes[0]); i++) {
		const u32 at = s_romFixes[i].at, n = s_romFixes[i].n;

		if (strcmp(name, s_romFixes[i].name) != 0 || at + n > size) {
			continue;
		}

		if (memcmp(data + at, s_romFixes[i].old, n) == 0) {
			memcpy(data + at, s_romFixes[i].fix, n);
			made++;
		}
	}

	if (made) {
		sysLogPrintf(LOG_NOTE, "rom: %s: %d of the Community Edition's data fixes", name, made);
	}

	return made;
}
