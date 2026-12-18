#ifndef _IN_GEVR_BEZEL_H
#define _IN_GEVR_BEZEL_H

/*
 * Issue #440: the watch bezel's picture from an HD texture pack, mapped the
 * way the picture was painted.
 *
 * The cartridge's bezel texture (0x5e0, IA8 64x32, clamped) is a faint glass
 * rim. The ring's UVs walk one crescent of it twice, the second half as a
 * reflection of the first, which shows nothing wrong in a symmetric rim. The
 * HD packs (GLideN64 name GOLDENEYE#5CF42670#4#1_all.png: the built-in HD
 * release and the HD+AI fork, the same layout at 512x512 and 4096x2048) put
 * a whole bezel face in that picture instead, with numerals, dots and a
 * triangle. Read through the cartridge's UVs, half the ring showed it
 * mirrored.
 *
 * While a pack serves that picture, the ring gets a flat (planar) projection
 * onto its face. The model supplies the geometry: the ring's plane and
 * centre, its radii, the side the face is seen from, and 12 o'clock from
 * the dial's doubled hour marker. The picture supplies its own layout. With
 * no pack picture the cartridge's UVs stay as they are.
 *
 * gevrModelConvert notes every display-list node of every model it converts;
 * a node with the bezel texture is kept here with both sets of UVs. Once a
 * frame the renderer (gfx_pc.cpp gevr_texpack_frame) says whether the pack
 * serves the picture, and the ring vertices get that set.
 */

#include <ultra64.h>
#include <PR/gbi.h>
#include <bondtypes.h>

#define GEVR_BEZEL_TEXTURE  0x5e0         /* the bezel ring's picture */
#define GEVR_BEZEL_TWELVE   0x5de         /* the dial's hour markers: two side by side at 12 */
#define GEVR_BEZEL_TEX_W    64            /* the cartridge picture's size, in texels */
#define GEVR_BEZEL_TEX_H    32
#define GEVR_BEZEL_PACK_KEY 0x5CF42670u   /* its checksum in a pack's file names */
#define GEVR_BEZEL_PACK_FMT 4             /* G_IM_FMT_IA */
#define GEVR_BEZEL_PACK_SIZ 1             /* G_IM_SIZ_8b */

/*
 * The pack picture's layout, in its own 0..1 units (u across, v down; both
 * packs' copies measure the same). The minute dots lie on a circle round
 * (U, V) of radius R; the sunburst lines meet at its centre. 12 o'clock is
 * straight up (the heaviest marker group). The numerals sit from 0.45 to 0.51
 * of the centre, so the ring's middle radius is mapped to R.
 */
#define GEVR_BEZEL_ART_U 0.4844f
#define GEVR_BEZEL_ART_V 0.4964f
#define GEVR_BEZEL_ART_R 0.4842f

/* gevrModelConvert: one display-list node of a converted model, in place at
 * file (the lists and vertices as segment-5 offsets into it). */
void gevrBezelNoteNode(u8 *file, Gfx *primary, Gfx *secondary, Vertex *vertices, s32 numVertices, const char *name);

/* Once a frame: whether the texture pack serves the bezel picture. */
void gevrBezelShowPack(s32 packPicture);

/* For tests: how many rings are known, and how many hold the pack mapping. */
s32 gevrBezelCount(s32 *mappedFlat);

#endif
