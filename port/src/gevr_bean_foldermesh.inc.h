/*
 * The release's own briefing folder, drawn 1:1 over GoldenEye's.
 *
 * Ported from DAB's gefolder.c geFolderBeanBuild() and its helpers
 * (DabDavis/perfect-dark-dabs-mod cc90f36, port/src/gefolder.c 1236-2215,
 * MIT; see port/licenses/dabs-mod.txt): the same tables, the same fixes and
 * the same desk wings, read out of the player's own walletbond file.
 *
 * The release does not repaint GoldenEye's folder: it draws a model of its own,
 * walletbond. It is GoldenEye's folder rebuilt - the same nodes, the same
 * switches, each list node's quads where GoldenEye's are but a fifth the size
 * (bean = rom x 0.2 + a shift) - with new UVs and vertex colours: the cover and
 * the page are each one whole picture across their quads, where GoldenEye
 * repeats a tile, and it adds a back cover and spine left of the frame.
 *
 * So while Bean is on every list node of GoldenEye's model draws the release's
 * own triangles for it, brought into GoldenEye's units (a swap per node, as
 * every other Bean model: gevrBeanShownGdl). GoldenEye's switches still say what
 * shows, and front.c's camera and pans still say where. Nothing of the
 * release's geometry is kept in the source. The repaint of GoldenEye's own
 * textures (gevr_bean_folder.c) stays for the pictures the menus draw by number
 * and for the look when this cannot be built.
 *
 * Which node a draw belongs to is what the release numbers it with: a 0x30 draw
 * names its list node, and a plain one stands in the 0x17 section of the switch
 * above it. Both are matched to GoldenEye's list nodes in the order a walk of
 * the model meets them, switch targets included (DAB measured every one onto
 * its node's own rectangle to two units in five thousand).
 *
 * Included in gevr_bean.c (swapAdd, keepAlloc, nodeMatrix).
 */
#include "gevr_bean_foldermesh.h"

#define BEANFOLDER_ROMNODES 46   /* GoldenEye's list nodes, walked in order */
#define BEANFOLDER_SCALE    0.2f /* the release's units in GoldenEye's */
#define BEANFOLDER_BATCH    15   /* vertices a G_VTX (gevrBeanEmitList's) */
#define BEANFOLDER_TEXELS   32   /* a stand-in's nominal square */

/* A draw the release makes with no picture at all: the mission grid's black
 * board (its triangles name the clip's picture with every uv at 0) */
#define BEANFOLDER_NOTEX    -2

/* the soft square every drop shadow is drawn with, a mask in its vertex colour */
#define BEANFOLDER_SHADOW   64

/* ROM node 0 is the frame the folder stands in, 1 the tabs, 2 the paper, 3 the
 * blank page, 4 and 5 the slides and their film strip, 6-10 the stamps, 11-16
 * the photograph of Bond, its clip and its shadow, 17-38 the briefing
 * photographs, 39-45 the cover's photographs. */
static const struct { s16 node; s16 rom; } beanFolderByNode[] = {
	{  0,  0 }, {  1, 39 }, {  3,  3 }, {  4,  4 }, {  7,  5 }, {  8, 16 },
	{  9, 12 }, { 10, 13 }, { 11, 14 }, { 12, 15 }, { 13, 45 }, { 14, 41 },
	{ 15, 42 }, { 16, 43 }, { 17, 44 }, { 18, 38 }, { 39,  7 }, { 40,  6 },
	{ 41,  8 }, { 42,  9 }, { 43, 10 },
	/* 19-38 are the twenty missions' pairs of briefing photographs, 18-37 */
};

static const struct { s16 cond; s16 rom; } beanFolderByCond[] = {
	{ -1,  0 }, /* the back cover and spine, which GoldenEye has no node for */
	{  1, 39 }, {  2,  1 }, {  5,  2 }, {  8, 11 }, { 18, 17 }, { 13, 40 },
};

struct beanfoldertri {
	s16 rom;
	s16 tex;
	s16 node;   /* the release's node number, -1 for none */
	struct gevrBeanWalkVtx v[3];
};

static struct {
	ModelNode *nodes[BEANFOLDER_ROMNODES];
	Vtx *vtx[BEANFOLDER_ROMNODES];   /* each node's, for the slides' colours */
	int numvtx[BEANFOLDER_ROMNODES];
	struct beanfoldertri *tris;
	int numtris, maxtris, fixed;
	float uvscale;
	const struct gevrCaff *caff;
	int texfile[256], ntex;
} beanFolder;

/* The release has no screen of four folders (DAB swaps its folder in around
 * the one folder alone, gexfront.c frontDrawFolder): front.c's file select
 * draws GoldenEye's own, repainted, while this is set */
static const ModelFileHeader *s_folderOwner;
static int s_folderPlain;

void gevrBeanFolderPlain(int on)
{
	s_folderPlain = on != 0;
}

/* the release's own folder is up: front.c lays its menus out as the release
 * does, and on a 16:9 screen stretches them across it (frontBeanStretched) */
int gevrBeanFolderUp(void)
{
	/* built with Bean's files present, drawn only while Bean is on (activeSwap) */
	return s_folderOwner != NULL && gevrBeanIsEnabled();
}

static int beanFolderPlain(const ModelFileHeader *owner)
{
	return s_folderPlain && owner && owner == s_folderOwner;
}

static int beanFolderRomFor(const struct gevrBeanWalkDraw *d)
{
	if (d->node >= 19 && d->node <= 38)
		return d->node - 1;
	if (d->node >= 0) {
		for (unsigned i = 0; i < sizeof(beanFolderByNode) / sizeof(beanFolderByNode[0]); i++)
			if (beanFolderByNode[i].node == d->node)
				return beanFolderByNode[i].rom;
		return -1;
	}
	for (unsigned i = 0; i < sizeof(beanFolderByCond) / sizeof(beanFolderByCond[0]); i++)
		if (beanFolderByCond[i].cond == (d->numconds ? d->conds[d->numconds - 1] : -1))
			return beanFolderByCond[i].rom;
	return -1;
}

/*
 * The release's folder was built for a 4:3 picture stretched to the television,
 * and has faults the GoldenEye XBLA Community Edition corrects in its copy of the
 * file ("Tweaked menu briefing model for widescreen"); drawn at its own shape on
 * a wide screen they show (DAB, the tester's F3s of 2026-09-26):
 * - the drop shadows (picture 64, a soft square drawn as a mask in its vertex
 *   colour) of the page and the two photographs are white: they are black;
 * - where those shadows meet their picture's last row, v stops a sixty-fourth
 *   short of it, so the clamped edge does not bleed.
 * Every other shadow the release leaves white is black too (the owner, 2026-12-17:
 * the Community Edition's dark shadows over the release's light ones). DAB also
 * turns the inner cover's strip olive (two vertices black, 0x111111); the release's
 * dark strip is kept, as the owner compared it in Xenia. The desk itself gets
 * wings (beanFolderDeskWings). Each fix is keyed on the release's own vertex, so a
 * copy that has had it (the Community Edition's) matches nothing and is drawn as
 * it is.
 */
struct beanfolderfix {
	s16 tex;
	float pos[3];   /* the release's */
	s16 uv[2];      /* raw, as the file has them */
	u32 abgr;       /* as the file has it */
	s16 v;          /* the new raw v */
	u32 newabgr;
};

static const struct beanfolderfix beanFolderFixes[] = {
	/* the page's shadow */
	{ 64, {  316.4f, -483.4f, -20.0f }, { 1167, 1023 }, 0xfcffffff, 1007, 0xfc000000 },
	{ 64, {  290.0f,  460.0f, -20.0f }, { -8563, 1023 }, 0xfcffffff, 1007, 0xfc000000 },
	{ 64, {  290.0f, -460.0f, -20.0f }, { 1024,    0 }, 0xfcffffff,    0, 0xfc000000 },
	/* Bond's photograph's */
	{ 64, { -393.6f,  124.8f,  -9.5f }, { -168, 1023 }, 0xfcffffff, 1007, 0xfc000000 },
	{ 64, { -132.5f,  124.8f,  -9.5f }, { 2264, 1024 }, 0xfcffffff, 1008, 0xfc000000 },
	{ 64, { -132.5f,  143.8f,  -9.5f }, { 2264,    0 }, 0xfcffffff,    0, 0xfc000000 },
	{ 64, { -368.3f,  143.8f,  -9.5f }, {   27,    0 }, 0xfcffffff,    0, 0xfc000000 },
	{ 64, { -393.6f,  124.8f,  -9.5f }, { 1024, 1024 }, 0xfcffffff, 1008, 0xfc000000 },
	{ 64, { -368.3f,  143.8f,  -9.5f }, { 1024,    0 }, 0xfcffffff,    0, 0xfc000000 },
	{ 64, { -368.3f,  462.9f,  -9.5f }, { -3481, 1023 }, 0xfcffffff, 1007, 0xfc000000 },
	/* the briefing photograph's */
	{ 64, {  -22.9f,  183.8f,  -9.5f }, { 1024, 1023 }, 0xfcffffff, 1007, 0xfc000000 },
	{ 64, {   -1.5f,  202.5f,  -9.5f }, { 1024,    0 }, 0xfcffffff,    0, 0xfc000000 },
	{ 64, {   -1.5f,  462.9f,  -9.5f }, { -1972, 1024 }, 0xfcffffff, 1008, 0xfc000000 },
	{ 64, {   -1.5f,  202.5f,  -9.5f }, { -2467,   0 }, 0xfcffffff,    0, 0xfc000000 },
	{ 64, {  -22.9f,  183.8f,  -9.5f }, { -2886, 1024 }, 0xfcffffff, 1008, 0xfc000000 },
	{ 64, {  244.4f,  183.8f,  -9.5f }, { 2886, 1024 }, 0xfcffffff, 1008, 0xfc000000 },
	{ 64, {  244.4f,  202.5f,  -9.5f }, { 2845,    0 }, 0xfcffffff,    0, 0xfc000000 },
};

/* the file's ABGR as the reader hands it over, ARGB */
static u32 beanFolderArgb(u32 abgr)
{
	return (abgr & 0xff00ff00u) | ((abgr >> 16) & 0xffu) | ((abgr & 0xffu) << 16);
}

static void beanFolderFix(const struct gevrBeanWalkDraw *d, struct gevrBeanWalkVtx *v)
{
	const float scale = d->uvscale > 0.0f ? d->uvscale : 1.0f;
	const s32 raw[2] = { (s32)floorf(v->uv[0] * scale + 0.5f), (s32)floorf(v->uv[1] * scale + 0.5f) };
	for (unsigned i = 0; i < sizeof(beanFolderFixes) / sizeof(beanFolderFixes[0]); i++) {
		const struct beanfolderfix *f = &beanFolderFixes[i];
		if (f->tex != d->tex || raw[0] != f->uv[0] || raw[1] != f->uv[1] || v->argb != beanFolderArgb(f->abgr) ||
		    fabsf(v->pos[0] - f->pos[0]) > 0.2f || fabsf(v->pos[1] - f->pos[1]) > 0.2f ||
		    fabsf(v->pos[2] - f->pos[2]) > 0.2f)
			continue;
		v->uv[1] = f->v / scale;
		v->argb = beanFolderArgb(f->newabgr);
		beanFolder.fixed++;
		return;
	}
	if (d->tex == BEANFOLDER_SHADOW && (v->argb & 0x00ffffffu) == 0x00ffffffu) {
		v->argb &= 0xff000000u;
		beanFolder.fixed++;
	}
}

static int beanFolderGrow(int more)
{
	if (beanFolder.numtris + more <= beanFolder.maxtris)
		return 1;
	const int want = beanFolder.maxtris ? beanFolder.maxtris * 2 + more : 256 + more;
	struct beanfoldertri *grown = realloc(beanFolder.tris, sizeof(*grown) * (size_t)want);
	if (!grown)
		return 0;
	beanFolder.tris = grown;
	beanFolder.maxtris = want;
	return 1;
}

/*
 * The blank sheet (ROM node 3: cheats, achievements, the multiplayer set-up
 * pages) is the paper of every other page (node 2) without its crest: picture
 * 1 is picture 2's paper less the crest. But the release tints it yellow
 * (cdc497, darker than the paper's white) and maps its right edge onto the
 * shadow's last columns, a flat band between it and the tabs. Its triangles
 * that stand where the paper's do take the paper's (the edge), the rest the
 * paper's colour.
 */
static int beanFolderSameTri(const struct beanfoldertri *a, const struct beanfoldertri *b, int *match)
{
	for (int i = 0; i < 3; i++) {
		match[i] = -1;
		for (int j = 0; j < 3; j++)
			if (fabsf(a->v[i].pos[0] - b->v[j].pos[0]) <= 0.2f && fabsf(a->v[i].pos[1] - b->v[j].pos[1]) <= 0.2f &&
			    fabsf(a->v[i].pos[2] - b->v[j].pos[2]) <= 0.2f)
				match[i] = j;
		if (match[i] < 0)
			return 0;
	}
	return 1;
}

static void beanFolderBlankPaper(void)
{
	const struct beanfoldertri *paper = NULL;
	for (int i = 0; i < beanFolder.numtris && !paper; i++)
		if (beanFolder.tris[i].rom == 2 && beanFolder.tris[i].tex == 2)
			paper = &beanFolder.tris[i];
	if (!paper)
		return;
	for (int i = 0; i < beanFolder.numtris; i++) {
		struct beanfoldertri *t = &beanFolder.tris[i];
		int match[3], k;
		if (t->rom != 3)
			continue;
		for (k = 0; k < beanFolder.numtris; k++) {
			const struct beanfoldertri *f = &beanFolder.tris[k];
			if (f->rom == 2 && f->tex == 2 && beanFolderSameTri(t, f, match))
				break;
		}
		if (k < beanFolder.numtris) {
			const struct beanfoldertri *f = &beanFolder.tris[k];
			t->tex = f->tex;
			for (int j = 0; j < 3; j++) {
				memcpy(t->v[j].uv, f->v[match[j]].uv, sizeof(t->v[j].uv));
				t->v[j].argb = f->v[match[j]].argb;
			}
		} else {
			for (int j = 0; j < 3; j++)
				t->v[j].argb = paper->v[0].argb;
		}
		beanFolder.fixed += 3;
	}
}
/*
 * The desk's wings: from each outer edge of the frame the release's node 0
 * draws in picture 0, a quad as tall as that edge out to BEANFOLDER_DESKREACH
 * either side of the frame's middle (32:9). Its u goes on at the frame's own
 * density and turns back, a mirror, wherever it would leave the cloth: the
 * white round the picture on the left, the crest on the right. A frame whose
 * edges are already off that cloth (the Community Edition's) gets none.
 */
#define BEANFOLDER_DESKREACH 1260.0f
#define BEANFOLDER_CLOTH0    54.0f   /* picture 0's cloth the wings may use, in the file's raw u: */
#define BEANFOLDER_CLOTH1    620.0f  /* from the frame's left edge to short of the crest */

static void beanFolderDeskWings(void)
{
	struct gevrBeanWalkVtx lo[2], hi[2];
	int nlo = 0, nhi = 0, at = 0;
	float minx = 1e9f, maxx = -1e9f, mid, density;
	const float scale = beanFolder.uvscale;
	for (int i = 0; i < beanFolder.numtris; i++) {
		if (beanFolder.tris[i].node != 0 || beanFolder.tris[i].tex != 0)
			continue;
		for (int j = 0; j < 3; j++) {
			const float x = beanFolder.tris[i].v[j].pos[0];
			if (x < minx) minx = x;
			if (x > maxx) maxx = x;
		}
	}
	if (maxx <= minx)
		return;
	/* the two vertices on each outer edge, top and bottom */
	for (int i = 0; i < beanFolder.numtris; i++) {
		if (beanFolder.tris[i].node != 0 || beanFolder.tris[i].tex != 0)
			continue;
		for (int j = 0; j < 3; j++) {
			const struct gevrBeanWalkVtx *v = &beanFolder.tris[i].v[j];
			struct gevrBeanWalkVtx *edge = v->pos[0] == minx ? lo : v->pos[0] == maxx ? hi : NULL;
			int *n = v->pos[0] == minx ? &nlo : &nhi;
			if (!edge || (*n == 1 && edge[0].pos[1] == v->pos[1]) || *n == 2)
				continue;
			edge[(*n)++] = *v;
		}
	}
	mid = (minx + maxx) * 0.5f;
	if (nlo != 2 || nhi != 2 || maxx - mid >= BEANFOLDER_DESKREACH || lo[0].uv[0] != lo[1].uv[0] ||
	    hi[0].uv[0] != hi[1].uv[0] || lo[0].uv[0] < BEANFOLDER_CLOTH0 / scale || hi[0].uv[0] > BEANFOLDER_CLOTH1 / scale)
		return;
	density = (hi[0].uv[0] - lo[0].uv[0]) / (maxx - minx);
	/* drawn straight after the desk and before the back cover, which stands
	 * over the left wing: after the last of the desk's triangles */
	for (int i = 0; i < beanFolder.numtris; i++)
		if (beanFolder.tris[i].node == 0 && beanFolder.tris[i].tex == 0)
			at = i + 1;
	for (int side = 0; side < 2; side++) {
		const struct gevrBeanWalkVtx *edge = side ? hi : lo;
		const float far = side ? mid + BEANFOLDER_DESKREACH : mid - BEANFOLDER_DESKREACH;
		const float step = side ? 1.0f : -1.0f;
		const float ulo = BEANFOLDER_CLOTH0 / scale, uhi = BEANFOLDER_CLOTH1 / scale;
		float x = edge[0].pos[0], u = edge[0].uv[0];
		float du = density * step;   /* u per unit of x, going outwards */
		/* segment by segment: on at the frame's density until u meets the
		 * cloth's bound, then back the other way, a mirror at each turn */
		for (int seg = 0; seg < 8 && (far - x) * step > 0.5f; seg++) {
			struct gevrBeanWalkVtx q[4];
			float len = (far - x) * step, room;
			if ((du < 0 && u <= ulo) || (du > 0 && u >= uhi))
				du = -du;
			room = du < 0 ? (u - ulo) / -du : (uhi - u) / du;
			if (room < len)
				len = room;
			if (len <= 0.5f) {
				du = -du;
				continue;
			}
			if (!beanFolderGrow(2))
				return;
			q[0] = edge[0];
			q[1] = edge[1];
			q[0].pos[0] = q[1].pos[0] = x;
			q[0].uv[0] = q[1].uv[0] = u;
			q[2] = q[1];
			q[3] = q[0];
			q[2].pos[0] = q[3].pos[0] = x + len * step;
			q[2].uv[0] = q[3].uv[0] = u + len * du;
			memmove(&beanFolder.tris[at + 2], &beanFolder.tris[at], sizeof(*beanFolder.tris) * (size_t)(beanFolder.numtris - at));
			beanFolder.numtris += 2;
			for (int t = 0; t < 2; t++) {
				struct beanfoldertri *tri = &beanFolder.tris[at++];
				tri->rom = 0;
				tri->tex = 0;
				tri->node = 0;
				tri->v[0] = q[0];
				tri->v[1] = q[t ? 2 : 1];
				tri->v[2] = q[t ? 3 : 2];
			}
			x += len * step;
			u += len * du;
		}
	}
	GEVR_BEAN_LOG("gevr bean folder: the desk carried out to %.0f either side of the folder", BEANFOLDER_DESKREACH);
}

static void beanFolderTake(const struct gevrBeanWalkDraw *d, void *arg)
{
	const int rom = beanFolderRomFor(d);
	int tex = BEANFOLDER_NOTEX;
	(void)arg;
	if (d->uvscale > 0.0f)
		beanFolder.uvscale = d->uvscale;
	for (int i = 0; i < d->numvtx; i++)
		if (d->vtx[i].uv[0] != 0.0f || d->vtx[i].uv[1] != 0.0f) {
			tex = d->tex;
			break;
		}
	if (rom < 0) {
		GEVR_BEAN_LOG("gevr bean folder: the release's folder draws node %d (section %d), which no node of "
		              "GoldenEye's is - left out", d->node, d->numconds ? d->conds[d->numconds - 1] : -1);
		return;
	}
	for (int i = 0; i + 2 < d->numvtx; i += 3) {
		if (!beanFolderGrow(1))
			return;
		struct beanfoldertri *t = &beanFolder.tris[beanFolder.numtris++];
		t->rom = (s16)rom;
		t->tex = (s16)tex;
		t->node = (s16)d->node;
		memcpy(t->v, &d->vtx[i], sizeof(t->v));
		for (int j = 0; j < 3; j++)
			beanFolderFix(d, &t->v[j]);
	}
}

/* GoldenEye's list nodes in walk order, switch targets included (DAB's walk
 * over the converted model: a toggle's child is its target) */
static int beanFolderRomNodes(ModelNode *node, ModelNode **out, int num, int depth)
{
	for (; node && depth < 64; node = node->Next) {
		const int op = nodeOp(node);
		ModelNode *child = node->Child;
		if (op == MODELNODE_OPCODE_DL || op == MODELNODE_OPCODE_DLCOLLISION) {
			if (num < BEANFOLDER_ROMNODES)
				out[num] = node;
			num++;
		} else if (op == MODELNODE_OPCODE_SWITCH) {
			child = node->Data ? node->Data->Switch.Controls : NULL;
		}
		if (child)
			num = beanFolderRomNodes(child, out, num, depth + 1);
	}
	return num;
}

/* a list node's own vertices' extent, in GoldenEye's units */
static int beanFolderRomExtent(ModelNode *node, float *lo, float *hi)
{
	Vertex *verts;
	int count, type;
	Gfx *primary;
	dlVerts(node, &verts, &count, &type, &primary);
	for (int k = 0; k < 3; k++) {
		lo[k] = 1e9f;
		hi[k] = -1e9f;
	}
	for (int i = 0; verts && i < count; i++)
		for (int k = 0; k < 3; k++) {
			const float p = verts[i].coord.AsArray[k];
			if (p < lo[k]) lo[k] = p;
			if (p > hi[k]) hi[k] = p;
		}
	return verts && count > 0;
}

/* the release's triangles for one of GoldenEye's nodes: their extent in its own units */
static int beanFolderBeanExtent(int rom, int tex, float *lo, float *hi)
{
	int found = 0;
	for (int k = 0; k < 3; k++) {
		lo[k] = 1e9f;
		hi[k] = -1e9f;
	}
	for (int i = 0; i < beanFolder.numtris; i++) {
		if (beanFolder.tris[i].rom != rom || (tex >= 0 && beanFolder.tris[i].tex != tex))
			continue;
		for (int j = 0; j < 3; j++)
			for (int k = 0; k < 3; k++) {
				const float p = beanFolder.tris[i].v[j].pos[k];
				if (p < lo[k]) lo[k] = p;
				if (p > hi[k]) hi[k] = p;
			}
		found = 1;
	}
	return found;
}

/*
 * How the release draws each of its pictures, read off its pixel shaders (DAB).
 * Most are the picture times the vertex colour. The cursor's shadow and the
 * OHMSS title carry no alpha: their brightness is how much of the vertex colour
 * covers the page. The paperclip is the same but keeps its own grey. The stamps
 * are grey ink with an alpha of its own, in the vertex colour.
 */
#define BEANFOLDER_CLIP    66
#define BEANFOLDER_PICTURE 0
#define BEANFOLDER_MASK    1
#define BEANFOLDER_STAMP   2
#define BEANFOLDER_PLAIN   3

static int beanFolderKind(int tex)
{
	if (tex == BEANFOLDER_NOTEX)
		return BEANFOLDER_PLAIN;
	if (tex >= 64 && tex <= 66)
		return BEANFOLDER_MASK;
	if (tex >= 68 && tex <= 70)
		return BEANFOLDER_STAMP;
	return BEANFOLDER_PICTURE;
}

/* a picture's stand-in by the model's index, bound once until the next reset:
 * a mask as white with its brightness for alpha */
static const void *beanFolderTile(int tex)
{
	char key[48];
	int w = 0, h = 0;
	u8 *rgba;
	if (tex < 0 || tex >= beanFolder.ntex)
		return NULL;
	snprintf(key, sizeof(key), "gefolder/bean/%d", tex);
	rgba = gevrBeanTexDecodeRgba(beanFolder.caff, beanFolder.texfile[tex], &w, &h);
	if (rgba && beanFolderKind(tex) == BEANFOLDER_MASK)
		for (int i = 0; i < w * h; i++) {
			u8 *px = rgba + (size_t)i * 4;
			px[3] = (u8)((px[0] * 77 + px[1] * 150 + px[2] * 29) >> 8);
			if (tex != BEANFOLDER_CLIP)
				px[0] = px[1] = px[2] = 0xff;
		}
	return rgba ? gevrBeanTexBindRgba(key, rgba, w, h) : NULL;
}

/* whether the release repeats the picture or holds its edge: the cover, the
 * paper and the cursor's shadow repeat; the photographs, the clip, the stamps
 * and the film strip's holes do not */
static int beanFolderWraps(int tex)
{
	return tex <= 2 || tex == 64;
}

/* the state a picture is drawn in: blended, both faces, texel times vertex colour, unlit */
static Gfx *beanFolderPictureState(Gfx *g, int tex, const void *tile)
{
	gDPPipeSync(g++);
	if (tile) {
		const int wrap = beanFolderWraps(tex) ? G_TX_WRAP : G_TX_CLAMP;
		const int mask = beanFolderWraps(tex) ? 5 : 0;   /* 32 texels */
		gSPTexture(g++, 0xffff, 0xffff, 0, G_TX_RENDERTILE, G_ON);
		gDPLoadTextureBlock(g++, tile, G_IM_FMT_RGBA, G_IM_SIZ_16b, 16, 16, 0, G_TX_WRAP, G_TX_WRAP, 4, 4,
		                    G_TX_NOLOD, G_TX_NOLOD);
		gDPSetTile(g++, G_IM_FMT_RGBA, G_IM_SIZ_16b, ((BEANFOLDER_TEXELS * 2) + 7) >> 3, 0, G_TX_RENDERTILE, 0,
		           wrap, mask, G_TX_NOLOD, wrap, mask, G_TX_NOLOD);
		gDPSetTileSize(g++, G_TX_RENDERTILE, 0, 0, (BEANFOLDER_TEXELS - 1) << G_TEXTURE_IMAGE_FRAC,
		               (BEANFOLDER_TEXELS - 1) << G_TEXTURE_IMAGE_FRAC);
	} else {
		gSPTexture(g++, 0, 0, 0, G_TX_RENDERTILE, G_OFF);
	}
	gDPSetCycleType(g++, G_CYC_1CYCLE);
	gDPSetRenderMode(g++, G_RM_XLU_SURF, G_RM_XLU_SURF2);
	gDPSetTexturePersp(g++, G_TP_PERSP);
	gDPSetTextureFilter(g++, G_TF_BILERP);
	gDPSetTextureLUT(g++, G_TT_NONE);
	gDPSetAlphaCompare(g++, G_AC_NONE);
	if (!tile || beanFolderKind(tex) == BEANFOLDER_PLAIN) {
		gDPSetCombineLERP(g++, 0, 0, 0, SHADE, 0, 0, 0, SHADE, 0, 0, 0, SHADE, 0, 0, 0, SHADE);
	} else if (beanFolderKind(tex) == BEANFOLDER_STAMP) {
		gDPSetCombineLERP(g++, 0, 0, 0, SHADE, TEXEL0, 0, SHADE, 0, 0, 0, 0, SHADE, TEXEL0, 0, SHADE, 0);
	} else {
		gDPSetCombineLERP(g++, TEXEL0, 0, SHADE, 0, TEXEL0, 0, SHADE, 0, TEXEL0, 0, SHADE, 0, TEXEL0, 0, SHADE, 0);
	}
	return g;
}

/* One node's list under the node's own matrix: the release's pictures,
 * colours and triangles in the release's own order. NULL for none. */
static Gfx *beanFolderBuildList(int rom, const float *shift)
{
	int numtris = 0, numdraws = 0, lasttex = -1, nv = 0;
	Gfx *gdl, *g;
	Vtx *vtx;
	for (int i = 0; i < beanFolder.numtris; i++)
		if (beanFolder.tris[i].rom == rom) {
			numtris++;
			if (beanFolder.tris[i].tex != lasttex) {
				numdraws++;
				lasttex = beanFolder.tris[i].tex;
			}
		}
	if (numtris == 0)
		return NULL;
	gdl = malloc(sizeof(Gfx) * (size_t)(16 + numdraws * 24 + numtris * 3));
	vtx = malloc(sizeof(Vtx) * (size_t)numtris * 3);
	if (!gdl || !vtx || !keepAlloc(gdl)) {
		free(gdl);
		free(vtx);
		return NULL;
	}
	if (!keepAlloc(vtx)) {
		free(vtx);
		return NULL;
	}
	g = gdl;
	{
		const int matrix = nodeMatrix(beanFolder.nodes[rom]);
		if (matrix >= 0) {
			gSPMatrix(g++, (void *)(uintptr_t)(0x03000000u + matrix * sizeof(Mtx)),
			          G_MTX_MODELVIEW | G_MTX_LOAD | G_MTX_NOPUSH);
		}
	}
	gSPClearGeometryMode(g++, G_LIGHTING | G_TEXTURE_GEN | G_TEXTURE_GEN_LINEAR | G_CULL_BOTH | G_FOG);
	gSPSetGeometryMode(g++, G_SHADE | G_SHADING_SMOOTH);
	lasttex = -1;
	for (int i = 0; i < beanFolder.numtris;) {
		const struct beanfoldertri *t = &beanFolder.tris[i];
		int first = nv, n = 0;
		if (t->rom != rom) {
			i++;
			continue;
		}
		if (t->tex != lasttex) {
			g = beanFolderPictureState(g, t->tex, t->tex >= 0 ? beanFolderTile(t->tex) : NULL);
			lasttex = t->tex;
		}
		/* a batch: this node's triangles in this picture, in the release's own order */
		while (i < beanFolder.numtris && n + 3 <= BEANFOLDER_BATCH) {
			const struct beanfoldertri *u = &beanFolder.tris[i];
			if (u->rom != rom) {
				i++;
				continue;
			}
			if (u->tex != lasttex)
				break;
			for (int j = 0; j < 3; j++) {
				const struct gevrBeanWalkVtx *bv = &u->v[j];
				Vtx *v = &vtx[nv++];
				v->v.ob[0] = posClamp((bv->pos[0] - shift[0]) / BEANFOLDER_SCALE);
				v->v.ob[1] = posClamp((bv->pos[1] - shift[1]) / BEANFOLDER_SCALE);
				v->v.ob[2] = posClamp((bv->pos[2] - shift[2]) / BEANFOLDER_SCALE);
				v->v.flag = 0;
				/* s10.5 of the stand-in's nominal square; the release's v runs
				 * down its picture and the picture is held bottom row first. Less
				 * the half texel a filtered draw adds (fast3d uvCentre), which is
				 * the nominal square's: a sixty-fourth of the whole picture, that
				 * put the back cover's right edge on picture 0's white surround
				 * (a pale strip right of the tabs) */
				v->v.tc[0] = tcClamp((bv->uv[0] * BEANFOLDER_TEXELS - 0.5f) * 32.0f);
				v->v.tc[1] = tcClamp(((1.0f - bv->uv[1]) * BEANFOLDER_TEXELS - 0.5f) * 32.0f);
				v->v.cn[0] = (bv->argb >> 16) & 0xff;
				v->v.cn[1] = (bv->argb >> 8) & 0xff;
				v->v.cn[2] = bv->argb & 0xff;
				v->v.cn[3] = (bv->argb >> 24) & 0xff;
				n++;
			}
			i++;
		}
		if (n > 0) {
			gSPVertex(g++, osVirtualToPhysical(&vtx[first]), n, 0);
			for (int k = 0; k < n; k += 3)
				gSP1Triangle(g++, k, k + 1, k + 2, 0);
		}
	}
	gDPPipeSync(g++);
	gSPEndDisplayList(g++);
	beanFolder.vtx[rom] = vtx;
	beanFolder.numvtx[rom] = nv;
	return gdl;
}

/*
 * Reads the release's folder and lays a list on every list node of GoldenEye's
 * it has triangles for (none on the rest, whose pictures would stand out).
 * Checked against GoldenEye's model first: the paper and the tabs have to land
 * on GoldenEye's own, or this is not the folder the tables were written for and
 * the repainted one is drawn instead. Returns how many lists it laid.
 */
static int beanFolderBuild(ModelFileHeader *header, const struct gevrCaff *caff)
{
	float romlo[3], romhi[3], beanlo[3], beanhi[3], shift[3];
	int numnodes, lists = 0, walked;
	free(beanFolder.tris);
	memset(&beanFolder, 0, sizeof(beanFolder));
	if (!header || !header->RootNode || !caff)
		return 0;
	numnodes = beanFolderRomNodes(header->RootNode, beanFolder.nodes, 0, 0);
	if (numnodes != BEANFOLDER_ROMNODES) {
		GEVR_BEAN_LOG("gevr bean folder: GoldenEye's folder has %d list nodes, not %d - the release's own folder "
		              "is not drawn", numnodes, BEANFOLDER_ROMNODES);
		return 0;
	}
	beanFolder.caff = caff;
	for (uint32_t i = 0; i < caff->numfiles && beanFolder.ntex < 256; i++) {
		uint32_t blen = 0;
		const uint8_t *b = gevrCaffBlob(caff, (int)i, &blen);
		if (b && blen >= 8 && memcmp(b, "texture", 7) == 0 && b[7] == 0)
			beanFolder.texfile[beanFolder.ntex++] = (int)i;
	}
	beanFolder.uvscale = 1.0f;
	walked = gevrBeanWalkDraws(caff, beanFolderTake, NULL);
	if (walked == 0 || beanFolder.numtris == 0)
		goto done;
	beanFolderDeskWings();
	beanFolderBlankPaper();
	/* the shift, off the paper with the crest (node 2, picture 2): the middle
	 * of the release's rectangle less a fifth of the middle of GoldenEye's */
	if (!beanFolderRomExtent(beanFolder.nodes[2], romlo, romhi) || !beanFolderBeanExtent(2, 2, beanlo, beanhi)) {
		GEVR_BEAN_LOG("gevr bean folder: the release's folder has no paper - not drawn");
		goto done;
	}
	for (int k = 0; k < 3; k++)
		shift[k] = (beanlo[k] + beanhi[k]) * 0.5f - (romlo[k] + romhi[k]) * 0.5f * BEANFOLDER_SCALE;
	/* and the tabs' place, to 25 of GoldenEye's units */
	if (!beanFolderRomExtent(beanFolder.nodes[1], romlo, romhi) || !beanFolderBeanExtent(1, -1, beanlo, beanhi) ||
	    fabsf((beanlo[0] - shift[0]) / BEANFOLDER_SCALE - romlo[0]) > 25.0f ||
	    fabsf((beanhi[1] - shift[1]) / BEANFOLDER_SCALE - romhi[1]) > 25.0f) {
		GEVR_BEAN_LOG("gevr bean folder: the release's folder does not stand on GoldenEye's - not drawn");
		goto done;
	}
	s_registrationOwner = header;
	s_registrationGroup = NULL;
	s_folderOwner = header;
	for (int rom = 0; rom < BEANFOLDER_ROMNODES; rom++) {
		ModelNode *n = beanFolder.nodes[rom];
		Vertex *verts;
		int count, type;
		Gfx *primary, *list = beanFolderBuildList(rom, shift);
		dlVerts(n, &verts, &count, &type, &primary);
		/* type 0: the list sets its own modes, the node none (model.c) */
		swapAdd(n, primary, list, 0);
		lists += list != NULL;
	}
	s_registrationOwner = NULL;
	GEVR_BEAN_LOG("gevr bean folder: the release's own folder, %d triangles on %d of GoldenEye's %d nodes "
	              "(shift %.1f %.1f %.1f), %d of its vertices corrected", beanFolder.numtris, lists,
	              BEANFOLDER_ROMNODES, shift[0], shift[1], shift[2], beanFolder.fixed);
done:
	free(beanFolder.tris);
	beanFolder.tris = NULL;
	beanFolder.numtris = beanFolder.maxtris = 0;
	beanFolder.caff = NULL;
	return lists;
}

/* The release's slides are its own quads in its own order, so each vertex takes
 * the colour GoldenEye's front end gave the ROM slide whose middle it is nearest
 * (DAB geFolderBeanColourSlides; front.c lights the open missions' slides) */
void gevrBeanFolderColourSlides(void *node, const void *vertices, int numvertices)
{
	const Vertex *colours = vertices;
	Vertex *verts;
	int count, type, rom = -1;
	Gfx *primary;
	if (!node || !colours)
		return;
	for (int i = 0; i < BEANFOLDER_ROMNODES; i++)
		if (beanFolder.nodes[i] == node && beanFolder.vtx[i] && swapOf(node))
			rom = i;
	if (rom < 0)
		return;
	dlVerts(node, &verts, &count, &type, &primary);
	if (!verts || count < 4 || numvertices < count)
		return;
	for (int i = 0; i < beanFolder.numvtx[rom]; i++) {
		Vtx *v = &beanFolder.vtx[rom][i];
		float best = 1e30f;
		int slide = 0;
		for (int m = 0; m + 3 < count; m += 4) {
			float x = 0, y = 0, d;
			for (int j = 0; j < 4; j++) {
				x += verts[m + j].coord.AsArray[0] * 0.25f;
				y += verts[m + j].coord.AsArray[1] * 0.25f;
			}
			d = (v->v.ob[0] - x) * (v->v.ob[0] - x) + (v->v.ob[1] - y) * (v->v.ob[1] - y);
			if (d < best) {
				best = d;
				slide = m;
			}
		}
		v->v.cn[0] = colours[slide].r;
		v->v.cn[1] = colours[slide].g;
		v->v.cn[2] = colours[slide].b;
		v->v.cn[3] = colours[slide].a;
	}
}
