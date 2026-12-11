#ifndef GEVR_PHOTOHEAD_H
#define GEVR_PHOTOHEAD_H
/* A player's photos on their head (port/src/gevr_photohead.c, docs/in-game-launcher.md
 * step 6b): the head's lists drawn again with the photos projected on its face and
 * sides, for a player wearing the Custom head with photos set. */
#include <PR/ultratypes.h>
#include <stddef.h>

struct ModelFileHeader;
struct ChrRecord;

/* model.c modelAttachHead: the head's lists and size, looked at once */
void gevrPhotoHeadAttached(struct ModelFileHeader *header);
/* model.c modelRenderNodeGundl: the list to draw for the node, the photos' copy or current */
void *gevrPhotoHeadGdl(void *node, void *model, void *current, int secondary);
/* the FACE page's preview model wears seat's photos (-1: none) */
void gevrPhotoHeadPreview(void *model, s32 seat);
/* the photos (gevr_photo.h id) the chr's player wears (their Custom head), or -1 */
s32 gevrPhotoHeadChrSeat(struct ChrRecord *chr);
/* a player's photos: their seat's on this screen, another's as the match brought
 * them (Others' faces: Show), or -1 */
s32 gevrPhotoIdOfPlayer(s32 player);
/* a seat's photos as the match connection carries them (net_core.c): their version
 * while the seat's player wears them on chr, their character (gevrLookPhotoShows:
 * the Custom head on a body without its own), else 0 */
u32 gevrPhotoShared(s32 seat, s32 chr);
/* where a skinned head's corners are at this draw (gevrPhotoHeadOverlay) */
struct GevrPhotoHeadPose {
	/* corner c (an index into corner[]) now, in the head's frame */
	void (*at)(const struct GevrPhotoHeadPose *pose, int c, float out[3]);
	void *(*alloc)(size_t bytes);   /* memory for this frame's lists */
};
/* Bean's heads (gevr_bean_pose.inc.h): the photos over a skinned head, a list to draw
 * after it with the head's matrix loaded, or NULL. corner: its triangles' corners in the
 * head's frame as it was made, three a triangle; like: the head's own vertex of each (its
 * colour or normal); moves[t]: the triangle has a corner that also follows another bone
 * (the back), posed again by pose at each draw. key: the head; its corners are the same at
 * every call until gevrPhotoHeadForget (NULL: every head's, gevrBeanReset). */
void *gevrPhotoHeadOverlay(void *model, const void *key, const float (*corner)[3], const void *like,
                           const unsigned char *moves, int ntris, const struct GevrPhotoHeadPose *pose);
void gevrPhotoHeadForget(const void *key);

#endif
