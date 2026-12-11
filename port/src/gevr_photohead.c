/*
 * A player's photos on their head (docs/in-game-launcher.md step 6b; gevr_photohead.h).
 *
 * Perfect Dark's Perfect Head kept the face as a texture of its own photo-head
 * models (camdraw.c; the part that mapped it is empty in the decomp). Here the
 * player's head stays GoldenEye's model, and the photos are projected onto it:
 * a copy of each of the head's lists draws its triangles that face forward
 * with the front photo, and those that face sideways with the side photo,
 * each with texture coordinates from where its corners are on the head. The
 * rest (the back, the top, the neck below the chin) keep the head's own
 * texture.
 *
 * The photo's frame on the head: a square 0.9 of the head's height across,
 * the chin at nine tenths down and the eyes at two fifths (the line-up page's
 * guides); the side photo's the same height, the ear in its middle, facing
 * left on the head's right side and mirrored on its left.
 *
 * The N64 heads only (the XBLA ones are Bean's meshes, gevr_bean_heads.inc.h).
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ultra64.h>
#include <PR/gbi.h>
#include <gbi_extension.h>   /* Rare's G_TRI4 */
#include <bondtypes.h>
#include <bondconstants.h>
#include "system.h"
#include "gevr_look.h"
#include "gevr_photo.h"
#include "gevr_photohead.h"
#include "gevr_skin_mesh.h"   /* G_GEVR_VERTEX_TINT: a Bean head's shade */
#include "player.h"

extern bool netIsActive(void);   /* net_core.c; bool is s32 here and there (bondtypes.h) */
extern int netLocalSeatOfSlot(int slot);   /* net_core.h */
extern int netBotFaceOf(int slot);         /* net_core.c: the saved face the host put on a bot */
extern int netMatchFacesShown(void);   /* net_core.c: the host's Faces rule */
extern int VrOthersFaces;   /* vr_settings.cpp: others' photos drawn (FACE's Others' faces), 1 by default */
extern int VrMpOutfit[4], VrMpHead[4];   /* vr_settings.cpp: each seat's look (gevr_look.c) */
extern s32 player_char[];                /* front.c: each player's character (get_player_mp_char_body) */

#define PH_MAX_HEADS 32       /* head files indexed: the players', the previews' */
#define PH_MAX_LISTS 8        /* a head's lists */
#define PH_MAX_CMDS  4096     /* a list's commands */
#define PH_MAX_TRIS  1024     /* a list's triangles */
#define PH_VTX_CACHE 16       /* the F3D vertex cache */
#define PH_SEG_VTX   4u       /* SPSEGMENT_MODEL_VTX: a collision list's vertices (the model's copy) */
#define PH_SEG_FILE  5u       /* SPSEGMENT_MODEL_COL1: the model's file */

/* what a list node holds, either kind: a gun list (DL) or a collision list (DLCOLLISION, a head's) */
struct phRec {
	void *base;              /* its file (segment 5) */
	const Vertex *vertices;  /* its vertices (segment 4), a collision list's */
	Gfx *primary, *secondary;
};

struct phTri {
	const Vertex *v[3];
	int cmd;     /* its command in the list */
	int slot;    /* its place in a G_TRI4 (0 for a G_TRI1) */
};

struct phList {
	ModelNode *node;
	const Gfx *orig[2];               /* the primary and secondary as the head file has them */
	Gfx *made[2][GEVR_PHOTO_IDS];   /* the copies with the photos */
	Vtx *vtx[2][GEVR_PHOTO_IDS];
	u32 version[2][GEVR_PHOTO_IDS];
};

struct phHead {
	const ModelFileHeader *header;
	float lo[3], hi[3];
	struct phList lists[PH_MAX_LISTS];
	int nlists;
};

static struct phHead s_heads[PH_MAX_HEADS];
static int s_nextHead;
static Model *s_previewModel;
static s32 s_previewSeat = -1;

/* a list or a vertex array as a record names it: a pointer, or an offset into its file (segment 5) */
static const void *phSeg(const struct phRec *r, uintptr_t v)
{
	const int tagged = (v & 1) != 0;
	const int untagged = sizeof(uintptr_t) > 4 && (v >> 28) == 0 && (v & 0x0f000000) != 0;
	if (!v)
		return NULL;
	if (tagged || untagged) {
		const u32 seg = (u32)(v >> 24) & 0xf;
		if (seg == PH_SEG_FILE)
			return r->base ? (const u8 *)r->base + (v & 0x00fffffe) : NULL;
		if (seg == PH_SEG_VTX)
			return r->vertices ? (const u8 *)r->vertices + (v & 0x00fffffe) : NULL;
		return NULL;
	}
	return (const void *)v;
}

static const Gfx *phList(const struct phRec *r, const Gfx *list)
{
	return (const Gfx *)phSeg(r, (uintptr_t)list);
}

static const Vertex *phVertices(const struct phRec *r, uintptr_t w1)
{
	return (const Vertex *)phSeg(r, w1);
}

/* the node's lists and vertices, 0 if it draws none */
static int phRecOf(const ModelNode *node, struct phRec *r)
{
	const int op = node->Opcode & 0xff;
	memset(r, 0, sizeof(*r));
	if (!node->Data)
		return 0;
	if (op == MODELNODE_OPCODE_DL) {
		r->base = node->Data->DisplayList.BaseAddr;
		r->primary = node->Data->DisplayList.Primary;
		r->secondary = node->Data->DisplayList.Secondary;
		return 1;
	}
	if (op == MODELNODE_OPCODE_DLCOLLISION) {
		r->base = node->Data->DisplayListCollisions.BaseAddr;
		r->vertices = (const Vertex *)phSeg(r, (uintptr_t)node->Data->DisplayListCollisions.Vertices);
		r->primary = node->Data->DisplayListCollisions.Primary;
		r->secondary = node->Data->DisplayListCollisions.Secondary;
		return 1;
	}
	return 0;
}

/* the list's triangles, the vertex each corner was loaded from; the command count, 0 if unreadable */
static int phWalk(const struct phRec *dl, const Gfx *list, struct phTri *tris, int *ntris)
{
	const Vertex *cache[PH_VTX_CACHE] = { 0 };
	int n;

	*ntris = 0;
	for (n = 0; n < PH_MAX_CMDS; n++, list++) {
		const u32 w0 = (u32)list->words.w0;
		const uintptr_t w1full = (uintptr_t)list->words.w1;
		const u32 w1 = (u32)w1full;
		const u8 op = (u8)(w0 >> 24);

		if (op == (u8)G_VTX) {
			const int count = (int)((w0 >> 20) & 0xf) + 1, first = (int)((w0 >> 16) & 0xf);
			const Vertex *v = phVertices(dl, w1full);
			for (int k = 0; k < count && first + k < PH_VTX_CACHE; k++)
				cache[first + k] = v ? v + k : NULL;
		} else if (op == (u8)G_TRI1 || op == (u8)G_TRI4) {
			const int ntri = op == (u8)G_TRI1 ? 1 : 4;
			for (int t = 0; t < ntri && *ntris < PH_MAX_TRIS; t++) {
				int idx[3];
				if (op == (u8)G_TRI1) {
					idx[0] = (int)((w1 >> 16) & 0xff) / 10;
					idx[1] = (int)((w1 >> 8) & 0xff) / 10;
					idx[2] = (int)(w1 & 0xff) / 10;
				} else {
					idx[0] = (int)((w1 >> (8 * t)) & 0xf);
					idx[1] = (int)((w1 >> (8 * t + 4)) & 0xf);
					idx[2] = (int)((w0 >> (4 * t)) & 0xf);
					if (!idx[0] && !idx[1] && !idx[2])
						continue;
				}
				if (idx[0] >= PH_VTX_CACHE || idx[1] >= PH_VTX_CACHE || idx[2] >= PH_VTX_CACHE)
					continue;
				if (!cache[idx[0]] || !cache[idx[1]] || !cache[idx[2]])
					continue;
				tris[*ntris].v[0] = cache[idx[0]];
				tris[*ntris].v[1] = cache[idx[1]];
				tris[*ntris].v[2] = cache[idx[2]];
				tris[*ntris].cmd = n;
				tris[*ntris].slot = op == (u8)G_TRI1 ? 0 : t;
				(*ntris)++;
			}
		} else if (op == (u8)G_ENDDL) {
			return n + 1;
		}
	}
	return 0;
}

/* the next node in root's subtree, depth first */
static ModelNode *phNext(ModelNode *node, const ModelNode *root)
{
	if (node->Child)
		return node->Child;
	while (node && node != root && !node->Next)
		node = node->Parent;
	return node && node != root ? node->Next : NULL;
}

static struct phHead *phFind(const void *header)
{
	for (int i = 0; header && i < PH_MAX_HEADS; i++)
		if (s_heads[i].header == header)
			return &s_heads[i];
	return NULL;
}

static void phFreeHead(struct phHead *h)
{
	for (int i = 0; i < h->nlists; i++)
		for (int k = 0; k < 2; k++)
			for (int s = 0; s < GEVR_PHOTO_IDS; s++) {
				free(h->lists[i].made[k][s]);
				free(h->lists[i].vtx[k][s]);
			}
	memset(h, 0, sizeof(*h));
}

void gevrPhotoHeadAttached(ModelFileHeader *header)
{
	static struct phTri tris[PH_MAX_TRIS];
	struct phHead *h;
	ModelNode *root;

	if (!header || !(root = header->RootNode))
		return;
	h = phFind(header);
	if (h)
		phFreeHead(h);   /* the same storage, maybe another file now */
	else {
		h = &s_heads[s_nextHead];
		s_nextHead = (s_nextHead + 1) % PH_MAX_HEADS;
		phFreeHead(h);
	}
	h->header = header;
	for (int k = 0; k < 3; k++) {
		h->lo[k] = 1e9f;
		h->hi[k] = -1e9f;
	}
	for (ModelNode *node = root; node; node = phNext(node, root)) {
		struct phRec rec;
		const struct phRec *dl = &rec;
		if (!phRecOf(node, &rec) || h->nlists >= PH_MAX_LISTS)
			continue;
		h->lists[h->nlists].node = node;
		for (int k = 0; k < 2; k++) {
			const Gfx *list = phList(dl, k ? dl->secondary : dl->primary);
			int ntris = 0;
			h->lists[h->nlists].orig[k] = list;
			if (!list || !phWalk(dl, list, tris, &ntris))
				continue;
			for (int t = 0; t < ntris; t++)
				for (int c = 0; c < 3; c++)
					for (int a = 0; a < 3; a++) {
						const float p = (float)tris[t].v[c]->coord.AsArray[a];
						if (p < h->lo[a]) h->lo[a] = p;
						if (p > h->hi[a]) h->hi[a] = p;
					}
		}
		h->nlists++;
	}
	sysLogPrintf(LOG_NOTE, "photohead: a head of %d lists, %.0f..%.0f %.0f..%.0f %.0f..%.0f", h->nlists, h->lo[0], h->hi[0],
	             h->lo[1], h->hi[1], h->lo[2], h->hi[2]);
}

void gevrPhotoHeadPreview(void *model, s32 seat)
{
	s_previewModel = (Model *)model;
	s_previewSeat = seat;
}

/* which side of the head the triangle faces: 1 front, 2 its right, 3 its left, 4 up or down but not
 * back (under the nose, the lips, the brow), 0 another (the back, the top) */
static int phFacing(const float lo[3], const float hi[3], const float p[3][3], float *centroid)
{
	float a[3], b[3], n[3], c[3], mid[3], len, out;

	for (int k = 0; k < 3; k++) {
		const float p0 = p[0][k];
		a[k] = p[1][k] - p0;
		b[k] = p[2][k] - p0;
		c[k] = (p0 + p[1][k] + p[2][k]) / 3.0f;
		mid[k] = (lo[k] + hi[k]) * 0.5f;
		centroid[k] = c[k];
	}
	n[0] = a[1] * b[2] - a[2] * b[1];
	n[1] = a[2] * b[0] - a[0] * b[2];
	n[2] = a[0] * b[1] - a[1] * b[0];
	len = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
	if (len <= 0.0f)
		return 0;
	/* outward: away from the head's middle (the winding's sign is the model's) */
	out = n[0] * (c[0] - mid[0]) + n[1] * (c[1] - mid[1]) + n[2] * (c[2] - mid[2]);
	for (int k = 0; k < 3; k++)
		n[k] = (out < 0 ? -n[k] : n[k]) / len;
	if (n[2] > 0.3f)
		return 1;
	if (n[0] > 0.6f)
		return 2;
	if (n[0] < -0.6f)
		return 3;
	return n[2] > -0.05f ? 4 : 0;
}

/* where a point of a photo is against its oval: 1 on it, less inside (gevr_photo.h GEVR_PHOTO_OVAL_*) */
static float phOval(float u, float v, int half)
{
	const float du = (u - 0.5f) / (half ? GEVR_PHOTO_OVAL_SIDE_RX : GEVR_PHOTO_OVAL_RX);
	const float dv = (v - GEVR_PHOTO_OVAL_CY) / (half ? GEVR_PHOTO_OVAL_SIDE_RY : GEVR_PHOTO_OVAL_RY);
	return du * du + dv * dv;
}

static void phCmd(Gfx **g, u32 w0, uintptr_t w1)
{
	(*g)->words.w0 = w0;
	(*g)->words.w1 = w1;
	(*g)++;
}

/* where a point of the head is on its photo (face 1 the front, 2/3 the sides): u across, w down, 0..1 */
static void phPhotoAt(const float lo[3], const float hi[3], int face, const float x[3], float *u, float *w)
{
	const float height = hi[1] - lo[1];
	const float span = height * 0.9f;
	const float chin = lo[1];
	const float top = chin + 0.9f * span;                    /* the chin nine tenths down the photo */
	const float midx = (lo[0] + hi[0]) * 0.5f;
	const float midz = (lo[2] + hi[2]) * 0.5f;
	const float ear = chin + 0.45f * height;                 /* the side photo's middle */

	if (face == 1) {
		*u = (x[0] - (midx - span * 0.5f)) / span;
		*w = (top - x[1]) / span;
	} else {
		*u = face == 2 ? ((midz + span * 0.5f) - x[2]) / span : (x[2] - (midz - span * 0.5f)) / span;
		*w = 0.5f - (x[1] - ear) / span;
	}
}

/* the photo a triangle of the head wears: its facing with that photo set, inside the photo's oval (the
 * line-up's guide, Perfect Head's rounded box: the picture's background never lands on the hair round
 * the face); 0 none */
static int phPhotoFace(const float lo[3], const float hi[3], const float p[3][3], int front, int side)
{
	float c[3], u, w;
	const int f = phFacing(lo, hi, p, c);
	const int face = ((f == 1 || f == 4) && front) ? 1 : ((f == 2 || f == 3) && side) ? f : 0;

	if (!face || hi[1] <= lo[1])
		return 0;
	phPhotoAt(lo, hi, face, c, &u, &w);   /* the oval is the same mirrored: either side alike */
	/* one facing up or down only well inside the face (the nose, the lips), never the hair's
	 * edge: the front photo there too, else the model's own nose shows through it */
	return phOval(u, w, face == 1 ? GEVR_PHOTO_FRONT : GEVR_PHOTO_SIDE) > (f == 4 ? 0.5f : 1.0f) ? 0 : face;
}

/* a corner's texture coordinates on the photos' stand-in */
static void phCorner(const float lo[3], const float hi[3], int face, const float x[3], s16 tc[2])
{
	float u, w;

	phPhotoAt(lo, hi, face, x, &u, &w);
	/* inside its half: the other's texels never bleed in */
	u = u < 0.01f ? 0.01f : u > 0.99f ? 0.99f : u;
	tc[0] = gevrPhotoTexel((face == 1 ? 0.0f : 0.5f) + u * 0.5f);
	tc[1] = gevrPhotoTexel(w);
}

static void phCornersOf(const struct phTri *t, float p[3][3])
{
	for (int c = 0; c < 3; c++)
		for (int k = 0; k < 3; k++)
			p[c][k] = (float)t->v[c]->coord.AsArray[k];
}

/* the photos' stand-in loaded, its combiner set: the texture times the shade */
static void phPhotoState(Gfx **g, s32 seat)
{
	phCmd(g, (u32)G_RDPPIPESYNC << 24, 0);
	gDPSetTextureLUT((*g)++, G_TT_NONE);
	gDPSetCycleType((*g)++, G_CYC_1CYCLE);
	gDPSetCombineLERP((*g)++, TEXEL0, 0, SHADE, 0, 0, 0, 0, SHADE, TEXEL0, 0, SHADE, 0, 0, 0, 0, SHADE);
	gSPTexture((*g)++, 0xFFFF, 0xFFFF, 0, G_TX_RENDERTILE, G_ON);
	gDPLoadTextureBlock((*g)++, gevrPhotoStandin(seat), G_IM_FMT_I, G_IM_SIZ_8b, 16, 16, 0, G_TX_NOMIRROR | G_TX_CLAMP,
	                    G_TX_NOMIRROR | G_TX_CLAMP, G_TX_NOMASK, G_TX_NOMASK, G_TX_NOLOD, G_TX_NOLOD);
}

/* the render state the next list starts from, as modelRenderNodeGundl sets it, and the end */
static void phPhotoEnd(Gfx **g)
{
	gDPPipeSync((*g)++);
	gDPSetCycleType((*g)++, G_CYC_2CYCLE);
	gDPSetCombineMode((*g)++, G_CC_TRILERP, G_CC_MODULATEIA2);
	phCmd(g, (u32)G_ENDDL << 24, 0);
}

/* the copy of list k with the photo triangles drawn with the photos; NULL: none to draw */
static Gfx *phBuild(struct phHead *h, struct phList *l, int k, s32 seat)
{
	static struct phTri tris[PH_MAX_TRIS];
	static int face[PH_MAX_TRIS];
	struct phRec rec;
	const struct phRec *dl = &rec;
	const int front = gevrPhotoHas(seat, GEVR_PHOTO_FRONT), side = gevrPhotoHas(seat, GEVR_PHOTO_SIDE);
	int ncmd, ntris = 0, nphoto = 0, v = 0;
	Gfx *out, *g;
	Vtx *vtx;

	if (!phRecOf(l->node, &rec) || !l->orig[k] || !(ncmd = phWalk(dl, l->orig[k], tris, &ntris)) || h->hi[1] <= h->lo[1])
		return NULL;
	for (int t = 0; t < ntris; t++) {
		float p[3][3];
		phCornersOf(&tris[t], p);
		face[t] = phPhotoFace(h->lo, h->hi, p, front, side);
		nphoto += face[t] != 0;
	}
	if (!nphoto)
		return NULL;
	out = malloc(sizeof(Gfx) * (ncmd + 16 + nphoto * 2));
	vtx = malloc(sizeof(Vtx) * nphoto * 3);
	if (!out || !vtx) {
		free(out);
		free(vtx);
		return NULL;
	}
	/* the list as it is, the photo triangles struck out (an emptied G_TRI1, zeroed corners in a G_TRI4) */
	memcpy(out, l->orig[k], sizeof(Gfx) * ncmd);
	for (int t = 0; t < ntris; t++) {
		Gfx *c = &out[tris[t].cmd];
		const u8 op = (u8)((u32)c->words.w0 >> 24);
		if (!face[t])
			continue;
		if (op == (u8)G_TRI1) {
			c->words.w0 = (u32)G_NOOP << 24;
			c->words.w1 = 0;
		} else {
			c->words.w1 = (u32)c->words.w1 & ~((u32)0xff << (8 * tris[t].slot));
			c->words.w0 = (u32)c->words.w0 & ~((u32)0xf << (4 * tris[t].slot));
		}
	}
	/* then the photo triangles, over the G_ENDDL: the photos' stand-in, its own corners */
	g = out + ncmd - 1;
	phPhotoState(&g, seat);
	for (int t = 0; t < ntris; t++) {
		float p[3][3];
		if (!face[t])
			continue;
		phCornersOf(&tris[t], p);
		for (int c = 0; c < 3; c++) {
			const Vertex *src = tris[t].v[c];
			Vtx *d = &vtx[v + c];

			memset(d, 0, sizeof(*d));
			d->v.ob[0] = src->coord.AsArray[0];
			d->v.ob[1] = src->coord.AsArray[1];
			d->v.ob[2] = src->coord.AsArray[2];
			memcpy(d->v.cn, &src->r, 4);
			phCorner(h->lo, h->hi, face[t], p[c], d->v.tc);
		}
		phCmd(&g, ((u32)G_VTX << 24) | ((u32)((2 << 4) | 0) << 16) | (u32)(3 * sizeof(Vtx)), (uintptr_t)&vtx[v]);
		phCmd(&g, (u32)G_TRI1 << 24, (0u << 16) | (10u << 8) | 20u);
		v += 3;
	}
	phPhotoEnd(&g);
	free(l->vtx[k][seat]);
	l->vtx[k][seat] = vtx;
	return out;
}

/* the photos a player's are (gevr_photo.h ids): a seat of this screen's (online,
 * a local slot's seat), else another player's as the match connection brought
 * them while Others' faces shows them (step 6c); -1 none, and none for anyone
 * online while the host's Faces rule is Off */
s32 gevrPhotoIdOfPlayer(s32 player)
{
	s32 seat;

	if (player < 0 || player >= GEVR_PHOTO_OTHERS)
		return -1;
	if (!netIsActive())
		return player < GEVR_PHOTO_SEATS ? player : -1;
	/* the host's Faces rule Off: every head its own, this screen's seats too (net_core.c) */
	if (!netMatchFacesShown())
		return -1;
	seat = netLocalSeatOfSlot(player);
	if (seat >= 0)
		return seat < GEVR_PHOTO_SEATS ? seat : -1;
	/* a bot the host put in a saved face: shown on the host even with others' hidden */
	return VrOthersFaces || netBotFaceOf(player) >= 0 ? GEVR_PHOTO_OTHER(player) : -1;
}

/* what the match connection carries of a seat's photos (net_core.c, step 6c): only
 * while the seat's player wears them, the Custom head on an outfit without its own
 * (a photo nobody sees here goes nowhere): the photos' version (never 0), or 0 */
u32 gevrPhotoShared(s32 seat, s32 chr)
{
	u32 version;

	/* the body the look resolves to: Natalya in her own (Custom) outfit has her head built in */
	if (!GEVR_PHOTO_IS_SEAT(seat) || !gevrLookPhotoShows(chr, VrMpOutfit[seat], VrMpHead[seat]))
		return 0;
	if (!gevrPhotoHas(seat, GEVR_PHOTO_FRONT) && !gevrPhotoHas(seat, GEVR_PHOTO_SIDE))
		return 0;
	version = gevrPhotoVersion(seat);
	return version ? version : 1;
}

/* the photos the chr's player wears on their head: theirs (gevrPhotoIdOfPlayer)
 * in the Custom head, on an outfit without its own head; -1 for anyone else */
s32 gevrPhotoHeadChrSeat(struct ChrRecord *chr)
{
	s32 i;

	if (!chr) return -1;
	for (i = 0; i < getPlayerCount() && i < 8; i++)
	{
		s32 outfit;
		s32 head;
		s32 seat;

		if (!g_playerPointers[i] || !g_playerPointers[i]->prop || g_playerPointers[i]->prop->chr != chr) continue;
		seat = gevrPhotoIdOfPlayer(i);
		if (seat < 0) return -1;
		gevrLookOf(i, &outfit, &head);
		/* as the body is built (front.c get_player_mp_char_body): the player's character under the look */
		return gevrLookPhotoShows(player_char[i] < 0 ? i : player_char[i], outfit, head) ? seat : -1;
	}
	return -1;
}

/* the player whose body the model is, or -1 */
static s32 phSeatOf(Model *model)
{
	if (model == s_previewModel)
		return s_previewSeat;
	if (!model || !model->chr)
		return -1;
	return gevrPhotoHeadChrSeat(model->chr);
}

void *gevrPhotoHeadGdl(void *nodep, void *modelp, void *current, int secondary)
{
	ModelNode *node = nodep;
	Model *model = modelp;
	struct phRec rec;
	struct phHead *h = NULL;
	struct phList *l = NULL;
	const int k = secondary ? 1 : 0;
	s32 seat;

	if (!node || !current || !node->Data)
		return current;
	seat = phSeatOf(model);
	if (seat < 0 || seat >= GEVR_PHOTO_IDS || !gevrPhotoSeat(seat))
		return current;
	for (int i = 0; i < PH_MAX_HEADS && !l; i++)
		for (int j = 0; s_heads[i].header && j < s_heads[i].nlists; j++)
			if (s_heads[i].lists[j].node == node) {
				h = &s_heads[i];
				l = &h->lists[j];
				break;
			}
	if (!l)
		return current;
	if (!phRecOf(node, &rec) || phList(&rec, current) != l->orig[k])
		return current;   /* another drew here (Bean, a mod) */
	if (l->version[k][seat] != gevrPhotoVersion(seat)) {
		free(l->made[k][seat]);
		l->made[k][seat] = phBuild(h, l, k, seat);
		l->version[k][seat] = gevrPhotoVersion(seat);
		if (l->made[k][seat])
			sysLogPrintf(LOG_NOTE, "photohead: a head wears photos %d (%s)", seat,
			             GEVR_PHOTO_IS_OTHER(seat) ? "another player's" : "this screen's");
	}
	return l->made[k][seat] ? l->made[k][seat] : current;
}

/*
 * Bean's heads (the XBLA art; gevr_bean_pose.inc.h): skinned meshes, drawn by the
 * GPU from their own list, so there is no list here to copy with triangles struck
 * out. The photo triangles go over the head instead, after it, with the head's
 * matrix loaded, their corners pushed out from the head's middle by a hundredth so
 * they sit on the face, not in it. Which triangles and where on the photos is
 * decided once, from the head as it was made; a triangle with a corner that also
 * follows the back (the jaw, the chin: Bean blends a head's lower ring to the
 * back) is posed again at each draw (GevrPhotoHeadPose), the rest stay put.
 */
#define PH_MAX_OVERLAYS 16

struct phOverlay {
	const void *key;
	float lo[3], hi[3];
	Gfx *gdl[GEVR_PHOTO_IDS];
	Vtx *vtx[GEVR_PHOTO_IDS];
	int *src[GEVR_PHOTO_IDS];   /* each photo corner's corner of the head, -1 - it where it moves */
	int ncmd[GEVR_PHOTO_IDS], nvtx[GEVR_PHOTO_IDS], nmoving[GEVR_PHOTO_IDS];
	u32 version[GEVR_PHOTO_IDS];
	u8 built[GEVR_PHOTO_IDS];
};

static struct phOverlay s_overlays[PH_MAX_OVERLAYS];
static const GevrVertexTint s_white[3] = { { { 255, 255, 255, 255 }, 0, { 0 } }, { { 255, 255, 255, 255 }, 0, { 0 } },
                                           { { 255, 255, 255, 255 }, 0, { 0 } } };
static int s_nextOverlay;

static void phOverlayFree(struct phOverlay *o)
{
	for (int s = 0; s < GEVR_PHOTO_IDS; s++) {
		free(o->gdl[s]);
		free(o->vtx[s]);
		free(o->src[s]);
	}
	memset(o, 0, sizeof(*o));
}

void gevrPhotoHeadForget(const void *key)
{
	for (int i = 0; i < PH_MAX_OVERLAYS; i++)
		if (s_overlays[i].key && (!key || s_overlays[i].key == key))
			phOverlayFree(&s_overlays[i]);
}

/* a corner where the photos draw it: pushed out from the head's middle */
static void phPush(const struct phOverlay *o, const float x[3], Vtx *d)
{
	for (int k = 0; k < 3; k++) {
		const float mid = (o->lo[k] + o->hi[k]) * 0.5f;
		const float pushed = x[k] + (x[k] - mid) * 0.01f;
		d->v.ob[k] = (s16)(pushed < -32768.0f ? -32768.0f : pushed > 32767.0f ? 32767.0f : pushed);
	}
}

static Gfx *phOverlayBuild(struct phOverlay *o, s32 seat, const float (*corner)[3], const Vtx *like, const u8 *moves, int ntris)
{
	const int front = gevrPhotoHas(seat, GEVR_PHOTO_FRONT), side = gevrPhotoHas(seat, GEVR_PHOTO_SIDE);
	int nphoto = 0, v = 0, nmoving = 0;
	Gfx *out, *g;
	Vtx *vtx;
	int *src;
	u8 *face;

	if (!front && !side)
		return NULL;
	face = calloc(ntris > 0 ? ntris : 1, 1);
	if (!face)
		return NULL;
	for (int t = 0; t < ntris; t++) {
		face[t] = (u8)phPhotoFace(o->lo, o->hi, &corner[t * 3], front, side);
		nphoto += face[t] != 0;
	}
	out = nphoto ? malloc(sizeof(Gfx) * (18 + nphoto * 2)) : NULL;
	vtx = nphoto ? malloc(sizeof(Vtx) * nphoto * 3) : NULL;
	src = nphoto ? malloc(sizeof(int) * nphoto * 3) : NULL;
	if (!out || !vtx || !src) {
		free(face);
		free(out);
		free(vtx);
		free(src);
		return NULL;
	}
	g = out;
	phPhotoState(&g, seat);
	/* the shade as Bean's lists give theirs (gevr_bean.c gevrBeanEmitList): the light on the
	 * corner's normal when lighting is on, else white; never the normal read as a colour */
	phCmd(&g, ((u32)G_GEVR_VERTEX_TINT << 24) | ((u32)sizeof(GevrVertexTint) << 8), (uintptr_t)s_white);
	for (int t = 0; t < ntris; t++) {
		if (!face[t])
			continue;
		for (int c = 0; c < 3; c++) {
			const int at = t * 3 + c;
			Vtx *d = &vtx[v + c];

			*d = like[at];   /* its colour or normal, as the head's list has it */
			phPush(o, corner[at], d);
			phCorner(o->lo, o->hi, face[t], corner[at], d->v.tc);
			src[v + c] = moves[t] ? -1 - at : at;
		}
		nmoving += moves[t] != 0;
		phCmd(&g, ((u32)G_VTX << 24) | ((u32)((2 << 4) | 0) << 16) | (u32)(3 * sizeof(Vtx)), (uintptr_t)&vtx[v]);
		phCmd(&g, (u32)G_TRI1 << 24, (0u << 16) | (10u << 8) | 20u);
		v += 3;
	}
	phCmd(&g, (u32)G_GEVR_VERTEX_TINT << 24, 0);
	phPhotoEnd(&g);
	free(face);
	free(o->vtx[seat]);
	free(o->src[seat]);
	o->vtx[seat] = vtx;
	o->src[seat] = src;
	o->ncmd[seat] = (int)(g - out);
	o->nvtx[seat] = v;
	o->nmoving[seat] = nmoving;
	sysLogPrintf(LOG_NOTE, "photohead: a Bean head wears seat %d's photos, %d of %d triangles, %d posed at each draw", seat,
	             nphoto, ntris, nmoving);
	return out;
}

/* this draw's copy of the overlay, its moving corners where the pose has them now */
static Gfx *phOverlayPosed(const struct phOverlay *o, s32 seat, const struct GevrPhotoHeadPose *pose)
{
	const Gfx *made = o->gdl[seat];
	const Vtx *was = o->vtx[seat];
	Gfx *gdl = pose->alloc(sizeof(Gfx) * (size_t)o->ncmd[seat]);
	Vtx *vtx = gdl ? pose->alloc(sizeof(Vtx) * (size_t)o->nvtx[seat]) : NULL;

	if (!vtx)
		return NULL;
	memcpy(gdl, made, sizeof(Gfx) * (size_t)o->ncmd[seat]);
	memcpy(vtx, was, sizeof(Vtx) * (size_t)o->nvtx[seat]);
	for (int i = 0; i < o->nvtx[seat]; i++)
		if (o->src[seat][i] < 0) {
			float x[3];
			pose->at(pose, -1 - o->src[seat][i], x);
			phPush(o, x, &vtx[i]);
		}
	for (int c = 0; c < o->ncmd[seat]; c++)
		if ((u8)((u32)gdl[c].words.w0 >> 24) == (u8)G_VTX) {
			const uintptr_t offset = (uintptr_t)gdl[c].words.w1 - (uintptr_t)was;
			if (offset < (uintptr_t)o->nvtx[seat] * sizeof(Vtx))
				gdl[c].words.w1 = (uintptr_t)((u8 *)vtx + offset);
		}
	return gdl;
}

void *gevrPhotoHeadOverlay(void *modelp, const void *key, const float (*corner)[3], const void *likep,
                           const unsigned char *moves, int ntris, const struct GevrPhotoHeadPose *pose)
{
	const Vtx *like = likep;
	struct phOverlay *o = NULL;
	const s32 seat = phSeatOf((Model *)modelp);

	if (!key || !corner || !like || !moves || ntris <= 0 || seat < 0 || seat >= GEVR_PHOTO_IDS || !gevrPhotoSeat(seat))
		return NULL;
	for (int i = 0; i < PH_MAX_OVERLAYS && !o; i++)
		if (s_overlays[i].key == key)
			o = &s_overlays[i];
	if (!o) {
		o = &s_overlays[s_nextOverlay];
		s_nextOverlay = (s_nextOverlay + 1) % PH_MAX_OVERLAYS;
		phOverlayFree(o);
		o->key = key;
		for (int k = 0; k < 3; k++) {
			o->lo[k] = 1e9f;
			o->hi[k] = -1e9f;
		}
		for (int c = 0; c < ntris * 3; c++)
			for (int k = 0; k < 3; k++) {
				if (corner[c][k] < o->lo[k]) o->lo[k] = corner[c][k];
				if (corner[c][k] > o->hi[k]) o->hi[k] = corner[c][k];
			}
		sysLogPrintf(LOG_NOTE, "photohead: a Bean head of %d triangles, %.0f..%.0f %.0f..%.0f %.0f..%.0f", ntris, o->lo[0],
		             o->hi[0], o->lo[1], o->hi[1], o->lo[2], o->hi[2]);
	}
	if (!o->built[seat] || o->version[seat] != gevrPhotoVersion(seat)) {
		free(o->gdl[seat]);
		o->gdl[seat] = phOverlayBuild(o, seat, corner, like, moves, ntris);
		o->version[seat] = gevrPhotoVersion(seat);
		o->built[seat] = 1;
	}
	if (!o->gdl[seat] || !o->nmoving[seat] || !pose || !pose->at || !pose->alloc)
		return o->gdl[seat];
	return phOverlayPosed(o, seat, pose);
}
