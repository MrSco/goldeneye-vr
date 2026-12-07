/*
 * The Apple Watch's pause music (docs/apple-watch.md): GoldenEye's watch theme
 * (M_WATCH), played on the watch while the game's watch is up, when the player
 * turns it on there (off by default; owner 2026-12-06).
 *
 * The app ships none of the game's audio: the game renders the theme from the
 * player's own ROM when the watch first asks (GEVR_COMP_CMD_MODEL with
 * GEVR_COMP_MODEL_MUSIC), with a second synthesizer of its own: the same
 * libultra player, instrument bank, reverb and mixer as the game's music, but
 * playing only the theme, so no sound effect or fading level music gets in.
 * Each track of the compact sequence loops forever on its own, at its own
 * length (the drums every bar, the tune over several); cseq.c's hook gives
 * each loop's start and jump back, at their ticks and samples. The theme
 * repeats once every track is in its loop, every least common multiple of
 * their lengths: the watch gets the intro up to there and one whole repeat,
 * which it loops seamlessly.
 *
 * It runs on the game's thread a little at a time (gevrWatchMusicTick, from
 * the companion's gather), between the game's own audio frames: libultra's
 * synthesizer state hangs off the global alGlobals, which is swapped to ours
 * only while ours renders. The mixer runs inline (port mixer.h), so a frame is
 * done when alAudioFrame returns.
 *
 * Sent mono at half the output rate (11025 Hz from 22050) in IMA ADPCM, a
 * quarter of 16-bit PCM: the watch's speaker gains nothing from more. The
 * theme's 3-minute repeat is ~1 MB, sent once: the watch keeps it.
 */
#include <ultra64.h>
#include <PR/libaudio.h>
#include <stdlib.h>
#include <string.h>
#include "music.h"
#include "system.h"
#include "gevr_companion.h"

#define WM_TRACK          0x18      /* M_WATCH (bondconstants.h MUSIC_TRACKS) */
#define WM_HEAP_BYTES     0x80000   /* one player and the reverb; the game's music takes ~390 KB for three and the sounds */
#define WM_FRAME          368       /* samples an audio frame, as the game's (audi.c g_FrameSize at 22050 Hz) */
#define WM_FRAMES_A_TICK  6         /* ~0.1 s of music a game frame: a millisecond or two of CPU */
/* GoldenEye's theme repeats every 3 minutes: its tracks loop at 1536 to
 * 18432 ticks and one from tick 3072 at 15360, so they line up again only at
 * their least common multiple, 92160 ticks (186 s with the 3072 before).
 * Past this the whole render loops. */
#define WM_MAX_SECONDS    240
#define WM_MAX_EVENTS     1024
#define WM_FORMAT         1

extern ALGlobals *alGlobals;
extern ALBank *g_musicInstrumentBufferPtr;
extern s16 g_musicDefaultTrackVolume[];
extern s32 CUSTOM_FX_PARAMS_N[];
extern u8 *g_RomFile;
extern u32 g_RomFileSize;
extern void (*gevrCSeqLoopHook)(ALCSeq *seq, u32 track, int jump);
u32 gevrMusicSequenceCapacity(void);
s32 gevrMusicDecodeSequence(s32 track, u8 *dst);
u32 gevrMusicSequenceHash(s32 track);

enum { WM_IDLE, WM_RENDERING, WM_DONE, WM_FAILED };

static int s_state = WM_IDLE;
static int s_wanted;                /* asked for while rendering: sent when done */
static u8 *s_heapMem;
static u8 *s_seqData;
static ALHeap s_heap;
static ALGlobals s_globals;
static ALCSPlayer s_player;
static ALCSeq s_seq;
static Acmd *s_cmd;
static s16 s_out[WM_FRAME * 2];
static s16 *s_pcm;                  /* mono, half rate */
static u32 s_pcmLen, s_pcmCap;
static u32 s_rate;                  /* the synthesizer's output rate */
/* the loops as played (cseq.c's hook): each event's track, kind, tick and sample */
typedef struct { u8 track, jump; u32 tick; s32 sample; } WmEvent;
static WmEvent s_events[WM_MAX_EVENTS];
static int s_eventCount;
static u32 s_tracks;                /* the sequence's tracks at the start */
static u32 s_introSamples, s_loopSamples;
static u8 *s_blob;                  /* the encoded music, kept to send again */
static int s_blobSize;
static u8 s_dmaPad[0x400];

/* the bank's samples straight from the resident ROM: the decoder reads a few
 * bytes past a request, so one near the ROM's end comes from a padded copy */
static uintptr_t wmDma(uintptr_t addr, s32 len, void *state)
{
    const uintptr_t rom = (uintptr_t)g_RomFile;

    (void)state;
    if (!g_RomFile || len <= 0 || addr < rom || addr - rom >= g_RomFileSize)
    {
        memset(s_dmaPad, 0, sizeof(s_dmaPad));
        return (uintptr_t)s_dmaPad;
    }
    if (addr - rom + (u32)len + 16 <= g_RomFileSize)
        return addr;
    memset(s_dmaPad, 0, sizeof(s_dmaPad));
    if (len > (s32)sizeof(s_dmaPad) - 16)
        len = (s32)sizeof(s_dmaPad) - 16;
    if (addr - rom + (u32)len > g_RomFileSize)
        len = (s32)(g_RomFileSize - (addr - rom));
    memcpy(s_dmaPad, (const void *)addr, (size_t)len);
    return (uintptr_t)s_dmaPad;
}

static ALDMAproc wmDmaNew(void *state)
{
    (void)state;
    return wmDma;
}

/* cseq.c: a loop's start (0), a forever loop's jump back (1), a counted loop's
 * end (2), a track's end (3), in our sequence */
static void wmLoopHook(ALCSeq *seq, u32 track, int jump)
{
    WmEvent *e;

    if (seq != &s_seq || alGlobals != &s_globals || s_eventCount >= WM_MAX_EVENTS || track > 15)
        return;
    e = &s_events[s_eventCount++];
    e->track = (u8)track;
    e->jump = (u8)jump;
    e->tick = seq->lastTicks + seq->evtDeltaTicks[track];   /* as alCSeqNextEvent will count it */
    e->sample = s_globals.drvr.paramSamples;                /* its own sample (alAudioFrame's handler loop) */
}

static u64 wmGcd(u64 a, u64 b)
{
    while (b)
    {
        u64 t = a % b;
        a = b;
        b = t;
    }
    return a;
}

/* the sample of track's event of a kind at tick, -1: not played yet */
static s32 wmSampleAt(int track, u32 tick)
{
    for (int i = 0; i < s_eventCount; i++)
        if (s_events[i].track == track && s_events[i].tick == tick && (s_events[i].jump == 0 || s_events[i].jump == 1))
            return s_events[i].sample;
    return -1;
}

/* 1 once the theme's repeat is known and rendered: s_introSamples, s_loopSamples
 * (output samples). Every track at the start must have ended or be looping
 * forever; a forever loop's length is its first jump's tick less its last
 * start before it. */
static int wmFindLoop(void)
{
    u32 start[16], period[16], forever = 0, ended = 0, base = 0;
    int m = -1;
    u64 repeat = 1;
    u32 t0, t1;
    s32 s0, s1;

    memset(start, 0, sizeof(start));
    memset(period, 0, sizeof(period));
    for (int i = 0; i < s_eventCount; i++)
    {
        const WmEvent *e = &s_events[i];
        const u32 bit = 1u << e->track;

        if (e->jump == 0 && !(forever & bit))
            start[e->track] = e->tick;
        else if (e->jump == 1 && !(forever & bit))
        {
            forever |= bit;
            period[e->track] = e->tick - start[e->track];
        }
        else if (e->jump == 3)
        {
            ended |= bit;
            if (e->tick > base)
                base = e->tick;
        }
    }
    if (s_tracks & ~(forever | ended))
        return 0;           /* a track yet to end or loop */
    if (!forever)
        return 0;           /* nothing loops: the sequence's end decides */
    for (int k = 0; k < 16; k++)
    {
        if (!(forever & (1u << k)))
            continue;
        if (period[k] == 0)
            return 0;
        if (start[k] > base)
            base = start[k];
        repeat = repeat / wmGcd(repeat, period[k]) * period[k];
        if (repeat > 0x7FFFFFFF)
            return 0;
    }
    /* the repeat starts and ends on one loop's own starts and jumps, played at
     * those exact ticks: the loop that starts last (its start is the repeat's,
     * the shortest intro), else the longest */
    for (int k = 0; k < 16; k++)
    {
        if (!(forever & (1u << k)))
            continue;
        if (m < 0 || (start[k] == base) > (start[m] == base) ||
            ((start[k] == base) == (start[m] == base) && period[k] > period[m]))
            m = k;
    }
    t0 = start[m] + (u32)(((u64)(base - start[m]) + period[m] - 1) / period[m]) * period[m];
    t1 = t0 + (u32)repeat;
    s0 = wmSampleAt(m, t0);
    s1 = wmSampleAt(m, t1);
    if (s0 < 0 || s1 <= s0)
        return 0;
    s_introSamples = (u32)s0;
    s_loopSamples = (u32)(s1 - s0);
    sysLogPrintf(LOG_NOTE, "watch music: tracks %x loop forever, %x end; the theme repeats every %u ticks from tick %u (track %d's loop)",
                 forever, ended, (u32)repeat, t0, m);
    return 1;
}

static void wmFree(void)
{
    free(s_heapMem);
    free(s_seqData);
    free(s_cmd);
    free(s_pcm);
    s_heapMem = s_seqData = NULL;
    s_cmd = NULL;
    s_pcm = NULL;
    s_pcmLen = s_pcmCap = 0;
}

static void wmStart(void)
{
    ALGlobals *game = alGlobals;
    ALSynConfig syn;
    ALSeqpConfig seqp;
    u32 cap = gevrMusicSequenceCapacity();

    s_state = WM_FAILED;
    if (game == NULL || g_musicInstrumentBufferPtr == NULL || cap == 0 || !g_RomFile)
    {
        sysLogPrintf(LOG_NOTE, "watch music: the game's music is not up");
        return;
    }
    s_rate = (u32)game->drvr.outputRate;
    s_heapMem = (u8 *)calloc(1, WM_HEAP_BYTES);
    s_seqData = (u8 *)calloc(1, cap + 16);
    s_cmd = (Acmd *)calloc(4096, sizeof(Acmd));
    s_pcmCap = (s_rate / 2) * WM_MAX_SECONDS + WM_FRAME;
    s_pcm = (s16 *)malloc(sizeof(s16) * s_pcmCap);
    if (!s_heapMem || !s_seqData || !s_cmd || !s_pcm || s_rate < 8000 || !gevrMusicDecodeSequence(WM_TRACK, s_seqData))
    {
        sysLogPrintf(LOG_NOTE, "watch music: cannot start (rate %u)", s_rate);
        wmFree();
        return;
    }
    alHeapInit(&s_heap, s_heapMem, WM_HEAP_BYTES);
    memset(&syn, 0, sizeof(syn));
    syn.maxVVoices = 0;
    syn.maxPVoices = 0x18;
    syn.maxUpdates = 0x80;
    syn.dmaproc = wmDmaNew;
    syn.fxType = AL_FX_CUSTOM;
    syn.params = CUSTOM_FX_PARAMS_N;
    syn.outputRate = (s32)s_rate;
    syn.heap = &s_heap;
    seqp.maxVoices = 0x10;
    seqp.maxEvents = 0x40;
    seqp.maxChannels = 16;
    seqp.heap = &s_heap;
    seqp.initOsc = NULL;
    seqp.updateOsc = NULL;
    seqp.stopOsc = NULL;

    /* ours while it is set up: the player registers with alGlobals' synthesizer */
    memset(&s_globals, 0, sizeof(s_globals));
    alGlobals = &s_globals;
    alSynNew(&s_globals.drvr, &syn);
    alCSPNew(&s_player, &seqp);
    alSeqpSetBank((ALSeqPlayer *)&s_player, g_musicInstrumentBufferPtr);   /* as music.c does */
    alCSeqNew(&s_seq, s_seqData);
    alCSPSetSeq(&s_player, &s_seq);
    alCSPSetVol(&s_player, g_musicDefaultTrackVolume[WM_TRACK]);
    alCSPPlay(&s_player);
    alGlobals = game;

    s_pcmLen = 0;
    s_eventCount = 0;
    s_introSamples = s_loopSamples = 0;
    s_tracks = s_seq.validTracks;
    s_state = WM_RENDERING;
    sysLogPrintf(LOG_NOTE, "watch music: rendering the watch theme at %u Hz", s_rate);
}

/* IMA ADPCM, 4 bits a sample, low nibble first, from predictor 0 and step 0 */
static const s16 s_imaStep[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97,
    107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796,
    876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428,
    4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350,
    22385, 24623, 27086, 29794, 32767,
};
static const s8 s_imaIndex[16] = { -1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8 };

static void wmEncode(u8 *out, const s16 *in, u32 n)
{
    s32 predictor = 0, index = 0;

    for (u32 i = 0; i < n; i++)
    {
        s32 step = s_imaStep[index], diff = in[i] - predictor, code = 0, delta = step >> 3;

        if (diff < 0)
        {
            code = 8;
            diff = -diff;
        }
        if (diff >= step) { code |= 4; diff -= step; delta += step; }
        step >>= 1;
        if (diff >= step) { code |= 2; diff -= step; delta += step; }
        step >>= 1;
        if (diff >= step) { code |= 1; delta += step; }
        predictor += (code & 8) ? -delta : delta;
        if (predictor > 32767) predictor = 32767;
        if (predictor < -32768) predictor = -32768;
        index += s_imaIndex[code];
        if (index < 0) index = 0;
        if (index > 88) index = 88;
        if (i & 1)
            out[i >> 1] |= (u8)(code << 4);
        else
            out[i >> 1] = (u8)code;
    }
}

static void put32(u8 *p, u32 v)
{
    p[0] = (u8)v;
    p[1] = (u8)(v >> 8);
    p[2] = (u8)(v >> 16);
    p[3] = (u8)(v >> 24);
}

/* the intro and one loop, normalised, encoded */
static void wmFinish(void)
{
    u32 intro = s_introSamples / 2, loop = s_loopSamples / 2, total, peak = 1;
    float gain;

    if (loop == 0)
    {
        intro = 0;
        loop = s_pcmLen;    /* no repeat found (the cap, or the sequence ended): the whole render */
    }
    total = intro + loop;
    if (total > s_pcmLen)
        total = s_pcmLen, loop = total - intro;
    for (u32 i = 0; i < total; i++)
    {
        u32 a = (u32)(s_pcm[i] < 0 ? -s_pcm[i] : s_pcm[i]);
        if (a > peak)
            peak = a;
    }
    gain = 29000.0f / (float)peak;     /* about -1 dB: the watch sets the level */
    if (gain > 8.0f)
        gain = 8.0f;
    for (u32 i = 0; i < total; i++)
        s_pcm[i] = (s16)((float)s_pcm[i] * gain);

    /* header (24 bytes): "GEWM", u8 format, u8 0, u16 0, u32 rate, u32 intro
     * samples, u32 loop samples, u32 0; then the ADPCM, the intro then the loop */
    s_blobSize = 24 + (int)((total + 1) / 2);
    if (total < s_rate / 4 || s_blobSize > GEVR_COMP_MUSIC_MAX || peak < 64)
    {
        sysLogPrintf(LOG_NOTE, "watch music: no usable theme (%u samples, peak %u, %d loop events)", total, peak, s_eventCount);
        s_state = WM_FAILED;
        wmFree();
        return;
    }
    s_blob = (u8 *)calloc(1, (size_t)s_blobSize);
    if (!s_blob)
    {
        s_state = WM_FAILED;
        wmFree();
        return;
    }
    memcpy(s_blob, "GEWM", 4);
    s_blob[4] = WM_FORMAT;
    put32(s_blob + 8, s_rate / 2);
    put32(s_blob + 12, intro);
    put32(s_blob + 16, loop);
    wmEncode(s_blob + 24, s_pcm, total);
    sysLogPrintf(LOG_NOTE, "watch music: %.2f s intro, %.2f s loop (%d loop events), %d bytes",
                 intro / (s_rate / 2.0f), loop / (s_rate / 2.0f), s_eventCount, s_blobSize);
    wmFree();
    s_state = WM_DONE;
}

void gevrWatchMusicTick(void)
{
    ALGlobals *game;
    void (*hook)(ALCSeq *, u32, int);

    if (s_state == WM_DONE && s_wanted)
    {
        s_wanted = 0;
        gevrCompanionPostMusic(s_blob, s_blobSize);
    }
    if (s_state != WM_RENDERING)
        return;
    game = alGlobals;
    hook = gevrCSeqLoopHook;
    alGlobals = &s_globals;
    gevrCSeqLoopHook = wmLoopHook;
    for (int f = 0; f < WM_FRAMES_A_TICK && s_state == WM_RENDERING; f++)
    {
        s32 len = 0;

        memset(s_out, 0, sizeof(s_out));
        alAudioFrame(s_cmd, &len, s_out, WM_FRAME);
        /* mono at half the rate: each pair of stereo samples averaged */
        for (int i = 0; i + 1 < WM_FRAME && s_pcmLen < s_pcmCap; i += 2)
        {
            s32 sum = (s32)s_out[i * 2] + s_out[i * 2 + 1] + s_out[i * 2 + 2] + s_out[i * 2 + 3];
            s_pcm[s_pcmLen++] = (s16)(sum / 4);
        }
        if (wmFindLoop() || s_pcmLen >= s_pcmCap - WM_FRAME / 2 ||
            (s_pcmLen > s_rate && alCSPGetState(&s_player) == AL_STOPPED))
        {
            /* our synthesizer is done with: the game's alGlobals back before the heap goes */
            alGlobals = game;
            gevrCSeqLoopHook = hook;
            wmFinish();
            return;
        }
    }
    alGlobals = game;
    gevrCSeqLoopHook = hook;
}

void gevrWatchMusicWant(void)
{
    if (s_state == WM_IDLE)
        wmStart();
    s_wanted = 1;   /* sent from the tick once rendered (now, if it is) */
}

uint16_t gevrWatchMusicHash(void)
{
    static uint16_t hash;
    static int known;

    if (!known && g_musicInstrumentBufferPtr != NULL)
    {
        u32 h = gevrMusicSequenceHash(WM_TRACK) ^ (WM_FORMAT * 0x9E3779B9u);
        hash = (uint16_t)(h ^ (h >> 16));
        if (!hash)
            hash = 1;
        known = 1;
    }
    return known ? hash : 0;
}
