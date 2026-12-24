#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "libaudio.h"

#include "preprocess/common.h"

struct n64_adpcm_waveinfo {
	u32 loop; // ptr to ALADPCMloop
	u32 book; // ptr to ALADPCMBook
};

struct n64_raw_waveinfo {
	u32 loop; // ptr to ALRawLoop
};

struct n64_wavetable {
	u32 base;
	s32 len;
	u8 type;
	u8 flags;
	union {
		struct n64_adpcm_waveinfo adpcmWave;
		struct n64_raw_waveinfo rawWave;
	} waveInfo;
};

struct n64_sound {
	u32 envelope; // ptr to ALEnvelope
	u32 keyMap; // ptr to ALKeyMap
	u32 wavetable; // ptr to struct n64_wavetable
	u8 samplePan;
	u8 sampleVolume;
	u8 flags;
};

struct n64_instrument {
	u8 volume;
	u8 pan;
	u8 priority;
	u8 flags;
	u8 tremType;
	u8 tremRate;
	u8 tremDepth;
	u8 tremDelay;
	u8 vibType;
	u8 vibRate;
	u8 vibDepth;
	u8 vibDelay;
	s16 bendRange;
	s16 soundCount;
	u32 soundArray[1]; // ptr to struct n64_sound
};

struct n64_bank {
	s16 instCount;
	u8 flags;
	u8 pad;
	s32 sampleRate;
	u32 percussion; // ptr to struct n64_instrument
	u32 instArray[1]; // ptr to struct n64_instrument
};

struct n64_bankfile {
	s16 revision;
	s16 bankCount;
	u32 bankArray[1]; // ptr to struct n64_bank
};

/*
 * The bank's own size, for a hack's bank whose pointers or counts run past it:
 * an item past the bank is left out, as a null pointer in the bank is, and
 * named in one line (the first per bank); a count takes what the bank holds.
 */
static u32 s_srcLen, s_dstLen;
static int s_srcSaid, s_bookSaid, s_dstSaid;

/* the host buffer's room: items a bank names more of than it converts into
 * (the same bytes read as several items) are left out past it */
static int dstRoom(u32 dstpos, u32 bytes)
{
	if (dstpos <= s_dstLen && bytes <= s_dstLen - dstpos) {
		return 1;
	}
	/* GoldenEye and the built-in campaigns: v0.6.4 wrote past the buffer; a fatal now (system.h) */
	sysFatalUnlessHack("a sound bank converts past its %u byte buffer", s_dstLen);
	if (!s_dstSaid) {
		s_dstSaid = 1;
		sysLogHackData("a sound bank converts past its %u byte buffer; the rest is left out", s_dstLen);
	}
	return 0;
}

/* how many of count host pointers after a header of head bytes at dstpos fit */
static s32 dstEntries(u32 dstpos, u32 head, s32 count)
{
	s32 fit;

	if (count <= 0) {
		return 0;
	}
	fit = dstpos + head <= s_dstLen ? (s32)((s_dstLen - dstpos - head) / sizeof(uintptr_t)) + 1 : 0;
	if (count > fit) {
		dstRoom(dstpos, head + (u32)(count - 1) * sizeof(uintptr_t));
		return fit;
	}
	return count;
}

static int bankHas(u32 srcpos, u32 bytes, const char *what)
{
	/* An N64 bank's items are word aligned: the CPU's loads take an address error on one that
	 * is not, and the host would read it misaligned (undefined behaviour). An offset off a word
	 * is no item of the bank; GoldenEye's and the built-in campaigns' banks have none. */
	if (srcpos & 3) {
		if (!s_srcSaid) {
			s_srcSaid = 1;
			sysLogHackData("a sound bank's %s at 0x%x is not word aligned; it is left out", what, srcpos);
		}
		return 0;
	}
	if (srcpos <= s_srcLen && bytes <= s_srcLen - srcpos) {
		return 1;
	}
	/* GoldenEye and the built-in campaigns: v0.6.4 read past the bank; a fatal now (system.h) */
	sysFatalUnlessHack("a sound bank's %s at 0x%x runs past the bank's %u bytes", what, srcpos, s_srcLen);
	if (!s_srcSaid) {
		s_srcSaid = 1;
		sysLogHackData("a sound bank's %s at 0x%x runs past the bank's %u bytes; it is left out", what, srcpos, s_srcLen);
	}
	return 0;
}

/* how many of count 4-byte entries from srcpos the bank holds */
static s32 bankEntries(u32 srcpos, s32 count, const char *what)
{
	s32 fit;

	if (count <= 0) {
		return 0;
	}
	fit = srcpos <= s_srcLen ? (s32)((s_srcLen - srcpos) / 4) : 0;
	if (count > fit) {
		bankHas(srcpos, (u32)count * 4, what);
		return fit;
	}
	return count;
}

// only proceeds to convert the next item if it's not already converted
#define AL_NEXT_ITEM(field, func, bytes) { \
	dstpos = PD_ALIGN(dstpos, 8); \
	if (!bankHas(srcpos, bytes, #func + 12) || !dstRoom(dstpos, 64)) { \
		field = NULL; \
	} else { \
		struct ptrmarker *marker = ptrFind(srcpos); \
		if (marker == NULL) { \
			field = (void *)(uintptr_t)(dstpos); \
			ptrAdd(srcpos, (uintptr_t)(field)); \
			dstpos = func(dst, dstpos, src, srcpos); \
		} else { \
			field = (void *)marker->ptr_host; } } \
}

static u32 convertAudioEnvelope(u8 *dst, u32 dstpos, u8 *src, u32 srcpos)
{
	ALEnvelope *n64_envelope = (ALEnvelope *) &src[srcpos];
	ALEnvelope *host_envelope = (ALEnvelope *) &dst[dstpos];

	dstpos += sizeof(ALEnvelope);

	host_envelope->attackTime = PD_BE32(n64_envelope->attackTime);
	host_envelope->decayTime = PD_BE32(n64_envelope->decayTime);
	host_envelope->releaseTime = PD_BE32(n64_envelope->releaseTime);
	host_envelope->attackVolume = n64_envelope->attackVolume;
	host_envelope->decayVolume = n64_envelope->decayVolume;

	return PD_ALIGN(dstpos, 8);
}

static u32 convertAudioKeyMap(u8 *dst, u32 dstpos, u8 *src, u32 srcpos)
{
	ALKeyMap *n64_keymap = (ALKeyMap *) &src[srcpos];
	ALKeyMap *host_keymap = (ALKeyMap *) &dst[dstpos];

	dstpos += sizeof(ALKeyMap);

	host_keymap->velocityMin = n64_keymap->velocityMin;
	host_keymap->velocityMax = n64_keymap->velocityMax;
	host_keymap->keyMin = n64_keymap->keyMin;
	host_keymap->keyMax = n64_keymap->keyMax;
	host_keymap->keyBase = n64_keymap->keyBase;
	host_keymap->detune = n64_keymap->detune;

	return PD_ALIGN(dstpos, 8);
}

static u32 convertAudioAdpcmLoop(u8 *dst, u32 dstpos, u8 *src, u32 srcpos)
{
	ALADPCMloop *n64_loop = (ALADPCMloop *) &src[srcpos];
	ALADPCMloop *host_loop = (ALADPCMloop *) &dst[dstpos];

	dstpos += sizeof(ALADPCMloop);

	host_loop->start = PD_BE32(n64_loop->start);
	host_loop->end = PD_BE32(n64_loop->end);
	host_loop->count = PD_BE32(n64_loop->count);

	for (int i = 0; i < ARRAYCOUNT(host_loop->state); i++) {
		host_loop->state[i] = PD_BE16(n64_loop->state[i]);
	}

	return PD_ALIGN(dstpos, 8);
}

static u32 convertAudioAdpcmBook(u8 *dst, u32 dstpos, u8 *src, u32 srcpos)
{
	ALADPCMBook *n64_book = (ALADPCMBook *) &src[srcpos];
	ALADPCMBook *host_book = (ALADPCMBook *) &dst[dstpos];
	s32 order = (s32)PD_BE32(n64_book->order);
	s32 npredictors = (s32)PD_BE32(n64_book->npredictors);
	/* order * npredictors * ADPCMVSIZE (8) coefficients — variable tail past book[1] */
	s32 ncoeffs = order * npredictors * 8;
	s32 i;

	const int bad = order < 1 || order > 8 || npredictors < 1 || npredictors > 16 || ncoeffs < 1 || ncoeffs > 1024;

	if (bad) {
		/* v0.6.4's, but in a hack's run (system.h) */
		sysFatalUnlessHack("ALADPCMBook at src 0x%x: bad order=%d npredictors=%d", srcpos, order, npredictors);
	}
	if (bad || !bankHas(srcpos, 8 + (u32)ncoeffs * 2, "ADPCM book") || !dstRoom(dstpos, 8 + (u32)ncoeffs * 2)) {
		/* a hack's sound bank: the RSP would predict from whatever the book holds;
		 * a zero book (order 2, one predictor) decodes the samples' residuals alone */
		if (bad && !s_bookSaid) {
			s_bookSaid = 1;
			sysLogHackData("a sound bank's ADPCM book at 0x%x has order %d and %d predictors; a zero book stands in",
					srcpos, order, npredictors);
		}
		host_book->order = 2;
		host_book->npredictors = 1;
		for (i = 0; i < 2 * 8; i++) {
			host_book->book[i] = 0;
		}
		return PD_ALIGN(dstpos + 8 + 2 * 8 * sizeof(s16), 8);
	}

	host_book->order = order;
	host_book->npredictors = npredictors;
	for (i = 0; i < ncoeffs; i++) {
		host_book->book[i] = PD_BE16(n64_book->book[i]);
	}

	/* header (two s32) + coefficients; keep 8-byte alignment for the next item */
	dstpos += 8 + (u32)ncoeffs * sizeof(s16);
	return PD_ALIGN(dstpos, 8);
}

static u32 convertAudioRawLoop(u8 *dst, u32 dstpos, u8 *src, u32 srcpos)
{
	ALRawLoop *n64_loop = (ALRawLoop *) &src[srcpos];
	ALRawLoop *host_loop = (ALRawLoop *) &dst[dstpos];

	dstpos += sizeof(ALRawLoop);

	host_loop->start = PD_BE32(n64_loop->start);
	host_loop->end = PD_BE32(n64_loop->end);
	host_loop->count = PD_BE32(n64_loop->count);

	return PD_ALIGN(dstpos, 8);
}

static u32 convertAudioWaveTable(u8 *dst, u32 dstpos, u8 *src, u32 srcpos)
{
	struct n64_wavetable *n64_wavetable = (struct n64_wavetable *) &src[srcpos];
	ALWaveTable *host_wavetable = (ALWaveTable *) &dst[dstpos];

	dstpos += sizeof(ALWaveTable);

	host_wavetable->base = (void *)(uintptr_t)PD_BE32(n64_wavetable->base);
	host_wavetable->len = PD_BE32(n64_wavetable->len);
	host_wavetable->type = n64_wavetable->type;
	/* Leave flags clear so alBnkfNew always relocates offsets → host pointers. */
	host_wavetable->flags = 0;

	if (host_wavetable->type == AL_ADPCM_WAVE) {
		if (n64_wavetable->waveInfo.adpcmWave.loop) {
			srcpos = PD_BE32(n64_wavetable->waveInfo.adpcmWave.loop);
			AL_NEXT_ITEM(host_wavetable->waveInfo.adpcmWave.loop, convertAudioAdpcmLoop, 48);
		} else {
			host_wavetable->waveInfo.adpcmWave.loop = NULL;
		}

		if (n64_wavetable->waveInfo.adpcmWave.book) {
			srcpos = PD_BE32(n64_wavetable->waveInfo.adpcmWave.book);
			AL_NEXT_ITEM(host_wavetable->waveInfo.adpcmWave.book, convertAudioAdpcmBook, 8);
		} else {
			host_wavetable->waveInfo.adpcmWave.book = NULL;
		}
	} else if (host_wavetable->type == AL_RAW16_WAVE) {
		if (n64_wavetable->waveInfo.rawWave.loop) {
			srcpos = PD_BE32(n64_wavetable->waveInfo.rawWave.loop);
			AL_NEXT_ITEM(host_wavetable->waveInfo.rawWave.loop, convertAudioRawLoop, 12);
		} else {
			host_wavetable->waveInfo.rawWave.loop = NULL;
		}
	}

	return PD_ALIGN(dstpos, 8);
}

static u32 convertAudioSound(u8 *dst, u32 dstpos, u8 *src, u32 srcpos)
{
	struct n64_sound *n64_sound = (struct n64_sound *) &src[srcpos];
	ALSound *host_sound = (ALSound *) &dst[dstpos];

	dstpos += sizeof(ALSound);

	if (n64_sound->envelope) {
		srcpos = PD_BE32(n64_sound->envelope);
		AL_NEXT_ITEM(host_sound->envelope, convertAudioEnvelope, 14);
	} else {
		host_sound->envelope = NULL;
	}

	if (n64_sound->keyMap) {
		srcpos = PD_BE32(n64_sound->keyMap);
		AL_NEXT_ITEM(host_sound->keyMap, convertAudioKeyMap, 6);
	} else {
		host_sound->keyMap = NULL;
	}

	if (n64_sound->wavetable) {
		srcpos = PD_BE32(n64_sound->wavetable);
		AL_NEXT_ITEM(host_sound->wavetable, convertAudioWaveTable, 20);
	} else {
		host_sound->wavetable = NULL;
	}

	host_sound->samplePan = n64_sound->samplePan;
	host_sound->sampleVolume = n64_sound->sampleVolume;
	host_sound->flags = 0;

	return PD_ALIGN(dstpos, 8);
}

static u32 convertAudioInstrument(u8 *dst, u32 dstpos, u8 *src, u32 srcpos)
{
	struct n64_instrument *n64_instrument = (struct n64_instrument *) &src[srcpos];
	ALInstrument *host_instrument = (ALInstrument *) &dst[dstpos];
	const s16 soundCount = (s16)dstEntries(dstpos, sizeof(ALInstrument),
			bankEntries(srcpos + 16, PD_BE16(n64_instrument->soundCount), "sound list"));

	host_instrument->volume = n64_instrument->volume;
	host_instrument->pan = n64_instrument->pan;
	host_instrument->priority = n64_instrument->priority;
	host_instrument->flags = 0;
	host_instrument->tremType = n64_instrument->tremType;
	host_instrument->tremRate = n64_instrument->tremRate;
	host_instrument->tremDepth = n64_instrument->tremDepth;
	host_instrument->tremDelay = n64_instrument->tremDelay;
	host_instrument->vibType = n64_instrument->vibType;
	host_instrument->vibRate = n64_instrument->vibRate;
	host_instrument->vibDepth = n64_instrument->vibDepth;
	host_instrument->vibDelay = n64_instrument->vibDelay;
	host_instrument->bendRange = PD_BE16(n64_instrument->bendRange);
	host_instrument->soundCount = (soundCount);

	dstpos = dstpos + sizeof(ALInstrument) + sizeof(uintptr_t) * (soundCount - 1);

	for (int i = 0; i < soundCount; i++) {
		srcpos = PD_BE32(n64_instrument->soundArray[i]);
		AL_NEXT_ITEM(host_instrument->soundArray[i], convertAudioSound, 15);
	}

	return PD_ALIGN(dstpos, 8);
}

static u32 convertAudioBank(u8 *dst, u32 dstpos, u8 *src, u32 srcpos)
{
	struct n64_bank *n64_bank = (struct n64_bank *) &src[srcpos];
	ALBank *host_bank = (ALBank *) &dst[dstpos];
	const s16 instCount = (s16)dstEntries(dstpos, sizeof(ALBank),
			bankEntries(srcpos + 12, PD_BE16(n64_bank->instCount), "instrument list"));

	host_bank->instCount = (instCount);
	host_bank->flags = 0;
	host_bank->pad = n64_bank->pad;
	host_bank->sampleRate = PD_BE32(n64_bank->sampleRate);

	dstpos = dstpos + sizeof(ALBank) + sizeof(uintptr_t) * (instCount - 1);

	if (n64_bank->percussion) {
		srcpos = PD_BE32(n64_bank->percussion);
		AL_NEXT_ITEM(host_bank->percussion, convertAudioInstrument, 16);
	} else {
		host_bank->percussion = 0;
	}

	for (int i = 0; i < instCount; i++) {
		srcpos = PD_BE32(n64_bank->instArray[i]);
		AL_NEXT_ITEM(host_bank->instArray[i], convertAudioInstrument, 16);
	}

	return PD_ALIGN(dstpos, 8);
}

static u32 convertAudioBankFile(u8 *dst, u8 *src)
{
	struct n64_bankfile *n64_bankfile = (struct n64_bankfile *)src;
	ALBankFile *host_bankfile = (ALBankFile *)dst;
	const s16 bankCount = (s16)bankEntries(4, PD_BE16(n64_bankfile->bankCount), "bank list");

	host_bankfile->revision = PD_BE16(n64_bankfile->revision);
	host_bankfile->bankCount = (bankCount);

	u32 dstpos = sizeof(ALBankFile) + sizeof(uintptr_t) * (bankCount - 1);

	for (int i = 0; i < bankCount; i++) {
		dstpos = PD_ALIGN(dstpos, 8);
		u32 srcpos = PD_BE32(n64_bankfile->bankArray[i]);
		if (!bankHas(srcpos, 12, "bank") || !dstRoom(dstpos, sizeof(ALBank))) {
			host_bankfile->bankArray[i] = NULL;
			continue;
		}
		host_bankfile->bankArray[i] = (void *)(uintptr_t)(dstpos);
		dstpos = convertAudioBank(dst, dstpos, src, srcpos);
	}

	return PD_ALIGN(dstpos, 8);
}

u8 *preprocessALBankFile(u8 *src, u32 size, u32 *outSize)
{
	ptrReset();
	s_srcLen = size;
	s_srcSaid = s_bookSaid = s_dstSaid = 0;

	const u32 dstlen = size * 4; /* pointers widen + full ADPCM books */
	s_dstLen = dstlen;
	u8 *dst = sysMemZeroAlloc(dstlen);

	u32 reallen = convertAudioBankFile(dst, src);
	if (reallen > dstlen || ALIGN16(reallen) > dstlen) {
		/* written past the buffer already: memory is spoiled, so this stays fatal */
		sysLogHackData("a sound bank of %u bytes converts to %u, past its %u byte buffer", size, reallen, dstlen);
		sysFatalError("overflow when trying to preprocess an ALBankFile, size %u dstlen %u reallen %u", size, dstlen, reallen);
	}

	reallen = ALIGN16(reallen);

	if (reallen < dstlen) {
		dst = sysMemRealloc(dst, reallen);
	}

	*outSize = reallen;

	return dst;
}


u8 *preprocessALCMidiHdr(u8 *data, u32 size, u32 *outSize)
{
	(void)data;
	(void)size;
	(void)outSize;
	return NULL;
}

u8 *preprocessSequences(u8 *data, u32 size, u32 *outSize)
{
	/* Perfect Dark sequence table; GoldenEye uses RareALSeqBankFile instead. */
	(void)data;
	(void)size;
	(void)outSize;
	return NULL;
}
