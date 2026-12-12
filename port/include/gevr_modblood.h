#ifndef GEVR_MODBLOOD_H
#define GEVR_MODBLOOD_H

#include <PR/gbi.h>
#include "gevr_modapi.h"

#ifdef __cplusplus
extern "C" {
#endif

int gevrModBloodEnabled(void);
int gevrModBloodFirearm(int item);
int gevrModBloodHeadChance(int body);
int gevrModBloodImpact(int room, const float point[3], const float direction[3]);
void gevrModBloodHeadBurst(int room, const float point[3], const float direction[3]);
void gevrModBloodTick(void);
Gfx *gevrModBloodDraw(Gfx *gdl);
int gevrModBloodTexture(const void *key, const unsigned char **rgba, int *width, int *height);

/* The Blood patch's splats (gevr_blood.c) drawn in the pack's art: the frames
 * in a sheet, a frame's corner as texture coordinates, and the sheet's load
 * (pool 0 the splat sheet, 1 the pool sheet). The load adds nothing while
 * the pack's blood is off. */
#define GEVR_MOD_BLOOD_FRAMES 8
void gevrModBloodSplatUV(int frame, int right, int bottom, short *s, short *t);
Gfx *gevrModBloodSplatArt(Gfx *gdl, int pool);

#ifdef __cplusplus
}
#endif
#endif
