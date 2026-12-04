#ifndef GEVR_PHOTOHEAD_H
#define GEVR_PHOTOHEAD_H
/* A player's photos on their head (port/src/gevr_photohead.c, docs/in-game-launcher.md
 * step 6b): the head's lists drawn again with the photos projected on its face and
 * sides, for a player wearing the Custom head with photos set. */
#include <PR/ultratypes.h>

struct ModelFileHeader;
struct ChrRecord;

/* model.c modelAttachHead: the head's lists and size, looked at once */
void gevrPhotoHeadAttached(struct ModelFileHeader *header);
/* model.c modelRenderNodeGundl: the list to draw for the node, the photos' copy or current */
void *gevrPhotoHeadGdl(void *node, void *model, void *current, int secondary);
/* the FACE page's preview model wears seat's photos (-1: none) */
void gevrPhotoHeadPreview(void *model, s32 seat);
/* gevr_look.c: the seat whose photos the chr's player wears (their Custom head), or -1 */
s32 gevrPhotoHeadChrSeat(struct ChrRecord *chr);

#endif
