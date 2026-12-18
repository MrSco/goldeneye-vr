/* Weighted bind-pose mapping follows DAB's importer (port/licenses/dabs-mod.txt).
 * Pose and commands are copied into the frame arena: model definitions are
 * shared by instances, and the renderer consumes the lists after this walk. */
static int beanInverse3(const float a[9], float out[9])
{
	float d = a[0] * (a[4] * a[8] - a[5] * a[7]) - a[1] * (a[3] * a[8] - a[5] * a[6]) +
	          a[2] * (a[3] * a[7] - a[4] * a[6]);
	if (!isfinite(d) || fabsf(d) < 1e-12f)
		return 0;
	out[0] = (a[4] * a[8] - a[5] * a[7]) / d;
	out[1] = (a[2] * a[7] - a[1] * a[8]) / d;
	out[2] = (a[1] * a[5] - a[2] * a[4]) / d;
	out[3] = (a[5] * a[6] - a[3] * a[8]) / d;
	out[4] = (a[0] * a[8] - a[2] * a[6]) / d;
	out[5] = (a[2] * a[3] - a[0] * a[5]) / d;
	out[6] = (a[3] * a[7] - a[4] * a[6]) / d;
	out[7] = (a[1] * a[6] - a[0] * a[7]) / d;
	out[8] = (a[0] * a[4] - a[1] * a[3]) / d;
	return 1;
}

#include "gevr_bean_wounds.inc.h"
#include "gevr_bean_gpu.inc.h"
#include "gevr_bean_caps.inc.h"

/* A root registry entry is rendered once, before native limb/LOD traversal.
 * Heads, hats and held weapons remain independent native model attachments. */
void *gevrBeanWholeModelGdl(Model *model)
{
    if(!model || !model->obj)return NULL;
    ModelNode *root=model->obj->RootNode;
    struct beanSwap *swap=activeSwap(root);
    return swap && swap->skin && !swap->original ? gevrBeanRenderGdl(root,NULL,model) : NULL;
}

void *gevrBeanWholeJointGdl(ModelHitEntry *entry,ModelHitEntry *first)
{
    /* The joint list may interleave body, weapon and hat models after sorting.
     * Draw each instance once, retaining all native hit and attachment entries. */
    for(ModelHitEntry *p=first;p && p!=entry;p=p->next)
        if(p->model==entry->model)return NULL;
    return gevrBeanWholeModelGdl(entry->model);
}

/* A cut body's skin on the GPU. The CPU pose below gives each triangle one
 * piece and carries its influences across the cut into that piece's frame at
 * the body's bind pose (s_cuts.remap). Those choices depend only on the body
 * and its cuts, so they are made once, into a skin of its own: each influence
 * on a plain matrix, its position and normal already carried over. A frame
 * then sets the palette, as for a whole body, and poses only the cut rims for
 * the caps. Posed on the CPU every frame, dismembered guards in view cost
 * 20-30 fps in VR (user, 2026-10-20, Jungle). A kept skin a list of the last
 * frames may still read is not given to another (the frame arena keeps two). */
/* Every cut skin a full pile shows: Bodies stay keeps up to 24 ragdolls (RD_BODIES),
 * a Bean guard a skin or two each. At 16 the rest were posed on the CPU every
 * frame - half the game thread at a pile of dismembered bodies (Bunker II,
 * 2026-10-30). A slot's mesh is made only when a cut body is drawn. */
#define BEAN_CUT_KEPT 128
struct beanCutKept {
	const struct beanSkin *skin;
	unsigned body, used;
	int cuts, anchor, back;
	int nbones, bones[GEVR_SKIN_BONES]; /* the palette's matrices */
	int *tripiece, *triother;
	GevrStaticMesh *mesh; /* skin->mesh's indices and runs, over the carried vertices */
};
static struct beanCutKept s_cutKept[BEAN_CUT_KEPT];

static void beanCutForget(struct beanCutKept *k)
{
	if (k->mesh) {
		gfx_static_mesh_release(k->mesh);
		free((void *)k->mesh->vertices);
		free((void *)k->mesh->gpuVertices);
		free((void *)k->mesh->gpuIndices);
		free(k->mesh);
	}
	free(k->tripiece);
	memset(k, 0, sizeof(*k));
}

static void beanCutReset(void)
{
	for (int i = 0; i < BEAN_CUT_KEPT; i++)
		beanCutForget(&s_cutKept[i]);
}

/* An empty slot, else the oldest no list of the last frames reads */
static struct beanCutKept *beanCutSlot(void)
{
	struct beanCutKept *best = NULL;
	for (int i = 0; i < BEAN_CUT_KEPT; i++) {
		struct beanCutKept *k = &s_cutKept[i];
		if (!k->mesh)
			return k;
		if (s_frameCount - k->used >= 3 && (!best || k->used < best->used))
			best = k;
	}
	if (best)
		beanCutForget(best);
	return best;
}

static int beanCutBone(struct beanCutKept *k, int matrix)
{
	for (int b = 0; b < k->nbones; b++)
		if (k->bones[b] == matrix)
			return b;
	if (k->nbones == GEVR_SKIN_BONES)
		return -1;
	k->bones[k->nbones] = matrix;
	return k->nbones++;
}

/* The piece a cut skin's triangle goes with. A body's skin is cut triangle by
 * triangle, each to the piece most of its weight follows. A head goes whole
 * with its own (the anchor's), as CE's rdPatch carries a native list - and
 * GoldenEye's head is one - with the piece of its owner matrix: cut triangle
 * by triangle, the ring a Bean head blends to the back stayed on the shoulders
 * after a head shot, a second chin over the head beside them and jagged flaps
 * on the stump (2026-11-27). *best becomes the triangle's own entry in
 * pieces (-1 for none), the others' strongest is the piece across the cut. */
static int beanCutHead(const struct beanSkin *skin, const Model *model, int anchorIndex, const int *pieces, int n,
                       int *best, int *owner)
{
	if (!skin->head)
		return n ? pieces[*best] : s_cuts.piece(model, anchorIndex);
	const int own = s_cuts.piece(model, anchorIndex);
	for (*best = 0; *best < n && pieces[*best] != own; ++*best) {}
	if (*best == n)
		*best = -1;
	*owner = anchorIndex;
	return own;
}

/* Of a triangle the cut divides between pieces a and b, the one whose side of
 * the cut's plane its middle lies on, in the death pose (gevrRagdollCutSide);
 * -1 when the ragdoll can't tell */
static int beanCutPlaneSide(const struct beanSkin *skin, Model *model, int first, int anchorIndex, int backIndex,
                            ModelNode *neck, int a, int b)
{
	if (!s_cuts.side || !s_cuts.death || first + 2 >= skin->nverts)
		return -1;
	const int count = model->obj->numMatrices;
	float mid[3] = {0, 0, 0};
	for (int c = first; c < first + 3; c++) {
		const struct beanSkinVert *src = &skin->verts[c];
		float at[3] = {0, 0, 0}, total = 0;
		for (int w = 0; w < 4; w++) {
			int matrix = src->matrix[w], back = matrix == -3;
			if (matrix == -2)
				matrix = anchorIndex;
			if (back)
				matrix = backIndex >= 0 ? backIndex : anchorIndex;
			if (!src->weight[w] || matrix < 0 || matrix >= count)
				continue;
			float local[3], world[3];
			for (int k = 0; k < 3; k++)
				local[k] = src->p[w][k] + (back && neck ? neck->Data->Group.Origin.f[k] : 0);
			s_cuts.death(model, matrix, local, world);
			for (int k = 0; k < 3; k++)
				at[k] += src->weight[w] * world[k];
			total += src->weight[w];
		}
		if (total <= 0)
			return -1;
		for (int k = 0; k < 3; k++)
			mid[k] += at[k] / total / 3.0f;
	}
	return s_cuts.side(model, a, b, mid);
}

/* The matrix of the group above the one drawn with matrix m (the back above
 * the neck), -1 none */
static int beanParentMatrix(Model *model, int m)
{
	ModelNode *n = model->obj->RootNode;
	while (n) {
		if (nodeOp(n) == MODELNODE_OPCODE_GROUP && n->Data && n->Data->Group.MatrixIDs[0] == m)
			return n->Parent ? nodeMatrix(n->Parent) : -1;
		if (n->Child) {
			n = n->Child;
			continue;
		}
		while (n && !n->Next)
			n = n->Parent;
		if (n)
			n = n->Next;
	}
	return -1;
}

/* The head's piece once the head is off, -1 while it is on: from the body's
 * own head section (its corners as they are), the triangle that hangs from
 * a matrix whose parent is on another piece. All of the section goes with
 * it, whatever bone a triangle hangs from: those on the back stayed on the
 * body, and the rim ran between two collapsed parts (every edge of length
 * 0), the collar left open (2026-11-28). */
static int beanStubHeadPiece(struct beanSkin *skin, Model *model, const int *stubAt)
{
	const int count = model->obj->numMatrices;
	for (int i = 0; stubAt && i + 2 < skin->nverts; i += 3) {
		if (stubAt[i] < 0)
			continue;
		int neckM = -1, most = -1;
		for (int c = i; c < i + 3; c++) {
			const struct beanSkinVert *r = beanSkinReal(skin, c);
			for (int w = 0; w < 4; w++)
				if (r->weight[w] > most && r->matrix[w] >= 0 && r->matrix[w] < count) {
					most = r->weight[w];
					neckM = r->matrix[w];
				}
		}
		const int backM = neckM >= 0 ? beanParentMatrix(model, neckM) : -1;
		if (backM >= 0 && backM < count && s_cuts.piece(model, neckM) != s_cuts.piece(model, backM))
			return s_cuts.piece(model, neckM);
	}
	return -1;
}

/* The frame a skin's weight from across a cut is held in: the bone at the cut
 * on the triangle's side (the part a limb was cut from, or the limb's own
 * part), the same for every triangle there. Each triangle's own strongest
 * bone held it before, and corners two triangles share came apart: a coat's
 * skirt, one triangle held by the pelvis and the next by the other thigh,
 * opened at the seam, a red slit of cap behind it (2026-11-28). Elsewhere,
 * and on a head's section or skin, the triangle's own (owner). */
static int beanCutFrame(const struct beanSkin *skin, Model *model, int piece, int owner, int matrix, int stub)
{
	if (!s_cuts.from || skin->head || stub)
		return owner;
	const int across = s_cuts.piece(model, matrix);
	int own = -1;
	if (across == piece)
		return owner;
	int from = s_cuts.from(model, across, &own);
	if (from >= 0 && s_cuts.piece(model, from) == piece)
		return from;   /* the limb's weight on the body: held by the part it was cut from */
	from = s_cuts.from(model, piece, &own);
	if (from >= 0 && own >= 0 && s_cuts.piece(model, from) == across)
		return own;    /* the body's weight on the limb: held by the limb's own part */
	return owner;
}

static struct beanCutKept *beanCutBuild(struct beanSkin *skin, Model *model, unsigned body, int cuts,
                                        int anchorIndex, int backIndex, ModelNode *neck)
{
	if (!beanSkinMesh(skin))
		return NULL;
	struct beanCutKept *k = beanCutSlot();
	if (!k)
		return NULL;
	const int count = model->obj->numMatrices;
	GevrStaticMesh *m = malloc(sizeof(*m));
	GevrSkinVertex *v = calloc(skin->nverts, sizeof(*v));
	int *tripiece = malloc((size_t)(skin->nverts / 3 + 1) * sizeof(int) * 2);
	if (!m || !v || !tripiece)
		goto fail;
	int *triother = tripiece + skin->nverts / 3 + 1;
	int owner = anchorIndex;
	/* the body's own head section (struct beanSkin), collapsed to nothing:
	 * once the head is off it goes with the head's piece, so its seam with the
	 * coat is a rim of the cut and the collar is capped there */
	const int *stubAt = beanSkinStubAt(skin);
	const int stubHead = beanStubHeadPiece(skin, model, stubAt);
	for (int i = 0; i < skin->nverts; i++) {
		if (i % 3 == 0 && stubHead >= 0 && stubAt[i] >= 0) {
			tripiece[i / 3] = stubHead;
			triother[i / 3] = -1;
		} else if (i % 3 == 0) {
			/* as the CPU pose: one piece for the whole triangle */
			int matrices[12], pieces[12], scores[12] = {0}, n = 0, best = 0;
			for (int c = i; c < i + 3 && c < skin->nverts; c++) for (int w = 0; w < 4; w++) {
				int matrix = skin->verts[c].matrix[w];
				if (matrix == -2) matrix = anchorIndex;
				if (matrix == -3) matrix = backIndex >= 0 ? backIndex : anchorIndex;
				if (!skin->verts[c].weight[w] || matrix < 0 || matrix >= count) continue;
				int piece = s_cuts.piece(model, matrix), at;
				for (at = 0; at < n && pieces[at] != piece; at++) {}
				if (at == n) { matrices[n] = matrix; pieces[n++] = piece; }
				scores[at] += skin->verts[c].weight[w];
				if (scores[at] > scores[best]) best = at;
			}
			owner = n ? matrices[best] : anchorIndex;
			if (n >= 2) {   /* across a cut: by the side of its plane (beanCutPlaneSide) */
				int other = -1;
				for (int at = 0; at < n; at++)
					if (at != best && (other < 0 || scores[at] > scores[other])) other = at;
				if (beanCutPlaneSide(skin, model, i, anchorIndex, backIndex, neck, pieces[best], pieces[other]) == pieces[other]) {
					best = other;
					owner = matrices[other];
				}
			}
			const int mine = beanCutHead(skin, model, anchorIndex, pieces, n, &best, &owner);
			int second = -1;
			for (int at = 0; at < n; at++)
				if (at != best && (second < 0 || scores[at] > scores[second])) second = at;
			tripiece[i / 3] = mine;
			triother[i / 3] = second >= 0 ? pieces[second] : -1;
		}
		const struct beanSkinVert *src = &skin->verts[i];
		memcpy(v[i].vtx, &skin->vtx[i], sizeof(Vtx));
		v[i].tint = src->tint;
		for (int w = 0; w < 4; w++) {
			int matrix = src->matrix[w], back = matrix == -3;
			if (matrix == -2)
				matrix = anchorIndex;
			if (back)
				matrix = backIndex >= 0 ? backIndex : anchorIndex;
			if (!src->weight[w] || matrix < 0 || matrix >= count)
				continue;
			float p[3], n[3];
			for (int c = 0; c < 3; c++)
				p[c] = src->p[w][c] + (back && neck ? neck->Data->Group.Origin.f[c] : 0);
			memcpy(n, src->n[w], sizeof(n));
			const int frame = beanCutFrame(skin, model, tripiece[i / 3], owner, matrix, stubHead >= 0 && stubAt[i - i % 3] >= 0);
			const int bone = beanCutBone(k, s_cuts.remap(model, frame, matrix, p, n));
			if (bone < 0)
				goto fail;
			memcpy(v[i].p[w], p, sizeof(p));
			memcpy(v[i].n[w], n, sizeof(n));
			v[i].bone[w] = bone;
			v[i].weight[w] = src->weight[w];
		}
	}
	*m = *skin->mesh;
	m->gpu = NULL;
	m->vertices = v;
	m->gpuVertices = NULL;   /* the body's own, shared as the whole skin's */
	m->gpuIndices = NULL;
	m->numGpuVertices = 0;
	beanSkinShare(m);
	k->skin = skin;
	k->body = body;
	k->cuts = cuts;
	k->anchor = anchorIndex;
	k->back = backIndex;
	k->tripiece = tripiece;
	k->triother = triother;
	k->mesh = m;
	return k;
fail:
	free(m);
	free(v);
	free(tripiece);
	memset(k, 0, sizeof(*k));
	return NULL;
}

/* The cut rims for the caps, posed from the palette: only their vertices */
static void beanCutCaps(const struct beanCutKept *k, Model *model, struct beanSkin *skin, const GevrSkinDraw *draw)
{
	if (!s_cuts.cap)
		return;
	const struct beanCapCache *cache = beanCapLoopsFor(skin, k->body, k->cuts, k->tripiece, k->triother);
	if (!cache || !cache->nloops)
		return;
	Vtx *posed = beanFrameAllocate((size_t)skin->nverts * sizeof(Vtx));
	if (!posed)
		return;
	const GevrSkinVertex *verts = k->mesh->vertices;
	for (int l = 0; l < cache->nloops; l++) {
		const struct beanCapLoop *loop = &cache->loops[l];
		for (int e = 0; e < loop->nedges; e++) for (int s = 0; s < 2; s++) {
			const GevrSkinVertex *sv = &verts[cache->edges[loop->first + e][s]];
			float p[3] = {0}, total = 0;
			for (int w = 0; w < 4; w++) {
				if (!sv->weight[w])
					continue;
				const float *r = draw->palette.rows[sv->bone[w]];
				for (int c = 0; c < 3; c++)
					p[c] += sv->weight[w] * (r[c * 4] * sv->p[w][0] + r[c * 4 + 1] * sv->p[w][1] +
					                         r[c * 4 + 2] * sv->p[w][2] + r[c * 4 + 3]);
				total += sv->weight[w];
			}
			for (int c = 0; c < 3; c++)
				posed[cache->edges[loop->first + e][s]].v.ob[c] = posClamp(total > 0 ? p[c] / total : 0);
		}
	}
	beanSkinCaps(model, skin, k->anchor, posed, k->tripiece, k->triother);
}

static Gfx *beanCutGpuDraw(struct beanSkin *skin, Model *model, int cuts, int anchorIndex, int backIndex,
                           ModelNode *neck, const float inverse[9])
{
	const unsigned body = s_cuts.body ? s_cuts.body(model) : 0;
	struct beanCutKept *k = NULL;
	if (!body)
		return NULL;
	for (int i = 0; i < BEAN_CUT_KEPT && !k; i++)
		if (s_cutKept[i].mesh && s_cutKept[i].body == body && s_cutKept[i].skin == skin &&
		    s_cutKept[i].cuts == cuts && s_cutKept[i].anchor == anchorIndex && s_cutKept[i].back == backIndex)
			k = &s_cutKept[i];
	if (!k)
		k = beanCutBuild(skin, model, body, cuts, anchorIndex, backIndex, neck);
	GevrSkinDraw *draw = k ? beanFrameAllocate(sizeof(*draw)) : NULL;
	Gfx *commands = draw ? beanFrameAllocate(3 * sizeof(Gfx)) : NULL;
	if (!commands)
		return NULL;
	k->used = s_frameCount;
	memset(draw, 0, sizeof(*draw));
	draw->mesh = k->mesh;
	draw->authoredColor = 1;
	/* A cut opens the skin, and Bean's clothes have no inside: a coat's skirt
	 * that went with a thigh left its side open, and the ground showed through
	 * the body where the culled inside should be (user, 2026-11-28, Quest). */
	draw->twoSided = 1;
	draw->bindVertices = skin->vtx;
	draw->pose = beanSkinPose;
	float drawn[4][4];   /* as the GPU gets it (beanAnchorAsDrawn) */
	beanAnchorAsDrawn(model->render_pos[anchorIndex].pos.m, drawn);
	const float (*anchor)[4] = drawn;
	for (int b = 0; b < k->nbones; b++) {
		const float (*m)[4] = model->render_pos[k->bones[b]].pos.m;
		float origin[3];
		for (int c = 0; c < 3; c++)
			origin[c] = m[3][c] - anchor[3][c];
		for (int c = 0; c < 3; c++) {
			float *r = &draw->palette.rows[b][c * 4];
			for (int j = 0; j < 3; j++)
				r[j] = inverse[c * 3] * m[j][0] + inverse[c * 3 + 1] * m[j][1] + inverse[c * 3 + 2] * m[j][2];
			r[3] = inverse[c * 3] * origin[0] + inverse[c * 3 + 1] * origin[1] + inverse[c * 3 + 2] * origin[2];
		}
		draw->palette.valid[b / 32] |= 1u << (b % 32);
	}
	/* no wounds, as on the CPU pose: the cut moved the skin under them */
	beanCutCaps(k, model, skin, draw);
	gSPMatrix(commands, (void *)(uintptr_t)(0x03000000u + anchorIndex * sizeof(Mtx)),
	          G_MTX_MODELVIEW | G_MTX_LOAD | G_MTX_NOPUSH);
	commands[1].words.w0 = (uintptr_t)G_GEVR_SKIN << 24;
	commands[1].words.w1 = (uintptr_t)draw;
	gSPBranchList(commands + 2, skin->gdl);
	return commands;
}

/* A player's photos over their Bean head (docs/in-game-launcher.md 6b;
 * gevr_photohead.c gevrPhotoHeadOverlay): the head drawn, then the photo
 * triangles with its matrix loaded again. Its corners as the skin has them in
 * the head's frame (anchor space), where a corner held by the head alone stays;
 * one that also follows the back (the jaw, the chin) is posed as the CPU pose
 * below poses it (beanPhotoCornerAt). */
struct beanPhotoPose {
	struct GevrPhotoHeadPose base;   /* first: the photos' code hands it back */
	const struct beanSkin *skin;
	Model *model;
	int anchorIndex, backIndex;
	ModelNode *neck;
	const float *inverse;            /* the anchor's rotation, inverted */
	const float *origin;             /* the anchor's translation */
};

static void beanPhotoCornerAt(const struct GevrPhotoHeadPose *pose, int c, float out[3])
{
	const struct beanPhotoPose *b = (const struct beanPhotoPose *)pose;
	const struct beanSkinVert *src = &b->skin->verts[c];
	float p[3] = {0}, total = 0;
	for (int w = 0; w < 4; w++) {
		int matrix = src->matrix[w];
		const int back = matrix == -3;
		if (matrix == -2)
			matrix = b->anchorIndex;
		if (back)
			matrix = b->backIndex >= 0 ? b->backIndex : b->anchorIndex;
		if (!src->weight[w] || matrix < 0 || matrix >= b->model->obj->numMatrices)
			continue;
		const float (*m)[4] = b->model->render_pos[matrix].pos.m;
		float local[3];
		for (int k = 0; k < 3; k++)
			local[k] = src->p[w][k] + (back && b->neck ? b->neck->Data->Group.Origin.f[k] : 0);
		for (int k = 0; k < 3; k++)
			p[k] += src->weight[w] * (local[0] * m[0][k] + local[1] * m[1][k] + local[2] * m[2][k] + m[3][k]);
		total += src->weight[w];
	}
	if (total <= 0) {
		memcpy(out, src->p[0], sizeof(float) * 3);
		return;
	}
	for (int k = 0; k < 3; k++)
		p[k] = p[k] / total - b->origin[k];
	applyR(b->inverse, p, out);
}

static Gfx *beanPhotoOver(struct beanSkin *skin, Model *model, int anchorIndex, int backIndex, ModelNode *neck,
                          const float inverse[9], const float origin[3], Gfx *drawn)
{
	if (!drawn || !skin->head || skin->nverts < 3 || !skin->vtx)
		return drawn;
	const int ntris = skin->nverts / 3;
	if (!skin->photoTried) {
		skin->photoTried = 1;
		float (*corner)[3] = malloc((size_t)ntris * 3 * sizeof(*corner));
		unsigned char *moves = malloc((size_t)ntris);
		if (!corner || !moves || !keepAlloc(corner)) {
			free(corner);
			free(moves);
			return drawn;
		}
		if (!keepAlloc(moves)) {
			free(moves);
			return drawn;
		}
		for (int t = 0; t < ntris; t++) {
			moves[t] = 0;
			for (int c = 0; c < 3; c++) {
				const struct beanSkinVert *s = &skin->verts[t * 3 + c];
				int first = -1;
				for (int w = 0; w < 4; w++) {
					if (!s->weight[w])
						continue;
					if (first < 0)
						first = w;
					if (s->matrix[w] != -2)
						moves[t] = 1;   /* the neck's ring, blended to the back */
				}
				memcpy(corner[t * 3 + c], s->p[first < 0 ? 0 : first], sizeof(corner[0]));
			}
		}
		skin->photoCorner = corner;
		skin->photoMoves = moves;
	}
	if (!skin->photoCorner)
		return drawn;
	struct beanPhotoPose pose = {
		{ beanPhotoCornerAt, beanFrameAllocate }, skin, model, anchorIndex, backIndex, neck, inverse, origin,
	};
	void *over = gevrPhotoHeadOverlay(model, skin, (const float (*)[3])skin->photoCorner, skin->vtx, skin->photoMoves, ntris,
	                                  &pose.base);
	Gfx *wrapper = over ? beanFrameAllocate(4 * sizeof(Gfx)) : NULL;
	if (!wrapper)
		return drawn;
	gSPDisplayList(wrapper, drawn);
	gSPMatrix(wrapper + 1, (void *)(uintptr_t)(0x03000000u + anchorIndex * sizeof(Mtx)),
	          G_MTX_MODELVIEW | G_MTX_LOAD | G_MTX_NOPUSH);
	gSPDisplayList(wrapper + 2, over);
	gSPEndDisplayList(wrapper + 3);
	return wrapper;
}

void *gevrBeanRenderGdl(void *node, void *current, Model *model)
{
	struct beanSwap *swap = activeSwap(node);
	struct beanSkin *skin = swap ? swap->skin : NULL;
	if (swap && swap->original && !current)
		return NULL;
	if (gevrBeanIsEnabled() && swap && swap->deferredMatrix && !skin) {
		int matrix = nodeMatrix(node);
		if (matrix >= 0) {
			Gfx *wrapper = beanFrameAllocate(3 * sizeof(Gfx));
			if (wrapper) {
				gSPMatrix(wrapper, (void *)(uintptr_t)(0x03000000u + matrix * sizeof(Mtx)),
				          G_MTX_MODELVIEW | G_MTX_LOAD | G_MTX_NOPUSH);
				gSPDisplayList(wrapper + 1, swap->ours);
				gSPEndDisplayList(wrapper + 2);
				return wrapper;
			}
		}
	}
	if (!gevrBeanIsEnabled() || !skin || !model || !model->render_pos || !model->obj)
		return gevrBeanShownGdl(node, current);
	int count = model->obj->numMatrices;
	int anchorIndex = skin->anchor >= 0 ? skin->anchor : nodeMatrix(node);
	if (anchorIndex < 0 || anchorIndex >= count)
		return current;
	ModelNode *neck = node;
	while (neck && nodeOp(neck) != MODELNODE_OPCODE_GROUP)
		neck = neck->Parent;
	int backIndex = neck ? nodeMatrix(neck->Parent) : -1;
	const int cut = s_cuts.active && s_cuts.active(model);
	const int hideArms = !cut && !skin->head && s_armHider.hides && s_armHider.hides(model);
	/* a cut body's inverse, and its CPU pose's offsets, from the anchor as drawn */
	float drawn[4][4];
	if (cut)
		beanAnchorAsDrawn(model->render_pos[anchorIndex].pos.m, drawn);
	const float (*anchor)[4] = cut ? (const float (*)[4])drawn : model->render_pos[anchorIndex].pos.m;
	float linear[9], inverse[9];
	for (int i = 0; i < 3; i++)
		for (int j = 0; j < 3; j++)
			linear[i * 3 + j] = anchor[j][i];
	if (!beanInverse3(linear, inverse))
		return current;
	Gfx *gpu = cut ? beanCutGpuDraw(skin, model, s_cuts.active(model), anchorIndex, backIndex, neck, inverse)
	              : beanSkinGpuDraw(skin, model, anchorIndex, backIndex, neck, inverse, hideArms);
	if (gpu)
		return cut ? gpu : beanPhotoOver(skin, model, anchorIndex, backIndex, neck, inverse, anchor[3], gpu);
	Vtx *vertices = beanFrameAllocate((size_t)skin->nverts * sizeof(Vtx));
	Gfx *commands = beanFrameAllocate((size_t)(skin->ncommands + 3) * sizeof(Gfx));
	if (!vertices || !commands)
		return current;
	memcpy(vertices, skin->vtx, skin->nverts * sizeof(Vtx));
	int owner = anchorIndex, ownPiece = -1;
	int *tripiece = cut ? beanFrameAllocate((size_t)(skin->nverts / 3 + 1) * sizeof(int) * 2) : NULL;
	int *triother = tripiece ? tripiece + skin->nverts / 3 + 1 : NULL;
	const int *stubAt = cut ? beanSkinStubAt(skin) : NULL;   /* the own head section, as beanCutBuild */
	const int stubHead = cut ? beanStubHeadPiece(skin, model, stubAt) : -1;
	int restore = 0;
	for (int v = 0; v < skin->nverts; v++) {
        if (v % 3 == 0) {
            restore = stubHead >= 0 && stubAt[v] >= 0;
            if (restore && tripiece) {
                tripiece[v / 3] = stubHead;   /* collapsed, with the head: the collar is the rim */
                triother[v / 3] = -1;
            }
        }
        /* Skin vertices are emitted as independent triangle triples. Choose
         * one piece for the whole triangle, then rehome cross-cut weights in
         * the captured pose. Per-vertex choices would leave stretched edges. */
        if (cut && v % 3 == 0 && !restore) {
            int matrices[12], pieces[12], scores[12] = {0}, count = 0, best = 0;
            for (int c = v; c < v + 3 && c < skin->nverts; c++) for (int w = 0; w < 4; w++) {
                int matrix = skin->verts[c].matrix[w];
                if (matrix == -2) matrix = anchorIndex;
                if (matrix == -3) matrix = backIndex >= 0 ? backIndex : anchorIndex;
                if (!skin->verts[c].weight[w] || matrix < 0 || matrix >= model->obj->numMatrices) continue;
                int piece = s_cuts.piece(model, matrix), at;
                for (at = 0; at < count && pieces[at] != piece; at++) {}
                if (at == count) { matrices[count] = matrix; pieces[count++] = piece; }
                scores[at] += skin->verts[c].weight[w];
                if (scores[at] > scores[best]) best = at;
            }
            owner = count ? matrices[best] : anchorIndex;
            if (count >= 2) {   /* across a cut: by the side of its plane (beanCutPlaneSide) */
                int other = -1;
                for (int at = 0; at < count; at++)
                    if (at != best && (other < 0 || scores[at] > scores[other])) other = at;
                if (beanCutPlaneSide(skin, model, v, anchorIndex, backIndex, neck, pieces[best], pieces[other]) == pieces[other]) {
                    best = other;
                    owner = matrices[other];
                }
            }
            const int mine = beanCutHead(skin, model, anchorIndex, pieces, count, &best, &owner);
            ownPiece = mine;
            if (tripiece) {
                int second = -1;
                for (int at = 0; at < count; at++)
                    if (at != best && (second < 0 || scores[at] > scores[second])) second = at;
                tripiece[v / 3] = mine;
                triother[v / 3] = second >= 0 ? pieces[second] : -1;
            }
        }
		const struct beanSkinVert *src = &skin->verts[v];
		float p[3] = {0}, n[3] = {0}, total = 0;
		for (int w = 0; w < 4; w++) {
			int matrix = src->matrix[w];
			int back = matrix == -3;
			if (matrix == -2)
				matrix = anchorIndex;
			if (back)
				matrix = backIndex >= 0 ? backIndex : anchorIndex;
			if (!src->weight[w] || matrix < 0 || matrix >= count)
				continue;
			float weight = src->weight[w];
			float local[3], normalLocal[3];
			for (int k = 0; k < 3; k++)
				local[k] = src->p[w][k] + (back && neck ? neck->Data->Group.Origin.f[k] : 0);
            memcpy(normalLocal, src->n[w], sizeof(normalLocal));
            if (cut) matrix = s_cuts.remap(model, beanCutFrame(skin, model, ownPiece, owner, matrix, restore), matrix, local, normalLocal);
            const float (*m)[4] = model->render_pos[matrix].pos.m;
			for (int k = 0; k < 3; k++) {
				p[k] += weight * (local[0] * m[0][k] + local[1] * m[1][k] + local[2] * m[2][k] + m[3][k]);
				n[k] += weight * (normalLocal[0] * m[0][k] + normalLocal[1] * m[1][k] + normalLocal[2] * m[2][k]);
			}
			total += weight;
		}
		if (total <= 0)
			continue;
		for (int k = 0; k < 3; k++)
			p[k] = p[k] / total - anchor[3][k];
		float local[3], normal[3];
		applyR(inverse, p, local);
		applyR(inverse, n, normal);
		float length = sqrtf(normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);
		for (int k = 0; k < 3; k++) {
			vertices[v].v.ob[k] = posClamp(local[k]);
			vertices[v].n.n[k] = length > 1e-6f ? (s8)(normal[k] * 127.0f / length) : 0;
		}
	}
	if (tripiece)
		beanSkinCaps(model, skin, anchorIndex, vertices, tripiece, triother);
	if (hideArms && s_armHider.collect) {
		u8 isArmMtx[128];
		int mcount = count > (int)sizeof(isArmMtx) ? (int)sizeof(isArmMtx) : count;
		if (s_armHider.collect(model, isArmMtx, mcount) > 0) {
			for (int t = 0; t + 2 < skin->nverts; t += 3) {
				int drop = 0;
				for (int c = 0; c < 3; c++) {
					const struct beanSkinVert *sv = &skin->verts[t + c];
					int armW = 0, bodyW = 0;
					for (int w = 0; w < 4; w++) {
						int mtx = sv->matrix[w];
						if (!sv->weight[w]) continue;
						if (mtx >= 0 && mtx < mcount && isArmMtx[mtx]) armW += sv->weight[w];
						else bodyW += sv->weight[w];
					}
					if (armW > 0 && armW >= bodyW) { drop = 1; break; }
				}
				if (drop) {
					vertices[t + 1].v.ob[0] = vertices[t + 2].v.ob[0] = vertices[t].v.ob[0];
					vertices[t + 1].v.ob[1] = vertices[t + 2].v.ob[1] = vertices[t].v.ob[1];
					vertices[t + 1].v.ob[2] = vertices[t + 2].v.ob[2] = vertices[t].v.ob[2];
				}
			}
		}
	}
	gSPMatrix(commands, (void *)(uintptr_t)(0x03000000u + anchorIndex * sizeof(Mtx)),
	          G_MTX_MODELVIEW | G_MTX_LOAD | G_MTX_NOPUSH);
	memcpy(commands + 1, skin->gdl, skin->ncommands * sizeof(Gfx));
	for (int c = 1; c <= skin->ncommands; c++) {
		if ((commands[c].words.w0 >> 24) == (G_VTX & 255)) {
			uintptr_t offset = commands[c].words.w1 - (uintptr_t)skin->vtx;
			if (offset < (uintptr_t)skin->nverts * sizeof(Vtx))
				commands[c].words.w1 = osVirtualToPhysical((uint8_t *)vertices + offset);
		}
	}
	return cut ? commands : beanPhotoOver(skin, model, anchorIndex, backIndex, neck, inverse, anchor[3], commands);
}

/*
 * A destroyed prop (DAB xblamesh.c xblaMeshBruiseMap 9812, xblaMeshBruiseColours
 * 10712, xblaMeshDeformOffsets 10340). objDeform (propobj.c) gives the instance
 * its own copy of the node's vertices, nine in ten of the upper half's (one in
 * five of the lower's) blackened and all of them pressed down and jittered,
 * and the game's list reads it through segment 4. Bean's list is the model
 * file's, shared and with its own colours, so a destroyed barrel stayed whole
 * and clean (user, 2026-10-14, Dam). Each Bean vertex follows the stock
 * triangle nearest it, by the barycentric weights of its closest point there
 * (Gouraud across that triangle): colour scaled by now/was, moved by the
 * offset. objDeform jitters each stock vertex up to 40 units, seeded by its
 * position, so the stock surface crumples without tearing; three nearest
 * vertices by distance changed sets between neighbouring Bean vertices and
 * tore the mesh into black shards (user, 2026-10-14). The copy draws on the
 * CPU, as DAB's destroyed props do.
 */
struct beanScorch {
	const void *stock;
	int nverts;
	uint16_t (*ref)[3];
	float (*w)[3];
	uint16_t *source;   /* whose triangle each vertex follows (beanScorchSources) */
};

/* The stock lists a Bean list follows: its own, or those beanWreckGuests gave it */
static int beanScorchSources(const struct beanSwap *swap, struct beanWreckSource *own,
                             const struct beanWreckSource **out)
{
	if (swap->nwreckSources > 0) {
		*out = swap->wreckSources;
		return swap->nwreckSources;
	}
	memset(own, 0, sizeof(*own));
	own->node = swap->node;
	*out = own;
	return 1;
}

/* A stock vertex, moved into the drawing list's space */
static void beanScorchCorner(const Vertex *v, const float *shift, float p[3])
{
	p[0] = v->coord.x + shift[0];
	p[1] = v->coord.y + shift[1];
	p[2] = v->coord.z + shift[2];
}

static void beanScorchPosition(const struct beanSwap *swap, int i, float p[3])
{
	if (swap->emittedWorld) {
		const GevrWorldVertex *v = (const GevrWorldVertex *)swap->emittedVtx + i;
		p[0] = v->p[0]; p[1] = v->p[1]; p[2] = v->p[2];
	} else {
		const Vtx *v = (const Vtx *)swap->emittedVtx + i;
		p[0] = v->v.ob[0]; p[1] = v->v.ob[1]; p[2] = v->v.ob[2];
	}
}

/* The node's own triangles, as indices into its vertices (segment 4) */
static int beanScorchTriangles(ModelNode *node, int count, uint16_t (**out)[3])
{
	Vertex *vertices;
	int vcount, type, n = 0, cap = 0;
	Gfx *gdl;
	unsigned slot[16];
	uint16_t (*tris)[3] = NULL;
	dlVerts(node, &vertices, &vcount, &type, &gdl);
	*out = NULL;
	if (!gdl)
		return 0;
	if (((uintptr_t)gdl >> 24) == SPSEGMENT_MODEL_COL1) {
		void *base = nodeOp(node) == MODELNODE_OPCODE_DL ? node->Data->DisplayList.BaseAddr
		                                                       : node->Data->DisplayListCollisions.BaseAddr;
		gdl = (Gfx *)((uint8_t *)base + ((uintptr_t)gdl & 0xffffff));
	}
	for (int k = 0; k < 16; k++)
		slot[k] = 0xffff;
	for (int c = 0; c < 8192; c++) {
		const unsigned w0 = gdl[c].words.w0, op = w0 >> 24;
		const uintptr_t w1 = gdl[c].words.w1;
		unsigned t[4][3];
		int nt = 0;
		if (op == (G_ENDDL & 255))
			break;
		if (op == (G_VTX & 255)) {
			const unsigned first = (w0 >> 16) & 15, nv = (w0 & 0xffff) / sizeof(Vertex);
			const unsigned index = (unsigned)(w1 & 0xffffff) / sizeof(Vertex);
			for (unsigned v = 0; v < nv && first + v < 16; v++)
				slot[first + v] = (w1 >> 24) == SPSEGMENT_MODEL_VTX && index + v < (unsigned)count ? index + v : 0xffff;
		} else if (op == (G_TRI1 & 255)) {
			t[0][0] = (w1 >> 16 & 255) / 10;
			t[0][1] = (w1 >> 8 & 255) / 10;
			t[0][2] = (w1 & 255) / 10;
			nt = 1;
		} else if (op == 0xb1) {
			for (int k = 0; k < 4; k++) {
				const unsigned a = w1 >> (k * 8) & 15, b = w1 >> (k * 8 + 4) & 15, cc = w0 >> (k * 4) & 15;
				if (a || b || cc) {
					t[nt][0] = a;
					t[nt][1] = b;
					t[nt][2] = cc;
					nt++;
				}
			}
		}
		for (int k = 0; k < nt; k++) {
			if (t[k][0] >= 16 || t[k][1] >= 16 || t[k][2] >= 16 || slot[t[k][0]] == 0xffff ||
			    slot[t[k][1]] == 0xffff || slot[t[k][2]] == 0xffff)
				continue;
			if (n == cap) {
				cap = cap ? cap * 2 : 256;
				uint16_t (*grown)[3] = realloc(tris, (size_t)cap * sizeof(*tris));
				if (!grown) {
					free(tris);
					return 0;
				}
				tris = grown;
			}
			for (int v = 0; v < 3; v++)
				tris[n][v] = (uint16_t)slot[t[k][v]];
			n++;
		}
	}
	*out = tris;
	return n;
}

/* The point of triangle abc nearest p, as barycentric weights (Ericson,
 * Real-Time Collision Detection 5.1.5); returns the squared distance. */
static float beanScorchClosest(const float p[3], const float a[3], const float b[3], const float c[3], float w[3])
{
	float ab[3], ac[3], ap[3], bp[3], cp[3];
	for (int k = 0; k < 3; k++) {
		ab[k] = b[k] - a[k];
		ac[k] = c[k] - a[k];
		ap[k] = p[k] - a[k];
		bp[k] = p[k] - b[k];
		cp[k] = p[k] - c[k];
	}
#define DOT3(x, y) ((x)[0] * (y)[0] + (x)[1] * (y)[1] + (x)[2] * (y)[2])
	const float d1 = DOT3(ab, ap), d2 = DOT3(ac, ap), d3 = DOT3(ab, bp), d4 = DOT3(ac, bp);
	const float d5 = DOT3(ab, cp), d6 = DOT3(ac, cp);
	const float va = d3 * d6 - d5 * d4, vb = d5 * d2 - d1 * d6, vc = d1 * d4 - d3 * d2;
#undef DOT3
	if (d1 <= 0 && d2 <= 0) {
		w[0] = 1; w[1] = 0; w[2] = 0;
	} else if (d3 >= 0 && d4 <= d3) {
		w[0] = 0; w[1] = 1; w[2] = 0;
	} else if (vc <= 0 && d1 >= 0 && d3 <= 0) {
		const float v = d1 / (d1 - d3);
		w[0] = 1 - v; w[1] = v; w[2] = 0;
	} else if (d6 >= 0 && d5 <= d6) {
		w[0] = 0; w[1] = 0; w[2] = 1;
	} else if (vb <= 0 && d2 >= 0 && d6 <= 0) {
		const float v = d2 / (d2 - d6);
		w[0] = 1 - v; w[1] = 0; w[2] = v;
	} else if (va <= 0 && (d4 - d3) >= 0 && (d5 - d6) >= 0) {
		const float v = (d4 - d3) / ((d4 - d3) + (d5 - d6));
		w[0] = 0; w[1] = 1 - v; w[2] = v;
	} else {
		const float denom = 1.0f / (va + vb + vc);
		w[1] = vb * denom;
		w[2] = vc * denom;
		w[0] = 1 - w[1] - w[2];
	}
	float d = 0;
	for (int k = 0; k < 3; k++) {
		const float q = w[0] * a[k] + w[1] * b[k] + w[2] * c[k] - p[k];
		d += q * q;
	}
	return d;
}

static struct beanScorch *beanScorchMap(struct beanSwap *swap, const Vertex *stock, int count)
{
	struct beanScorch *sc = swap->scorch;
	struct beanWreckSource one;
	const struct beanWreckSource *sources;
	const int nsources = beanScorchSources(swap, &one, &sources);
	const void *key = nsources > 1 ? (const void *)sources : (const void *)stock;
	if (sc && sc->stock == key && sc->nverts == swap->emittedVerts)
		return sc;
	if (!sc) {
		sc = calloc(1, sizeof(*sc));
		if (!sc || !keepAlloc(sc)) { free(sc); return NULL; }
		swap->scorch = sc;
	}
	int n = swap->emittedVerts;
	/* every list's triangles (beanWreckGuests): each Bean vertex follows the
	 * nearest of all of them, the crumpled one's where two lie together */
	uint16_t (*tris[64])[3];
	Vertex *from[64];
	int ntris[64], total = 0;
	for (int l = 0; l < nsources && l < 64; l++) {
		int vc, type;
		Gfx *list;
		dlVerts(sources[l].node, &from[l], &vc, &type, &list);
		tris[l] = NULL;
		ntris[l] = from[l] ? beanScorchTriangles(sources[l].node, vc, &tris[l]) : 0;
		total += ntris[l];
	}
	uint16_t (*ref)[3] = malloc((size_t)n * sizeof(*ref));
	float (*w)[3] = malloc((size_t)n * sizeof(*w));
	uint16_t *source = calloc((size_t)n, sizeof(*source));
	if (!ref || !w || !source || (total <= 0 && (!stock || nsources > 1)) ||
	    !keepAlloc(ref) || !keepAlloc(w) || !keepAlloc(source)) {
		free(ref); free(w); free(source);
		for (int l = 0; l < nsources && l < 64; l++)
			free(tris[l]);
		sc->stock = NULL;
		return NULL;
	}
	ModelNode *crumpled = swap->wreckGuest ? swap->wreckGuest->node : NULL;
	for (int i = 0; i < n && total > 0; i++) {
		float p[3], best = 1e30f, bw[3] = {1, 0, 0};
		int bt = 0, bl = 0;
		beanScorchPosition(swap, i, p);
		for (int l = 0; l < nsources && l < 64; l++)
			for (int t = 0; t < ntris[l]; t++) {
				float a[3], b[3], c[3], wt[3];
				beanScorchCorner(&from[l][tris[l][t][0]], sources[l].shift, a);
				beanScorchCorner(&from[l][tris[l][t][1]], sources[l].shift, b);
				beanScorchCorner(&from[l][tris[l][t][2]], sources[l].shift, c);
				const float d = beanScorchClosest(p, a, b, c, wt);
				if (d < best || (sources[l].node == crumpled && d <= best + 1.0f)) {
					best = d;
					bt = t;
					bl = l;
					memcpy(bw, wt, sizeof(bw));
				}
			}
		for (int k = 0; k < 3; k++) {
			ref[i][k] = tris[bl][bt][k];
			w[i][k] = bw[k];
		}
		source[i] = (uint16_t)bl;
	}
	for (int l = 0; l < nsources && l < 64; l++)
		free(tris[l]);
	/* no triangles to follow (a list this walk cannot read): the three nearest vertices */
	for (int i = 0; i < n && total <= 0 && stock; i++) {
		float p[3], best[3] = {1e30f, 1e30f, 1e30f};
		int bi[3] = {0, 0, 0};
		beanScorchPosition(swap, i, p);
		for (int s = 0; s < count && s < 65536; s++) {
			float dx = p[0] - stock[s].coord.x, dy = p[1] - stock[s].coord.y, dz = p[2] - stock[s].coord.z;
			float d = dx * dx + dy * dy + dz * dz;
			for (int k = 0; k < 3; k++) {
				if (d < best[k]) {
					for (int m = 2; m > k; m--) { best[m] = best[m - 1]; bi[m] = bi[m - 1]; }
					best[k] = d; bi[k] = s;
					break;
				}
			}
		}
		float total = 0;
		for (int k = 0; k < 3; k++) {
			w[i][k] = best[k] < 1e29f ? 1.0f / (best[k] + 1.0f) : 0.0f;
			ref[i][k] = (uint16_t)bi[k];
			total += w[i][k];
		}
		for (int k = 0; k < 3; k++)
			w[i][k] = total > 0 ? w[i][k] / total : (k == 0);
	}
	sc->stock = key;
	sc->nverts = n;
	sc->ref = ref;
	sc->w = w;
	sc->source = source;
	return sc;
}

s32 vtxstoreIsWreckCopy(const void *vertices);

/* A collision list's stock vertices, the ones drawn now (objDeform's copy
 * once destroyed) and their count; 0 for any other node */
static int beanWreckList(ModelNode *node, Model *model, const Vertex **was, const Vertex **now)
{
	if (!node || !node->Data || nodeOp(node) != MODELNODE_OPCODE_DLCOLLISION || !model)
		return 0;
	*was = node->Data->DisplayListCollisions.Vertices;
	*now = modelGetNodeRwData(model, node)->DisplayListCollisions.Vertices;
	return *was && *now ? node->Data->DisplayListCollisions.numVertices : 0;
}

int gevrBeanWreck(void *node, struct Model *model)
{
	struct beanSwap *swap = activeSwap(node);
	const Vertex *was, *now;
	int wreck = 0;
	if (!gevrBeanIsEnabled() || !swap)
		return 0;
	if (nodeOp(node) == MODELNODE_OPCODE_DLCOLLISION && model &&
	    vtxstoreIsWreckCopy(modelGetNodeRwData(model, node)->DisplayListCollisions.Vertices))
		wreck |= 1;
	if (swap->wreckGuest && beanWreckList(swap->wreckGuest->node, model, &was, &now) > 0 &&
	    vtxstoreIsWreckCopy(now))
		wreck |= 2;
	return wreck;
}

/* A destroyed prop's list that Bean draws clean: one whose vertices follow no
 * crumpled list (neither its own wreck nor a guest's). The cartridge draws a
 * destroyed prop's lists but the crumpled one as nothing - Bunker II's ceiling
 * guns leave only debris and the CCTV its bracket - while Bean's stood whole
 * and darkened (2026-10-30, a tester and the user's screenshots). */
static ModelNode *firstCollisionList(ModelFileHeader *header);
int gevrBeanWreckHides(void *node, struct Model *model)
{
	struct beanSwap *swap = activeSwap(node);
	if (!gevrBeanIsEnabled() || !swap || swap->skin || !model || !model->obj || gevrBeanWreck(node, model))
		return 0;
	ModelNode *first = firstCollisionList(model->obj);
	return first && first != node && first->Data &&
	       vtxstoreIsWreckCopy(modelGetNodeRwData(model, first)->DisplayListCollisions.Vertices);
}

void *gevrBeanScorchedGdl(void *node, struct Model *model)
{
	struct beanSwap *swap = activeSwap(node);
	if (!gevrBeanIsEnabled() || !swap || swap->skin || !swap->emitted || swap->deferredMatrix ||
	    swap->emittedVerts <= 0)
		return NULL;
	/* each list followed, as it was and as it is drawn: objDeform's copy once
	 * destroyed, else its stock vertices (nothing moved) */
	struct beanWreckSource one;
	const struct beanWreckSource *sources;
	const int nsources = beanScorchSources(swap, &one, &sources);
	const Vertex *was[64], *now[64];
	int wrecked = 0;
	for (int l = 0; l < nsources && l < 64; l++) {
		was[l] = now[l] = NULL;
		if (beanWreckList(sources[l].node, model, &was[l], &now[l]) <= 0 || !vtxstoreIsWreckCopy(now[l])) {
			int vc, type;
			Gfx *list;
			Vertex *stock;
			dlVerts(sources[l].node, &stock, &vc, &type, &list);
			was[l] = now[l] = stock;
		}
		wrecked |= was[l] != now[l];
	}
	if (!wrecked)
		return NULL;
	const Vertex *own = NULL;
	int count = 0;
	if (nodeOp(node) == MODELNODE_OPCODE_DLCOLLISION && node && ((ModelNode *)node)->Data) {
		own = ((ModelNode *)node)->Data->DisplayListCollisions.Vertices;
		count = ((ModelNode *)node)->Data->DisplayListCollisions.numVertices;
	}
	struct beanScorch *sc = beanScorchMap(swap, own, count);
	if (!sc)
		return NULL;
	const int n = swap->emittedVerts;
	const size_t vsize = swap->emittedWorld ? sizeof(GevrWorldVertex) : sizeof(Vtx);
	uint8_t *vertices = beanFrameAllocate((size_t)n * vsize);
	Gfx *commands = beanFrameAllocate((size_t)(swap->emittedCommands + 3) * sizeof(Gfx));
	if (!vertices || !commands)
		return NULL;
	memcpy(vertices, swap->emittedVtx, (size_t)n * vsize);
	for (int i = 0; i < n; i++) {
		float colour[3] = {0, 0, 0}, offset[3] = {0, 0, 0};
		const int l = sc->source[i];
		for (int k = 0; k < 3; k++) {
			const Vertex *a = &was[l][sc->ref[i][k]], *b = &now[l][sc->ref[i][k]];
			const float wk = sc->w[i][k];
			const u8 wa[3] = {a->r, a->g, a->b}, nb[3] = {b->r, b->g, b->b};
			for (int c = 0; c < 3; c++)
				colour[c] += wk * (wa[c] ? fminf((float)nb[c] / (float)wa[c], 1.0f) : 1.0f);
			offset[0] += wk * (float)(b->coord.x - a->coord.x);
			offset[1] += wk * (float)(b->coord.y - a->coord.y);
			offset[2] += wk * (float)(b->coord.z - a->coord.z);
		}
		if (swap->emittedWorld) {
			GevrWorldVertex *v = (GevrWorldVertex *)vertices + i;
			for (int c = 0; c < 3; c++) {
				v->rgba[c] = (u8)(v->rgba[c] * colour[c] + 0.5f);
				v->p[c] += offset[c];
			}
		} else {
			Vtx *v = (Vtx *)vertices + i;
			for (int c = 0; c < 3; c++) {
				v->v.cn[c] = (u8)(v->v.cn[c] * colour[c] + 0.5f);
				v->v.ob[c] = posClamp((float)v->v.ob[c] + offset[c]);
			}
		}
	}
	/* What the cartridge draws of a wreck is its crumpled list alone: the
	 * destroyed mode (model.c, PropType 9 with the destroyed level's alpha)
	 * cuts every pixel whose shade alpha the fog has taken, and only
	 * objDeform's copy carries alpha of its own. A CCTV's head and lens went
	 * with the shot and its blackened mount stayed; Bean drew the whole
	 * camera black (v0.5.14-test.17 tester, Surface 2). Each emitted triangle
	 * has its own three vertices: one with a corner on a list the game did not
	 * crumple is folded to a point. Kept with two corners on the mount, a
	 * slab of the camera's casing stood off the wreck (test.17 tester's
	 * screenshot). A prop of one list is all crumpled. */
	if (nsources > 1) {
		for (int t = 0; t + 2 < n; t += 3) {
			int kept = 0;
			for (int k = 0; k < 3; k++)
				kept += was[sc->source[t + k]] != now[sc->source[t + k]];
			if (kept == 3)
				continue;
			if (swap->emittedWorld) {
				GevrWorldVertex *v = (GevrWorldVertex *)vertices + t;
				memcpy(v[1].p, v[0].p, sizeof(v[0].p));
				memcpy(v[2].p, v[0].p, sizeof(v[0].p));
			} else {
				Vtx *v = (Vtx *)vertices + t;
				memcpy(v[1].v.ob, v[0].v.ob, sizeof(v[0].v.ob));
				memcpy(v[2].v.ob, v[0].v.ob, sizeof(v[0].v.ob));
			}
		}
	}
	/* the list again, its vertex loads pointed at the copy and without the
	 * G_GEVR_MESH header that would draw the shared buffers */
	Gfx *list = commands + 3;
	int matrix = nodeMatrix(node);
	Gfx *head = commands;
	memcpy(list, swap->emitted, (size_t)swap->emittedCommands * sizeof(Gfx));
	const uintptr_t base = (uintptr_t)swap->emittedVtx, end = base + (uintptr_t)n * vsize;
	for (int c = 0; c < swap->emittedCommands; c++) {
		const unsigned op = (unsigned)(list[c].words.w0 >> 24) & 255;
		if (op == (G_VTX & 255) || op == G_GEVR_WORLD_VTX) {
			const uintptr_t at = (uintptr_t)list[c].words.w1;
			if (at >= base && at < end)
				list[c].words.w1 = (uintptr_t)(vertices + (at - base));
		}
	}
	if (matrix < 0)
		return list;
	gSPMatrix(head, (void *)(uintptr_t)(0x03000000u + matrix * sizeof(Mtx)),
	          G_MTX_MODELVIEW | G_MTX_LOAD | G_MTX_NOPUSH);
	gSPDisplayList(head + 1, list);
	gSPEndDisplayList(head + 2);
	return head;
}
