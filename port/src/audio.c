#include <PR/ultratypes.h>
#include <stdio.h>
#include <SDL.h>
#include "platform.h"
#include "config.h"
#include "audio.h"
#include "system.h"
#include "net_voice.h"
#include "gevr_modaudio.h"
#include "net_core.h"
#include <string.h>
#ifdef GEVR_WEB
#include <stdatomic.h>
#include <emscripten.h>
#endif

static SDL_AudioDeviceID dev;
static const s16 *nextBuf;
static u32 nextSize = 0;

#ifdef GEVR_WEB
/* Lock-free SharedArrayBuffer ring buffer consumed by audio-worklet.js on the
 * browser's dedicated audio thread: avoids main-thread AudioWorklet stalls and
 * resamples 22050 Hz N64 PCM cleanly to the device rate. */
#define GEVR_WEB_AUDIO_FRAMES 16384u
#define GEVR_WEB_AUDIO_MASK   (GEVR_WEB_AUDIO_FRAMES - 1u)
static s16 s_webAudioRing[GEVR_WEB_AUDIO_FRAMES * 2u];
static _Atomic u32 s_webAudioW;
static _Atomic u32 s_webAudioR;

EMSCRIPTEN_KEEPALIVE uintptr_t gevrWebAudioInfo(int field)
{
	switch (field) {
	case 0: return (uintptr_t)s_webAudioRing;
	case 1: return (uintptr_t)&s_webAudioW;
	case 2: return (uintptr_t)&s_webAudioR;
	case 3: return (uintptr_t)GEVR_WEB_AUDIO_FRAMES;
	case 4: return (uintptr_t)22050u;
	default: return 0;
	}
}
#endif

static s32 bufferSize = 512;
static s32 queueLimit = 8192;
#ifdef GEVR
static s32 sAudioPaused;
/*
 * #229/#226: sound going bit-crushed with an echo, until a restart, on Quest,
 * in Perfect Dark VR too (its #139), which shares this output code. There
 * the Quest's own screen recording captured the game's sound clean while the
 * headset played it crunchy, and ending a recording (which rebuilds Android's
 * audio output) cured it: the fault is past the game, in Android resampling
 * the unusual 22050 Hz stream. So the device is opened at the Quest's own
 * 48000 Hz and the game's 22050 Hz mix is resampled here (SDL_AudioStream),
 * leaving Android nothing to convert; audioReset reopens the stream, as
 * ending a recording did. Audio.OutputRate 22050 restores the old path.
 */
static s32 outputRate = 48000;
static s32 sDeviceRate = 22050;
static SDL_AudioStream *sConvert;
static s32 sAudioStarted;   /* audioInit succeeded: Reset sound may reopen a closed device */
#endif

static s32 audioOpen(void)
{
#ifdef GEVR_WEB
	atomic_store_explicit(&s_webAudioW, 0, memory_order_relaxed);
	atomic_store_explicit(&s_webAudioR, 0, memory_order_relaxed);
	memset(s_webAudioRing, 0, sizeof(s_webAudioRing));
	dev = 1;
	sDeviceRate = 22050;
	sConvert = NULL;
	sysLogPrintf(LOG_NOTE, "audio: web SharedArrayBuffer AudioWorklet ring at 22050 Hz");
	return 0;
#else
	SDL_AudioSpec want, have;
	SDL_zero(want);
#ifdef GEVR
	want.freq = outputRate > 0 ? outputRate : 22050; /* GE mixes at 22050 (OUTPUT_RATE) */
#else
	want.freq = 22020;
#endif
	want.format = AUDIO_S16SYS;
	want.channels = 2;
	want.samples = bufferSize;
	want.callback = NULL;

	dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
	if (dev == 0) {
		sysLogPrintf(LOG_ERROR, "SDL_OpenAudio error: %s", SDL_GetError());
		return -1;
	}
#ifdef GEVR
	sDeviceRate = have.freq;
	if (sConvert) SDL_FreeAudioStream(sConvert);
	sConvert = have.freq != 22050 ? SDL_NewAudioStream(AUDIO_S16SYS, 2, 22050, AUDIO_S16SYS, 2, have.freq) : NULL;
	if (have.freq != 22050 && !sConvert) {
		/* the device holds its rate (no allowed changes): the raw 22050 Hz
		 * mix on it would play ~2.2x fast, so open it at 22050 instead */
		sysLogPrintf(LOG_ERROR, "audio: no 22050 to %d Hz converter: %s; reopening at 22050 Hz", have.freq, SDL_GetError());
		SDL_CloseAudioDevice(dev);
		dev = 0;
		if (want.freq == 22050) {
			return -1;
		}
		outputRate = 22050;
		return audioOpen();
	}
	sysLogPrintf(LOG_NOTE, "audio: %s at %d Hz, the game's 22050 Hz mix %s", SDL_GetCurrentAudioDriver(),
	             have.freq, sConvert ? "resampled here" : "as is");
#endif
	return 0;
#endif
}

s32 audioInit(void)
{
#ifndef GEVR_WEB
	if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
		sysLogPrintf(LOG_ERROR, "SDL audio init error: %s", SDL_GetError());
		return -1;
	}
#endif

	nextBuf = NULL;

	if (audioOpen() != 0) {
		return -1;
	}

#ifdef GEVR
	sAudioPaused = 0;
	sAudioStarted = 1;
#endif
#ifndef GEVR_WEB
	SDL_PauseAudioDevice(dev, 0);
#endif

	return 0;
}

#ifdef GEVR
extern float VrMasterVolume;   /* Master volume (gevr_settings.c), the whole output */

/*
 * Headroom: the N64's mix goes out 6 dB down, on every platform. GoldenEye,
 * like most N64 games, is mixed near full scale - its title and menus measure
 * about -14 LUFS with peaks at 0 dBFS, its levels about -20 (a PC capture,
 * 2026-11-23) - and this port's mixer reproduces it exactly (the envelope
 * mixer matches mupen64plus's alist_envmix_ge), so at unity it played far
 * louder than everything else on an iPhone, iPad or Apple TV (the owner,
 * 2026-11-23). Other N64 ports turn it down the same way: Zelda64Recomp
 * halves every sample before its main volume, Ship of Harkinian's master
 * volume starts at 40%, mupen64plus's at 80%.
 */
#define GEVR_OUTPUT_HEADROOM 0.5f

static void audioQueueRaw(const s16 *buf, u32 bytes);

/* The game's 22050 Hz stereo (and the voices mixed in), at the headroom and
 * Master volume */
static void audioQueue(const s16 *buf, u32 bytes)
{
	f32 v = VrMasterVolume < 0.f ? 0.f : VrMasterVolume > 1.f ? 1.f : VrMasterVolume;
	v *= GEVR_OUTPUT_HEADROOM;
	static s16 scaled[8192];
	const s32 gain = (s32)(v * 32768.f + 0.5f);   /* Q15 */
	while (bytes >= sizeof(s16)) {
		const u32 n = bytes > sizeof(scaled) ? (u32)sizeof(scaled) : bytes & ~1u;
		for (u32 i = 0; i < n / sizeof(s16); i++) {
			scaled[i] = (s16)(((s32)buf[i] * gain) >> 15);
		}
		audioQueueRaw(scaled, n);
		buf += n / sizeof(s16);
		bytes -= n;
	}
}

/* ...to the device at its own rate. */
static void audioQueueRaw(const s16 *buf, u32 bytes)
{
#ifdef GEVR_WEB
	const u32 frames = bytes / 4u;
	if (!frames) return;
	u32 w = atomic_load_explicit(&s_webAudioW, memory_order_relaxed);
	const u32 r = atomic_load_explicit(&s_webAudioR, memory_order_acquire);
	const u32 used = w - r;
	const u32 avail = used < GEVR_WEB_AUDIO_FRAMES ? (GEVR_WEB_AUDIO_FRAMES - used) : 0u;
	const u32 n = frames < avail ? frames : avail;
	for (u32 i = 0; i < n; i++) {
		const u32 idx = ((w + i) & GEVR_WEB_AUDIO_MASK) * 2u;
		s_webAudioRing[idx] = buf[i * 2u];
		s_webAudioRing[idx + 1u] = buf[i * 2u + 1u];
	}
	atomic_store_explicit(&s_webAudioW, w + n, memory_order_release);
	return;
#else
	if (!sConvert) {
		if (SDL_QueueAudio(dev, buf, bytes) != 0) {
			sysLogPrintf(LOG_ERROR, "SDL_QueueAudio: %s", SDL_GetError());
		}
		return;
	}
	if (SDL_AudioStreamPut(sConvert, buf, (int)bytes) != 0) {
		sysLogPrintf(LOG_ERROR, "SDL_AudioStreamPut: %s", SDL_GetError());
		return;
	}
	static s16 out[16384];
	int got;
	while ((got = SDL_AudioStreamGet(sConvert, out, sizeof(out))) > 0) {
		if (SDL_QueueAudio(dev, out, (Uint32)got) != 0) {
			sysLogPrintf(LOG_ERROR, "SDL_QueueAudio: %s", SDL_GetError());
			return;
		}
	}
#endif
}

/* "Reset sound" (the hold-Menu panel): a new output stream, as ending a Quest
 * recording gave Perfect Dark VR's players (#229). */
void audioReset(void)
{
	if (!sAudioStarted) {
		return;
	}
	if (dev) {   /* closed already when a reset before this one failed to reopen it */
		SDL_ClearQueuedAudio(dev);
		SDL_CloseAudioDevice(dev);
		dev = 0;
	}
	nextBuf = NULL;
	nextSize = 0;
	if (audioOpen() != 0) {
		/* Android can refuse the output for a moment (a recording ending):
		 * the old 22050 Hz path rather than silence; pressing again retries */
		s32 rate = outputRate;
		outputRate = 22050;
		if (rate == 22050 || audioOpen() != 0) {
			outputRate = rate;
			sysLogPrintf(LOG_ERROR, "audio: reset could not reopen the output; press Reset sound again");
			return;
		}
	}
	if (!sAudioPaused) {
		SDL_PauseAudioDevice(dev, 0);
	}
	sysLogPrintf(LOG_NOTE, "audio: reset (the output stream was reopened)");
}
#endif

#ifdef GEVR
void audioPause(void)
{
    netVoicePause();
	if (!dev) {
		return;
	}
	sAudioPaused = 1;
	nextBuf = NULL;
	nextSize = 0;
#ifdef GEVR_WEB
	atomic_store_explicit(&s_webAudioR, atomic_load_explicit(&s_webAudioW, memory_order_acquire), memory_order_release);
#else
	SDL_ClearQueuedAudio(dev);
	if (sConvert) SDL_AudioStreamClear(sConvert);
	SDL_PauseAudioDevice(dev, 1);
#endif
	sysLogPrintf(LOG_NOTE, "audio: paused (queue cleared)");
}

void audioResume(void)
{
    netVoiceResume();
	if (!dev) {
		return;
	}
	sAudioPaused = 0;
#ifndef GEVR_WEB
	SDL_PauseAudioDevice(dev, 0);
#endif
	sysLogPrintf(LOG_NOTE, "audio: resumed");
}

void audioShutdown(void)
{
    netVoicePause();
    netVoiceReset();
	if (!dev) {
		return;
	}
	sAudioPaused = 1;
	nextBuf = NULL;
	nextSize = 0;
#ifdef GEVR_WEB
	atomic_store_explicit(&s_webAudioR, atomic_load_explicit(&s_webAudioW, memory_order_acquire), memory_order_release);
#else
	SDL_ClearQueuedAudio(dev);
	SDL_PauseAudioDevice(dev, 1);
	SDL_CloseAudioDevice(dev);
#endif
	dev = 0;
	if (sConvert) SDL_FreeAudioStream(sConvert);
	sConvert = NULL;
	sysLogPrintf(LOG_NOTE, "audio: shutdown");
}

s32 audioIsPaused(void)
{
	return sAudioPaused;
}
#endif

s32 audioGetBytesBuffered(void)
{
#ifdef GEVR
	if (!dev) {
		return 0;
	}
#endif
#ifdef GEVR_WEB
	const u32 w = atomic_load_explicit(&s_webAudioW, memory_order_acquire);
	const u32 r = atomic_load_explicit(&s_webAudioR, memory_order_acquire);
	return (s32)((w - r) * 4u);
#else
#ifdef GEVR
	/* in the game's 22050 Hz stereo frames, which it sizes its audio frames by (osAiGetLength) */
	if (sDeviceRate != 22050) {
		const u64 frames = SDL_GetQueuedAudioSize(dev) / 4;
		return (s32)(frames * 22050 / (u64)sDeviceRate) * 4;
	}
#endif
	return SDL_GetQueuedAudioSize(dev);
#endif
}

s32 audioGetSamplesBuffered(void)
{
	return audioGetBytesBuffered() / 4;
}

void audioSetNextBuffer(const s16 *buf, u32 len)
{
	nextBuf = buf;
	nextSize = len;
}

void audioEndFrame(void)
{
#ifdef GEVR
	if (sAudioPaused || !dev) {
		nextBuf = NULL;
		nextSize = 0;
		return;
	}
#endif
	if (nextBuf && nextSize) {
#ifdef GEVR
        static u64 lastSubmit, lastReport;
        static u32 empty, dropped, minQueued = ~0u, maxQueued, maxGap;
        u64 now = sysGetMicroseconds();
        u32 queued = audioGetSamplesBuffered();
        u32 gap = lastSubmit ? (u32)(now - lastSubmit) : 0;
        if (lastSubmit && !queued) empty++;
        if (queued >= (u32)queueLimit) dropped++;
        if (queued < minQueued) minQueued = queued;
        if (queued > maxQueued) maxQueued = queued;
        if (gap > maxGap) maxGap = gap;
        lastSubmit = now;
        if (!lastReport) lastReport = now;
        if (now - lastReport >= 2000000) {
            extern u32 g_gevrMixClips;   /* mixer.c: dry-mix samples clipped */
            /* synthesizer.c: the update pool and voices (#229) */
            extern void gevrSynStats(u32 *, u32 *, u32 *, u32 *, u32 *, u32 *);
            u32 updFree, updLow, updFailed, voices, orphans, longest;
            gevrSynStats(&updFree, &updLow, &updFailed, &voices, &orphans, &longest);
            sysLogPrintf(LOG_NOTE, "audio queue: frames=%u..%u empty=%u dropped=%u maxgap=%u us clipped=%u"
                         " updates=%u free (low %u, refused %u) voices=%u orphans=%u longest queue=%u",
                         minQueued, maxQueued, empty, dropped, maxGap, g_gevrMixClips,
                         updFree, updLow, updFailed, voices, orphans, longest);
            g_gevrMixClips = 0;
            lastReport = now;
            empty = dropped = maxQueued = maxGap = 0;
            minQueued = ~0u;
        }
#endif
		if (audioGetSamplesBuffered() < queueLimit) {
            static s16 mixed[32768];
            const s16 *out = nextBuf;
            if (nextSize <= sizeof(mixed) && nextSize % (sizeof(s16) * 2) == 0) {
                memcpy(mixed, nextBuf, nextSize);
#ifdef GEVR
                gevrModAudioMix(mixed, nextSize / (sizeof(s16) * 2));
#endif
                netVoiceMix(mixed, nextSize / (sizeof(s16) * 2));
                out = mixed;
            }
#ifdef GEVR
            audioQueue(out, nextSize);
#else
			if (SDL_QueueAudio(dev, out, nextSize) != 0) {
                sysLogPrintf(LOG_ERROR, "SDL_QueueAudio: %s", SDL_GetError());
            }
#endif
#ifdef GEVR
            static s32 reportedPcm;
            if (!reportedPcm) {
                for (u32 i = 0; i < nextSize / sizeof(s16); i++) {
                    if (nextBuf[i] != 0) {
                        sysLogPrintf(LOG_NOTE, "audio: nonzero stereo PCM submitted to SDL at 22050 Hz");
                        reportedPcm = 1;
                        break;
                    }
                }
            }
#endif
		}
		nextBuf = NULL;
		nextSize = 0;
	}
}

/* The launcher has no GoldenEye PCM pump. Keep the same output device fed with
 * small voice-only buffers while players talk in the lobby. */
void audioVoiceIdleTick(void)
{
    if (!dev || sAudioPaused || netGetState() == NET_STATE_INGAME ||
        netGetState() == NET_STATE_OFFLINE || netGetState() == NET_STATE_CONNECTING)
        return;
    if ((u32)audioGetBytesBuffered() >= 441u * sizeof(s16) * 2 * 3) return;
    s16 voice[441 * 2] = {0};
    netVoiceMix(voice, 441);
    audioQueue(voice, sizeof(voice));
}

PD_CONSTRUCTOR static void audioConfigInit(void)
{
	configRegisterInt("Audio.BufferSize", &bufferSize, 0, 1 * 1024 * 1024);
	configRegisterInt("Audio.QueueLimit", &queueLimit, 0, 1 * 1024 * 1024);
#ifdef GEVR
	configRegisterInt("Audio.OutputRate", &outputRate, 0, 192000);
#endif
}
