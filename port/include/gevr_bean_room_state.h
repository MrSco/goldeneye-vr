#ifndef GEVR_BEAN_ROOM_STATE_H
#define GEVR_BEAN_ROOM_STATE_H
#include <stdint.h>
/* Host-only room material: select fog at draw time, without rewriting lists. */
#define G_GEVR_ROOM_STATE 0x6c
/* w0 bits 2-3 of a level batch's G_GEVR_ROOM_STATE (DAB writeLeaf(), the
 * faces of markBacked() and markFights()): FACES culls the batch's backs;
 * BACKS draws only its backs, pushed away from the eye (gfx_pc.cpp) */
#define GEVR_ROOM_FACES 4
#define GEVR_ROOM_BACKS 8
/* w0 bit 4: a level batch GoldenEye draws without fog (DAB gebeanstage.c
 * nofog: a room list whose render mode is neither G_RM_PASS nor fog, as
 * Caverns' water's G_RM_AA_ZB_OPA_SURF); its own mode, no fog */
#define GEVR_ROOM_NOFOG 16
/* w0 bit 5: a level batch fogged by its distance from the eye, not its depth
 * (DAB's backdrop: a band of peaks round the level is as far at the view's
 * edges as in its middle, and fogged by depth its haze moved as the head
 * turned) */
#define GEVR_ROOM_RADIAL 32
/* A view's Bean state, put at its start (gevrBeanWorldViewMark, bg.c): w1 a
 * struct gevrBeanViewState in the frame's dyn buffer. The display list plays
 * after every view of the frame is built, so state read live then was the
 * last view's: split-screen Dam fogged every screen by one player's place,
 * and one screen's camera outside the level culled the others' backs. */
#define G_GEVR_BEAN_VIEW 0x67
struct gevrBeanViewState {
    float line[2];          /* gevrBeanRoomFog()'s line, if fog */
    uint8_t rgb[3];
    uint8_t fog;            /* gevrBeanRoomFog() said there is fog */
    uint8_t cullOutside;    /* gevrBeanWorldCullsBackFaces() */
};
/* A fading chr's Bean draws (chrRenderProp's PropType 8 env alpha, which the
 * game's render mode carries for its own lists): w1 the alpha, 255 ends it. */
#define G_GEVR_BEAN_FADE 0x6D
/* Bean model lists under the game's node state (DAB xblaMeshApplyNodeMode,
 * xblaMeshSetSpanMode): the game sets a node's render mode for the list it
 * replaces (room shade, prop and gun tints, fades); Bean's list keeps it.
 * w0's low byte is the op. ON/OFF are put around the list by the game
 * (model.c, objecthandler.c), SAVE/APPLY/END by the list itself, so a list
 * drawn without ON keeps its own state. An APPLY's w0 bits 8+ are flags and
 * w1 is the list's own render mode (the G_GEVR_ROOM_STATE word). */
#define G_GEVR_NODE_STATE 0x68
enum { GEVR_NODE_OFF, GEVR_NODE_ON, GEVR_NODE_SAVE, GEVR_NODE_APPLY, GEVR_NODE_END,
       GEVR_NODE_CULL,     /* w1 1: the model list culls its backs (gevrBeanCameraInside), 0 ends it */
       GEVR_NODE_PASS,     /* w1 1: only the list's solid batches, 2: only its XLU ones, 0: all */
       GEVR_NODE_ONTOP,    /* w1 1: a prop the game draws without depth on purpose (propobj.c,
                            * its flags2 0x10000): its lists follow, 0 ends it */
       GEVR_NODE_CORE };   /* w1 1: a soft cut-out's solid core, cut at 3/4 alpha not the edge's 0.19
                            * (DAB G_ALPHA_CORE_EXT: hair, lenses), 0 ends it */
#define GEVR_NODE_COMBINE 0x100  /* the node's combiner */
#define GEVR_NODE_SPAN 0x200     /* the node's first cycle, the list's second */
#define GEVR_NODE_CUT 0x400      /* a cut-out: prim alpha 0 (props' PropType 9 adds it) */
#define GEVR_NODE_XLU 0x800      /* translucent: spans a fading node too */
static inline uint32_t gevrBeanRoomMode(uint32_t mode, int fog)
{
    /* G_RM_FOG_SHADE_A shifts signed 3 into bit 30 in the SDK macro.
     * Use unsigned operands so the host command construction is defined. */
    const uint32_t fogMode = GBL_c1((uint32_t)G_BL_CLR_FOG, (uint32_t)G_BL_A_SHADE,
                                   (uint32_t)G_BL_CLR_IN, (uint32_t)G_BL_1MA);
    return (mode & ~0xcccc0000u) | (fog ? fogMode : G_RM_PASS);
}
#endif
