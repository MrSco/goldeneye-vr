/*
 * ROM hack patches (docs/rom-hack-converter.md): IPS, BPS and VCDIFF as
 * xdelta3 writes it without secondary compression. A "rom" mod pack carries
 * a hack's patch, never its cartridge; the game builds the cartridge from
 * the player's own GoldenEye with this at the campaign's start.
 *
 * Everything in a patch is checked against the buffers before it is read or
 * written: a damaged or hostile file fails with a sentence, never a crash.
 */
#ifndef GEVR_PATCH_H
#define GEVR_PATCH_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { GEVR_PATCH_UNKNOWN = 0, GEVR_PATCH_IPS, GEVR_PATCH_BPS, GEVR_PATCH_VCDIFF };

/* GEVR_PATCH_* by the file's first bytes. */
int gevrPatchKind(const uint8_t *patch, size_t len);

/*
 * The target the patch builds from source, malloc'd (the caller frees it),
 * at most maxOut bytes; NULL with a sentence in why.
 */
uint8_t *gevrPatchApply(const uint8_t *source, size_t sourceLen, const uint8_t *patch, size_t patchLen,
                        size_t maxOut, size_t *outLen, char *why, size_t whyLen);

#ifdef __cplusplus
}
#endif

#endif
