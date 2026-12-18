#ifndef GEVR_ROMMEASURE_H
#define GEVR_ROMMEASURE_H
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Given normalized big-endian ROMs and a verified retail US base, write
 * comma-separated layout fields including romsize, without enclosing braces.
 * Returns zero on success, -1 with a diagnostic on failure. */
int gevrRomMeasure(const uint8_t *base, size_t baseLen, const uint8_t *hack, size_t hackLen,
                   char *json, size_t cap, char *why, size_t whyLen);

#ifdef __cplusplus
}
#endif
#endif
