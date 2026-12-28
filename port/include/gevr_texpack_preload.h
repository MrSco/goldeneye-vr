#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/* Queue an ordinary I8 font glyph while the ROM's font tables load. The
 * pixels are hashed immediately; no pointer into the stage pool is retained. */
void gevrTexpackPreloadGlyph(const unsigned char *pixels, int width, int height);

/* Read the cartridge font's glyph descriptors during ROM binding, before
 * stage initialization. No ROM data is copied or retained by the loader. */
void gevrTexpackPreloadFont(const unsigned char *data, unsigned int size);

/* The gun barrel behind the file select and in the eye intro (title2.c): one 8-bit picture,
 * a texture a line on the cartridge, so packs have a picture for each line. */
#define GEVR_BACKDROP_W 440
#define GEVR_BACKDROP_H 299

/* Warm the pack's pictures of its lines from the ROM's RLE image. */
void gevrTexpackPreloadBackground(const unsigned char *data, unsigned int size);

#ifdef __cplusplus
}
#endif
