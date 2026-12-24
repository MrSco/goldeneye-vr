#include "gevr_modaudio.h"
#include "gevr_modpack.h"
#include <stdlib.h>
#include <string.h>

extern uint16_t sndGetSfxSlotFirstNaturalVolume(void);

enum { SAMPLE_COUNT = 16, VOICE_COUNT = 8, RATE = 22050, MAX_BYTES = RATE * 2 * 2 };

typedef struct {
    char owner[GEVR_MOD_ID_MAX + 1], name[64];
    unsigned char *pcm;
    unsigned frames;
} ModSample;

typedef struct {
    const ModSample *sample;
    unsigned cursor;
    float volume;
} ModVoice;

static ModSample samples[SAMPLE_COUNT];
static ModVoice voices[VOICE_COUNT];
static unsigned loaded, attempts, playing;

static uint32_t read32(const unsigned char *bytes)
{
    return bytes[0] | (uint32_t)bytes[1] << 8 | (uint32_t)bytes[2] << 16 | (uint32_t)bytes[3] << 24;
}

static int readWave(FILE *file, ModSample *sample)
{
    unsigned char header[44];
    if (fread(header, 1, sizeof(header), file) != sizeof(header) || memcmp(header, "RIFF", 4)
        || memcmp(header + 8, "WAVEfmt ", 8) || read32(header + 16) != 16
        || read32(header + 20) != 0x00010001 || read32(header + 24) != RATE
        || read32(header + 28) != RATE * 2 || read32(header + 32) != 0x00100002
        || memcmp(header + 36, "data", 4)) return 0;
    const uint32_t size = read32(header + 40);
    if (!size || size > MAX_BYTES || size % 2 || read32(header + 4) != size + 36) return 0;
    unsigned char *pcm = malloc(size);
    if (!pcm) return 0;
    if (fread(pcm, 1, size, file) != size || fgetc(file) != EOF || ferror(file)) {
        free(pcm);
        return 0;
    }
    sample->pcm = pcm;
    sample->frames = size / 2;
    return 1;
}

static const ModSample *findSample(const char *owner, const char *name)
{
    for (unsigned index = 0; index < loaded; index++) {
        if (!strcmp(owner, samples[index].owner) && !strcmp(name, samples[index].name)) return &samples[index];
    }
    return NULL;
}

int gevrModAudioLoad(const char *owner, const char *name)
{
    char path[1024];
    const char *root = gevrModsRoot();
    if (!root || !*root || !*owner || strlen(owner) > GEVR_MOD_ID_MAX || !*name || strlen(name) >= sizeof(samples[0].name)
        || name[strspn(name, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")]) return 0;
    if (findSample(owner, name)) return 1;
    if (loaded == SAMPLE_COUNT || attempts >= SAMPLE_COUNT * 2) return 0;
    attempts++;
    const int length = snprintf(path, sizeof(path), "%s/%s/assets/audio/sfx_%s.wav", root, owner, name);
    if (length <= 0 || (size_t)length >= sizeof(path)) return 0;
    FILE *file = fopen(path, "rb");
    if (!file) return 0;
    ModSample *sample = &samples[loaded];
    const int ok = readWave(file, sample);
    fclose(file);
    if (!ok) return 0;
    strcpy(sample->owner, owner);
    strcpy(sample->name, name);
    loaded++;
    return 1;
}

int gevrModAudioPlay(const char *owner, const char *name, float volume)
{
    const ModSample *sample = findSample(owner, name);
    if (!sample || playing == VOICE_COUNT || !(volume >= 0 && volume <= 1)) return 0;
    voices[playing++] = (ModVoice){ sample, 0, volume };
    return 1;
}

void gevrModAudioMix(int16_t *stereo, unsigned frames)
{
    if (!playing) return;
    const unsigned volume = sndGetSfxSlotFirstNaturalVolume();
    const float gain = volume >= 32767 ? 1.0f : volume / 32767.0f;
    for (unsigned frame = 0; frame < frames && playing; frame++) {
        float sum = 0;
        for (unsigned index = playing; index > 0; index--) {
            ModVoice *voice = &voices[index - 1];
            const unsigned char *bytes = voice->sample->pcm + 2 * voice->cursor;
            const int value = bytes[0] | bytes[1] << 8;
            sum += (value >= 32768 ? value - 65536 : value) * voice->volume;
            if (++voice->cursor == voice->sample->frames) *voice = voices[--playing];
        }
        for (unsigned channel = 0; channel < 2; channel++) {
            const int mixed = *stereo + (int)(sum * gain);
            *stereo++ = mixed > 32767 ? 32767 : mixed < -32768 ? -32768 : mixed;
        }
    }
}

void gevrModAudioReset(void)
{
    playing = attempts = 0;
    while (loaded) free(samples[--loaded].pcm);
}
