#ifndef _OTHERMODEMICROCODE_H_
#define _OTHERMODEMICROCODE_H_
#include <ultra64.h>
#include "bondview.h"

#include "bondtypes.h"


#ifdef GEVR
/*
 * A texture config's index is an image number until texLoad swaps in the
 * loaded texture's address. Retail tells them apart at its own image count
 * (0xBB9); a hack's table runs to 4096 (Goldfinger has 3915), and no
 * address is that low.
 */
#define NUM_TEXTURES  0x1000U
#else
#define NUM_TEXTURES  0xBB9U
#endif

void texSelect(Gfx **gdlptr, struct sImageTableEntry *tconfig, u32 arg2, s32 arg3, u32 ulst);

#endif
