#pragma once
#include <stdio.h>
#ifdef __cplusplus
extern "C" {
#endif
/* A scan returns 1 for a choice, 0 for success or -1 for an error.
 * The compressed bytes stay in memory until selection or cancellation so
 * a non-seekable Android descriptor can be closed after one read. */
#define GEVR_HACK_CHOICES 128
typedef struct gevrHackChoices {
    unsigned char *data;
    size_t size;
    int count, selected;
    unsigned entries[GEVR_HACK_CHOICES];
    char names[GEVR_HACK_CHOICES][256];
} gevrHackChoices;
void gevrHackClear(gevrHackChoices *choices);
/* Pass a zeroed choices object. Resume with src=NULL and selected set. */
int gevrRomHackImport(FILE *src, const char *label, const char *basePath, const char *dataDir, gevrHackChoices *choices, char *why, size_t whyLen);
#ifdef __cplusplus
}
#endif
