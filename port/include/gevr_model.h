#ifndef _GEVR_MODEL_H_
#define _GEVR_MODEL_H_

#include <PR/ultratypes.h>

/*
 * Model files (the C*Z, G*Z and P*Z cartridge files): cartridge layout to
 * host layout.
 *
 * A model file is a tree of ModelNode records, each with a rodata record of
 * its opcode's type, plus vertex arrays, embedded texture data and display
 * lists. Every reference between them is a 4-byte segment-5 address
 * (0x05000000 | offset into the file) that the game turns into a pointer at
 * load, and every field is big-endian. On this host a pointer slot is 8
 * bytes, a display list command is 16 rather than 8, and the fields need
 * swapping, so the file cannot be used where it was decompressed.
 *
 * gevrModelConvert() walks the tree from the root the way the game's own
 * modelPromoteNodeOffsetsToPointers() does, finds every block, and rebuilds
 * the file in host layout in place: records widened, fields swapped, display
 * lists doubled, and every segment-5 reference rewritten to the block's new
 * offset. References stay segment-5 offsets - the game adds the base itself,
 * and keeps display list references as offsets for the renderer to resolve
 * through segment 5. Blocks keep their order, so the display lists stay at
 * the tail of the file where the game's post-load texture pass expects them.
 *
 * tools/gevr_model_probe.py performs the same walk on a cartridge file on
 * the host and prints what it finds; the record sizes here were checked
 * against it for a prop, a character and a gun.
 */

struct ModelFileHeader;

/*
 * Set by load_object_fill_header() around its file load and consumed by
 * load_resource(), which is where the decompressed bytes and the room to
 * grow them are both in hand. It carries the switch and texture counts the
 * file itself does not store.
 */
extern struct ModelFileHeader *gevrModelPendingHeader;

/* Optional target for the private watch-grip load only. Its embedded watch
 * faces are omitted; shared weapon models and the regular watch arm retain
 * their geometry. The caller restores this after load_object_fill_header(). */
extern struct ModelFileHeader *gevrModelWatchGripHeader;

/* Optional target for a private load that keeps one texture's triangles only
 * (gevr_oddjobhat.c: Oddjob's hat out of his head's list). Every other face
 * command is struck out before the texture markers are expanded; the
 * matrices, vertex loads and state stay. Nothing else draws such a copy:
 * load_object_fill_header() gives it no Bean or magazine registrations. The
 * caller restores both after the load. */
extern struct ModelFileHeader *gevrModelKeepHeader;
extern u32 gevrModelKeepTexture;

/*
 * Convert the decompressed model at data (size bytes, in a buffer of capacity
 * bytes) in place. Returns the host-layout size, or 0 if the file could not
 * be converted, in which case data is untouched.
 */
u32 gevrModelConvert(u8 *data, u32 size, u32 capacity, s32 numSwitches, s32 numTextures, const char *name);

/*
 * Painter's sections (issue #440). The N64 drew the first-person models, the
 * guns and the pause's watch arm, without depth: a list's later layers went
 * over its earlier ones even where they lie a little behind them. The watch's
 * dial is drawn after its bezel ring and sits under the ring's raised ridge; the
 * N64 shows the dial with a thin rim of bezel round it. The port draws these
 * models depth-tested (#238: the hand patches need it), so the ring won and its
 * whole picture showed, which with an HD pack's bezel art read as doubled ticks
 * and sideways numbers.
 *
 * gevrModelConvert finds such layering in each list from its geometry: a later
 * triangle of another texture that lies behind an earlier one, inside it, by
 * less than one unit (the cartridge's vertices are whole units, so that is one
 * surface painted over, not a part of its own). The section runs from the first
 * such earlier layer's texture marker to the last later layer's. Its reach is
 * three times the furthest an earlier layer of the section rises over a later
 * one (the ring's ridge over the dial), plus two units.
 *
 * As tex.c expands the list's markers (sub_GAME_7F0762E0) it writes
 * VR_PAINTER_BEGIN with the reach before the section's first marker and
 * VR_PAINTER_END after it. The renderer honours them while model.c's subdraw
 * says a first-person model is drawn depth-tested (VR_PAINTER_ALLOW): each draw
 * of the section puts its colour against the depth already there, writing
 * none, and then its depth pushed back by the reach (GEVR_ZMODE_PAINTER).
 */
#define VR_PAINTER_BEGIN   0x566C0000u   /* | the reach, in model units */
#define VR_PAINTER_END     0x566C0000u
#define VR_PAINTER_ALLOW   0x566D0001u
#define VR_PAINTER_DISALLOW 0x566D0000u
#define GEVR_PAINTER_MAX   16            /* sections kept for the model just converted */

struct gevrPainterSection {
	u32 list;      /* the list's segment-5 offset in the converted file */
	s16 first;     /* its texture markers, counted from 0, that the section spans */
	s16 last;
	u16 reach;     /* model units */
};

/* The sections of the model gevrModelConvert converted last. */
s32 gevrPainterCount(void);
const struct gevrPainterSection *gevrPainterGet(s32 i);

/* sub_GAME_7F0762E0, around each list's texLoadFromGdl: the list at this offset
 * of this model's file (nothing unless it is the model converted last) */
void gevrPainterListBegin(const struct ModelFileHeader *header, u32 listOfs);
void gevrPainterListEnd(void);
/* texLoadFromGdl: before each texture marker is expanded, and before the list's
 * G_ENDDL. Each writes a tag at out if the section starts or ends there; both
 * return where the next command goes. */
void *gevrPainterMarker(void *out);
void *gevrPainterListDone(void *out);

#endif
