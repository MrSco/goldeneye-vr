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
#include "player.h"

extern bool netIsActive(void);   /* net_core.c; bool is s32 here and there (bondtypes.h) */
extern int netLocalSeatOfSlot(int slot);   /* net_core.h */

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
	Gfx *made[2][GEVR_PHOTO_SEATS];   /* the copies with the photos */
	Vtx *vtx[2][GEVR_PHOTO_SEATS];
	u32 version[2][GEVR_PHOTO_SEATS];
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
			for (int s = 0; s < GEVR_PHOTO_SEATS; s++) {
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

/* which side of the head the triangle faces: 1 front, 2 its right, 3 its left, 0 another (the back, the top) */
static int phFacing(const struct phHead *h, const struct phTri *t, float *centroid)
{
	float a[3], b[3], n[3], c[3], mid[3], len, out;

	for (int k = 0; k < 3; k++) {
		const float p0 = (float)t->v[0]->coord.AsArray[k];
		a[k] = (float)t->v[1]->coord.AsArray[k] - p0;
		b[k] = (float)t->v[2]->coord.AsArray[k] - p0;
		c[k] = (p0 + (float)t->v[1]->coord.AsArray[k] + (float)t->v[2]->coord.AsArray[k]) / 3.0f;
		mid[k] = (h->lo[k] + h->hi[k]) * 0.5f;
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
	return 0;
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

/* the copy of list k with the photo triangles drawn with the photos; NULL: none to draw */
static Gfx *phBuild(struct phHead *h, struct phList *l, int k, s32 seat)
{
	static struct phTri tris[PH_MAX_TRIS];
	static int face[PH_MAX_TRIS];
	struct phRec rec;
	const struct phRec *dl = &rec;
	const int front = gevrPhotoHas(seat, GEVR_PHOTO_FRONT), side = gevrPhotoHas(seat, GEVR_PHOTO_SIDE);
	const float height = h->hi[1] - h->lo[1];
	const float span = height * 0.9f;
	const float chin = h->lo[1];
	const float top = chin + 0.9f * span;                    /* the chin nine tenths down the photo */
	const float midx = (h->lo[0] + h->hi[0]) * 0.5f;
	const float midz = (h->lo[2] + h->hi[2]) * 0.5f;
	const float ear = chin + 0.45f * height;                 /* the side photo's middle */
	int ncmd, ntris = 0, nphoto = 0, v = 0;
	Gfx *out, *g;
	Vtx *vtx;

	if (!phRecOf(l->node, &rec) || !l->orig[k] || !(ncmd = phWalk(dl, l->orig[k], tris, &ntris)) || height <= 0.0f)
		return NULL;
	for (int t = 0; t < ntris; t++) {
		float c[3], u, w;
		const int f = phFacing(h, &tris[t], c);
		face[t] = (f == 1 && front) || ((f == 2 || f == 3) && side) ? f : 0;
		/* only inside the photo's oval (the line-up's guide, Perfect Head's rounded box): the
		 * picture's background never lands on the hair round the face */
		if (face[t] == 1) {
			u = (c[0] - (midx - span * 0.5f)) / span;
			w = (top - c[1]) / span;
			if (phOval(u, w, GEVR_PHOTO_FRONT) > 1.0f)
				face[t] = 0;
		} else if (face[t]) {
			u = (c[2] - (midz - span * 0.5f)) / span;
			w = 0.5f - (c[1] - ear) / span;
			if (phOval(u, w, GEVR_PHOTO_SIDE) > 1.0f)
				face[t] = 0;
		}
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
	phCmd(&g, (u32)G_RDPPIPESYNC << 24, 0);
	gDPSetTextureLUT(g++, G_TT_NONE);
	gDPSetCycleType(g++, G_CYC_1CYCLE);
	gDPSetCombineLERP(g++, TEXEL0, 0, SHADE, 0, 0, 0, 0, SHADE, TEXEL0, 0, SHADE, 0, 0, 0, 0, SHADE);
	gSPTexture(g++, 0xFFFF, 0xFFFF, 0, G_TX_RENDERTILE, G_ON);
	gDPLoadTextureBlock(g++, gevrPhotoStandin(seat), G_IM_FMT_I, G_IM_SIZ_8b, 16, 16, 0, G_TX_NOMIRROR | G_TX_CLAMP,
	                    G_TX_NOMIRROR | G_TX_CLAMP, G_TX_NOMASK, G_TX_NOMASK, G_TX_NOLOD, G_TX_NOLOD);
	for (int t = 0; t < ntris; t++) {
		if (!face[t])
			continue;
		for (int c = 0; c < 3; c++) {
			const Vertex *src = tris[t].v[c];
			const float x = (float)src->coord.AsArray[0], y = (float)src->coord.AsArray[1], z = (float)src->coord.AsArray[2];
			float u, w;
			Vtx *d = &vtx[v + c];

			memset(d, 0, sizeof(*d));
			d->v.ob[0] = src->coord.AsArray[0];
			d->v.ob[1] = src->coord.AsArray[1];
			d->v.ob[2] = src->coord.AsArray[2];
			memcpy(d->v.cn, &src->r, 4);
			if (face[t] == 1) {
				u = (x - (midx - span * 0.5f)) / span;
				w = (top - y) / span;
			} else {
				u = face[t] == 2 ? ((midz + span * 0.5f) - z) / span : (z - (midz - span * 0.5f)) / span;
				w = 0.5f - (y - ear) / span;
			}
			/* inside its half: the other's texels never bleed in */
			u = u < 0.01f ? 0.01f : u > 0.99f ? 0.99f : u;
			d->v.tc[0] = gevrPhotoTexel((face[t] == 1 ? 0.0f : 0.5f) + u * 0.5f);
			d->v.tc[1] = gevrPhotoTexel(w);
		}
		phCmd(&g, ((u32)G_VTX << 24) | ((u32)((2 << 4) | 0) << 16) | (u32)(3 * sizeof(Vtx)), (uintptr_t)&vtx[v]);
		phCmd(&g, (u32)G_TRI1 << 24, (0u << 16) | (10u << 8) | 20u);
		v += 3;
	}
	/* the render state the next list starts from, as modelRenderNodeGundl sets it */
	gDPPipeSync(g++);
	gDPSetCycleType(g++, G_CYC_2CYCLE);
	gDPSetCombineMode(g++, G_CC_TRILERP, G_CC_MODULATEIA2);
	phCmd(&g, (u32)G_ENDDL << 24, 0);
	free(l->vtx[k][seat]);
	l->vtx[k][seat] = vtx;
	return out;
}

/* the seat whose photos the chr's player wears on their head (gevr_photohead.c): a
 * player of this screen's seats (online, a local slot's seat) in the Custom head,
 * on an outfit without its own head; -1 for anyone else */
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
		seat = netIsActive() ? netLocalSeatOfSlot(i) : i < 4 ? i : -1;
		if (seat < 0) return -1;
		gevrLookOf(i, &outfit, &head);
		return head == 0 && !gevrLookOutfitHasHead(outfit) ? seat : -1;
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
	if (seat < 0 || seat >= GEVR_PHOTO_SEATS || !gevrPhotoSeat(seat))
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
	}
	return l->made[k][seat] ? l->made[k][seat] : current;
}
