#ifndef GEVR_MODAUDIO_H
#define GEVR_MODAUDIO_H

#include <stdint.h>

int gevrModAudioLoad(const char *owner, const char *name);
int gevrModAudioPlay(const char *owner, const char *name, float volume);
void gevrModAudioMix(int16_t *stereo, unsigned frames);
void gevrModAudioReset(void);

#endif
