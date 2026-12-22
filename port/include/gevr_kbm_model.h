/*
 * The keyboard and mouse for the watch's Controls page, shown to a player on
 * them (the flat games only): the data tools/gevr_kbm_model_gen.py writes to
 * port/src/gevr_kbm_model_data.c. src/game/gevr_touch.c draws it
 * (gevrKbmRender), with the Touch controllers' vertex format and batches
 * (gevr_touch_model.h), its positions gevrKbmFine times the page's.
 *
 * Parts: what stays still, the mouse's two buttons and its wheel, then each
 * key, which go in along down; gevrKbmKeyCodes has the keys' SDL scancodes.
 */

#ifndef GEVR_KBM_MODEL_H
#define GEVR_KBM_MODEL_H

#include "gevr_touch_model.h"

enum {
    GEVR_KBM_BODY,
    GEVR_KBM_LMB,
    GEVR_KBM_RMB,
    GEVR_KBM_WHEEL,
    GEVR_KBM_KEYS,
    GEVR_KBM_PARTS = GEVR_KBM_KEYS + 87
};

typedef struct {
    const GevrTouchVert *verts;
    const u16 *batches;
    u16 nverts;
    u16 nbatches;
    u16 nstream;
    u16 ntris;
    f32 down[3];
} GevrKbmMesh;

extern const GevrKbmMesh gevrKbmMesh;
extern const u16 gevrKbmKeyCodes[GEVR_KBM_PARTS - GEVR_KBM_KEYS][2];   /* 0: none */
extern const f32 gevrKbmFine;
extern const f32 gevrKbmKeyTravel;     /* model units, fine */
extern const f32 gevrKbmMouseTravel;

#endif
