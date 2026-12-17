#pragma once
#include <stdio.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Import a patch, local cartridge or ROM pack. Caller retains the stream. */
int gevrRomHackImport(FILE *src, const char *label, const char *basePath, const char *dataDir, char *why, size_t whyLen);
#ifdef __cplusplus
}
#endif
