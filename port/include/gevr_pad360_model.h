/*
 * The Xbox 360 gamepad for the watch's Controls page, shown in place of the
 * Touch controllers while a gamepad is connected: the data
 * tools/gevr_pad360_model_gen.py writes to port/src/gevr_pad360_model_data.c.
 * src/game/gevr_touch.c draws it (gevrPadRender), with the Touch
 * controllers' vertex format and batches (gevr_touch_model.h).
 *
 * A part other than the body moves as the pad's control does: a trigger
 * turns about its pivot round axis; a stick and the d-pad tilt about pivot
 * round axis (forward and back) and axis2 (side to side), and a stick's click
 * pushes it in; the bumpers and the buttons go in along axis.
 */

#ifndef GEVR_PAD360_MODEL_H
#define GEVR_PAD360_MODEL_H

#include "gevr_touch_model.h"

enum {
    GEVR_PAD_BODY,
    GEVR_PAD_LT,
    GEVR_PAD_RT,
    GEVR_PAD_LB,
    GEVR_PAD_RB,
    GEVR_PAD_LSTICK,
    GEVR_PAD_RSTICK,
    GEVR_PAD_DPAD,
    GEVR_PAD_A,
    GEVR_PAD_B,
    GEVR_PAD_X,
    GEVR_PAD_Y,
    GEVR_PAD_BACK,
    GEVR_PAD_START,
    GEVR_PAD_GUIDE,
    GEVR_PAD_PARTS
};

typedef struct {
    const GevrTouchVert *verts;
    const u16 *batches;
    u16 nverts;
    u16 nbatches;
    u16 nstream;
    u16 ntris;
    GevrTouchPart parts[GEVR_PAD_PARTS];
} GevrPadMesh;

extern const GevrPadMesh gevrPad360Mesh;
extern const f32 gevrPadTriggerAngle;   /* radians, at full pull */
extern const f32 gevrPadStickAngle;     /* radians, at full push */
extern const f32 gevrPadDpadAngle;      /* radians, a direction held */
extern const f32 gevrPadButtonTravel;   /* model units */
extern const f32 gevrPadBumperTravel;
extern const f32 gevrPadStickTravel;

#endif
