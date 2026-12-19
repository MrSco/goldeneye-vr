#include "../src/gevr_bean.c"
#include "../src/gevr_beanmag.c"
#include "../src/gevr_static_mesh_build.inc.h"
int gevrRomIsVariant(void) { return 0; } /* GoldenEye: no hack campaign */
int gevrRomCampaign(void) { return GEVR_CAMPAIGN_GE; }
const struct gevrRomLayout *gevrRomPackLayout(void) { return 0; }   /* no "rom" mod pack */
f32 D_80032310[2] = {65536.0f, 65536.0f}; /* matrixmath.c: the fixed-point scale (gevrBeanAnchorAsDrawn) */
#include "../src/gevr_mirror.c"
#include "../src/gevr_remote_arms_cut.h"
#include <assert.h>
#undef assert
#define assert(test)                                                                                         \
	do {                                                                                                     \
		if (!(test)) {                                                                                       \
			fprintf(stderr, "mapping assertion: %s at %d\n", #test, __LINE__);                               \
			exit(2);                                                                                         \
		}                                                                                                    \
	} while (0)

void gfx_static_mesh_release(GevrStaticMesh *mesh) { (void)mesh; }
int VrBeanModels = 1;
int VrGexGuns;
/* model.c, for gevr_bean_wounds.inc.h: no bruises in this fixture */
union ModelRwData *modelGetNodeRwData(Model *model, ModelNode *node) { (void)model; (void)node; return NULL; }
s32 modelFindNodeMtxIndex(ModelNode *node, s32 arg1) { (void)node; (void)arg1; return -1; }
s32 vtxstoreIsWreckCopy(const void *vertices) { (void)vertices; return 0; }
/* line_tri_intersect.c, for gevrBeanHitNode(): no shots in this fixture */
bool intersectRayTriangle(Vertex *a, Vertex *b, Vertex *c, coord3d *offset, coord3d *start, coord3d *end,
                          coord3d *dir, HitThing *hit)
{
    (void)a; (void)b; (void)c; (void)offset; (void)start; (void)end; (void)dir; (void)hit;
    return 0;
}
uintptr_t osVirtualToPhysical(void *p)
{
	return (uintptr_t)p;
}
void videoFreeCachedTexture(const void *p)
{
	(void)p;
}
void gevrBeanFontReset(void) {}
void gevrBeanWorldReset(void)
{
}
void *gevrBeanWorldRoom(void *g, int r, int *replaced)
{
	(void)r;
	*replaced = 0;
	return g;
}
int gevrBeanWorldAuthoredView(void) { return 0; }
int gevrHatOwnsNode(const void *node) { (void)node; return 0; } /* Oddjob's hat (PR #196): off */
/* a player's photos over a Bean head (gevr_photohead.c): none here */
void *gevrPhotoHeadOverlay(void *model, const void *key, const float (*corner)[3], const void *like, const unsigned char *moves,
                           int ntris, const struct GevrPhotoHeadPose *pose)
{ (void)model; (void)key; (void)corner; (void)like; (void)moves; (void)ntris; (void)pose; return 0; }
void gevrPhotoHeadForget(const void *key) { (void)key; }
/* gevr_bean_world.c: no level in this fixture */
int gevrBeanWorldRoomHidden(int room) { (void)room; return 0; }
int gevrBeanWorldHidesProp(const float pos[3], const unsigned char *rooms, int nrooms, int camRoom) { (void)pos; (void)rooms; (void)nrooms; (void)camRoom; return 0; }
int gevrBeanWorldRoomWantsWater(int room) { (void)room; return 0; }
float gevrBeanWorldReach(void) { return 0.0f; }
int gevrBeanRoomFog(float line[2], uint8_t rgb[3]) { (void)line; (void)rgb; return 0; }
float bgGetLevelVisibilityScale(void) { return 1.0f; }
void *gevrBeanWorldSky(void *g, int *drew)
{
	*drew = 0;
	return g;
}
Vtx *dynAllocateVertices(s32 count)
{
	return calloc(count, sizeof(Vtx));
}
void *dynAllocate(s32 size)
{
	return calloc(1, size);
}
extern void *beanNativeModel(const char *, const char *, int, int, int, ModelFileHeader *);

/* A node's rest: the group origins above it, as applyMesh adds them up. */
static void restOf(const ModelNode *n, float o[3])
{
	o[0] = o[1] = o[2] = 0;
	for (; n; n = n->Parent) {
		const coord3d *c = !n->Data                                   ? NULL
		                   : nodeOp(n) == MODELNODE_OPCODE_GROUP       ? &n->Data->Group.Origin
		                   : nodeOp(n) == MODELNODE_OPCODE_GROUPSIMPLE ? &n->Data->GroupSimple.Origin
		                                                               : NULL;
		for (int k = 0; c && k < 3; k++)
			o[k] += c->f[k];
	}
}

/* The vertices a registered list draws, in the model's rest space. */
static int swapVerts(const struct beanSwap *s, float (**out)[3])
{
	const Gfx *body = (const Gfx *)(uintptr_t)((const Gfx *)s->ours)[1].words.w1;
	if ((body[0].words.w0 >> 24) == G_GEVR_MESH) body = (void *)body[1].words.w1;
	float rest[3];
	int n = 0;
	restOf(s->node, rest);
	*out = NULL;
	for (int c = 0; (body[c].words.w0 >> 24) != (G_ENDDL & 255); c++) {
        unsigned op=body[c].words.w0>>24;
        if (op!=(G_VTX&255) && op!=G_GEVR_WORLD_VTX) continue;
		const Vtx *v = (const Vtx *)(uintptr_t)body[c].words.w1;
		int count = (int)((body[c].words.w0 & 0xffff) / (op==G_GEVR_WORLD_VTX ? sizeof(GevrWorldVertex) : sizeof(Vtx)));
		*out = realloc(*out, (size_t)(n + count) * sizeof(**out));
		assert(*out);
		for (int j = 0; j < count; j++, n++)
			for (int k = 0; k < 3; k++)
				(*out)[n][k] = (op==G_GEVR_WORLD_VTX ? ((const GevrWorldVertex *)v)[j].p[k] : v[j].v.ob[k]) + rest[k];
	}
	return n;
}

/* A gun's untoggled native lists, which Bean's gun stands in for, and whether
 * any of them could carry it (on the root matrix, off the joints). */
static void nativeGun(ModelFileHeader *h, ModelNode *n, float (**out)[3], int *count, int *candidates,
                      int *handLists)
{
	for (; n; n = n->Next) {
		int op = nodeOp(n);
		if ((op == MODELNODE_OPCODE_DL || op == MODELNODE_OPCODE_DLCOLLISION) && n->Data) {
			int joint = 0, simple = 0, owner = 1;
			for (const ModelNode *up = n->Parent; up; up = up->Parent) {
				int upOp = nodeOp(up);
				simple |= upOp == MODELNODE_OPCODE_GROUPSIMPLE;
				if (owner && upOp == MODELNODE_OPCODE_GROUP && up->Data)
					joint = up->Data->Group.JointID != 0;
				owner &= upOp != MODELNODE_OPCODE_GROUP && upOp != MODELNODE_OPCODE_HEADER &&
				         upOp != MODELNODE_OPCODE_GROUPSIMPLE;
			}
			*handLists += !joint && !simple && gunHandNode(h, n);
			if (!joint && !simple && !listToggled(h, n)) {
				Vertex *v;
				int vc, type;
				Gfx *primary;
				float rest[3];
				dlVerts(n, &v, &vc, &type, &primary);
				restOf(n, rest);
				*candidates += nodeMatrix(n) == nodeMatrix(h->RootNode);
				*out = realloc(*out, (size_t)(*count + vc) * sizeof(**out));
				assert(*out);
				for (int j = 0; j < vc; j++, (*count)++)
					for (int k = 0; k < 3; k++)
						(*out)[*count][k] = v[j].coord.AsArray[k] + rest[k];
			}
		}
		ModelNode *child = n->Child;
		if (!child && op == MODELNODE_OPCODE_HEADER && n->Data)
			child = n->Data->Header.FirstGroupNode;
		if (!child && op == MODELNODE_OPCODE_GROUP && n->Data)
			child = n->Data->Group.ChildGroupNode;
		nativeGun(h, child, out, count, candidates, handLists);
	}
}

/* GoldenEye's hand lists still drawn as they are (no replacement registered) */
static int nativeHandLists(ModelFileHeader *h, ModelNode *n)
{
	int count = 0;
	for (; n; n = n->Next) {
		int op = nodeOp(n);
		if ((op == MODELNODE_OPCODE_DL || op == MODELNODE_OPCODE_DLCOLLISION) && n->Data && gunHandNode(h, n) &&
		    !swapOf(n)) {
			Vertex *v;
			int vc, type;
			Gfx *primary;
			dlVerts(n, &v, &vc, &type, &primary);
			count += vc > 0;
		}
		ModelNode *child = n->Child;
		if (!child && op == MODELNODE_OPCODE_HEADER && n->Data)
			child = n->Data->Header.FirstGroupNode;
		if (!child && op == MODELNODE_OPCODE_GROUP && n->Data)
			child = n->Data->Group.ChildGroupNode;
		count += nativeHandLists(h, child);
	}
	return count;
}

static double signedVolume(float (*p)[3], int n)
{
	double o[3] = {0}, v = 0;
	for (int i = 0; i < n; i++)
		for (int k = 0; k < 3; k++)
			o[k] += p[i][k] / n;
	for (int i = 0; i + 2 < n; i += 3) {
		double a[3], b[3], c[3];
		for (int k = 0; k < 3; k++) {
			a[k] = p[i][k] - o[k];
			b[k] = p[i + 1][k] - o[k];
			c[k] = p[i + 2][k] - o[k];
		}
		v += a[0] * (b[1] * c[2] - b[2] * c[1]) - a[1] * (b[0] * c[2] - b[2] * c[0]) + a[2] * (b[0] * c[1] - b[1] * c[0]);
	}
	return v / 6;
}

/* Every near list of GoldenEye's model, in its rest space: the box a fitted
 * prop's Bean mesh is to fill. */
static void nativeBox(const ModelNode *n, float lo[3], float hi[3])
{
	for (; n; n = n->Next) {
		int op = nodeOp(n), far = 0;
		for (const ModelNode *up = n->Parent; up; up = up->Parent)
			far |= nodeOp(up) == MODELNODE_OPCODE_LOD && up->Data && up->Data->LOD.MinDistance > 0;
		if ((op == MODELNODE_OPCODE_DL || op == MODELNODE_OPCODE_DLCOLLISION) && n->Data && !far) {
			Vertex *v;
			int vc, type;
			Gfx *primary;
			float rest[3];
			dlVerts((ModelNode *)n, &v, &vc, &type, &primary);
			restOf(n, rest);
			for (int j = 0; v && j < vc; j++)
				for (int k = 0; k < 3; k++) {
					float c = v[j].coord.AsArray[k] + rest[k];
					lo[k] = c < lo[k] ? c : lo[k];
					hi[k] = c > hi[k] ? c : hi[k];
				}
		}
		const ModelNode *child = n->Child;
		if (!child && op == MODELNODE_OPCODE_HEADER && n->Data)
			child = n->Data->Header.FirstGroupNode;
		if (!child && op == MODELNODE_OPCODE_GROUP && n->Data)
			child = n->Data->Group.ChildGroupNode;
		nativeBox(child, lo, hi);
	}
}

/* GoldenEye's lists of a model still drawn as they are: no list of the
 * release's took their place and none was blanked */
static int nativeKept(const ModelNode *n, int *joint, int *simple)
{
	int count = 0;
	for (; n; n = n->Next) {
		int op = nodeOp(n);
		if ((op == MODELNODE_OPCODE_DL || op == MODELNODE_OPCODE_DLCOLLISION) && n->Data && !swapOf((void *)n)) {
			Vertex *v;
			int vc, type, j = 0, sm = 0;
			Gfx *primary;
			dlVerts((ModelNode *)n, &v, &vc, &type, &primary);
			for (const ModelNode *up = n->Parent; up; up = up->Parent) {
				sm |= nodeOp(up) == MODELNODE_OPCODE_GROUPSIMPLE;
				j |= nodeOp(up) == MODELNODE_OPCODE_GROUP && up->Data && up->Data->Group.JointID;
			}
			if (v && vc > 0) {
				count++;
				*joint += j;
				*simple += sm;
			}
		}
		const ModelNode *child = n->Child;
		if (!child && op == MODELNODE_OPCODE_HEADER && n->Data)
			child = n->Data->Header.FirstGroupNode;
		if (!child && op == MODELNODE_OPCODE_GROUP && n->Data)
			child = n->Data->Group.ChildGroupNode;
		count += nativeKept(child, joint, simple);
	}
	return count;
}

/* A fitted prop stands where GoldenEye's model does: the fit is in its first
 * list's matrix space (gevr_bean_fits.h), wherever the body is laid. The
 * Streets jeep's first list is a wheel: laid on the body's root list as if
 * that were the fit's frame, the HD jeep stood 512 up and 1100 off, over
 * GoldenEye's wheels (2026-11-05). */
static void checkPropPlace(ModelFileHeader *h, int kind, const struct beanFit *fit, const char *name)
{
	float blo[3] = {1e30f, 1e30f, 1e30f}, bhi[3] = {-1e30f, -1e30f, -1e30f};
	float nlo[3] = {1e30f, 1e30f, 1e30f}, nhi[3] = {-1e30f, -1e30f, -1e30f};
	float off = 0, size = 0;
	int nb = 0;
	if (!fit || kind != BEAN_PROP)
		return;
	for (int i = 0; i < s_nswap; i++) {
		float (*v)[3];
		int n;
		if (s_swap[i].ours == s_blank)
			continue;
		n = swapVerts(&s_swap[i], &v);
		for (int j = 0; j < n; j++)
			for (int k = 0; k < 3; k++) {
				blo[k] = v[j][k] < blo[k] ? v[j][k] : blo[k];
				bhi[k] = v[j][k] > bhi[k] ? v[j][k] : bhi[k];
			}
		nb += n;
		free(v);
	}
	nativeBox(h->RootNode, nlo, nhi);
	if (!nb || nlo[0] > nhi[0])
		return;
	for (int k = 0; k < 3; k++) {
		float d = (blo[k] + bhi[k] - nlo[k] - nhi[k]) * 0.5f, e = nhi[k] - nlo[k];
		off += d * d;
		size = e > size ? e : size;
	}
	off = sqrtf(off);
	printf("PROPPLACE %s off %.0f size %.0f\n", name, off, size);
	{
		int joint = 0, simple = 0, kept = nativeKept(h->RootNode, &joint, &simple);
		if (kept)
			printf("PROPKEPT %s %d native lists (%d under joints, %d held)\n", name, kept, joint, simple);
	}
}

/* Rigid replacements against the cartridge: Bean's first-person gun is
 * GoldenEye's model at 4.7 times in GoldenEye's frame (DAB gebean.c:775), it
 * hangs on an untoggled list (gebean.c:12966), the glove goes with GoldenEye's
 * hand, and no fit turns a model inside out (gebean.c:8304). */
static void checkRigid(ModelFileHeader *h, const struct gevrBeanMesh *mesh, int kind, const struct beanFit *fit,
                       const char *name)
{
	if (!fit || (kind != BEAN_GUN && kind != BEAN_PROP) || mesh->triggerCuffs ||
	    !strcmp(fit->source, "prop/helicopter"))
		return;
	float (*bean)[3] = NULL, (*native)[3] = NULL;
	int nb = 0, nn = 0, candidates = 0, handLists = 0, lists = 0, handBlanks = 0, glove = 0, wanted = 0;
	ModelNode *anchor = NULL, *hand = NULL;
	for (int t = 0; t < mesh->ntris; t++)
		glove |= kind == BEAN_GUN && triWanted(mesh, &mesh->tris[t], kind, 0) && gunGloveTri(mesh, &mesh->tris[t]);
	if (kind == BEAN_GUN)
		nativeGun(h, h->RootNode, &native, &nn, &candidates, &handLists);
	for (int i = 0; i < s_nswap; i++) {
		handBlanks += kind == BEAN_GUN && s_swap[i].ours == s_blank && gunHandNode(h, s_swap[i].node);
		if (s_swap[i].ours == s_blank)
			continue;
		/* the HD flash cards on GoldenEye's flash (gunFlashCards()): not the gun */
		if (kind == BEAN_GUN && gunFlashNode(h, s_swap[i].node))
			continue;
		/* The gun's own list is registered first, then its moving parts, each
		 * on its own matrix's untoggled list, then the glove's. */
		if (kind == BEAN_GUN && !lists++) {
			anchor = s_swap[i].node;
		} else if (kind == BEAN_GUN && gunHandNode(h, s_swap[i].node)) {
			assert(!hand);
			hand = s_swap[i].node;
			int triangles = 0;
			for (int t = 0; t < mesh->ntris; t++)
				triangles += triWanted(mesh, &mesh->tris[t], kind, 0) && gunGloveTri(mesh, &mesh->tris[t]);
			assert(s_swap[i].emittedVerts == triangles * 3);
		} else if (kind == BEAN_GUN) {
			assert(!hand && !listToggled(h, s_swap[i].node) && nodeMatrix(s_swap[i].node) != nodeMatrix(anchor));
		}
		float (*v)[3];
		int n = swapVerts(&s_swap[i], &v);
		bean = realloc(bean, (size_t)(nb + n) * sizeof(*bean));
		assert(bean);
		memcpy(bean + nb, v, (size_t)n * sizeof(*v));
		nb += n;
		free(v);
	}
	assert(nb > 0 && nb % 3 == 0);
	if (kind == BEAN_GUN) {
		assert(anchor && (!listToggled(h, anchor) || !candidates));
		/* Bean's glove takes GoldenEye's hand; without one the hand stays. */
		if (glove && handLists)
			assert(hand && gunHandNode(h, hand));
		else
			assert(!hand && !handBlanks);
		/* Bean's glove brings its own index finger: none of GoldenEye's hand
		 * stays, its trigger finger on a joint of its own included */
		if (glove && handLists)
			assert(!nativeHandLists(h, h->RootNode));
	}

	/* Same orientation as the release: a mirrored fit winds the other way. */
	float (*source)[3] = malloc((size_t)mesh->ntris * 3 * sizeof(*source));
	assert(source);
	for (int t = 0; t < mesh->ntris; t++) {
		const struct gevrBeanTri *tri = &mesh->tris[t];
		if (!triWanted(mesh, tri, kind, 0) || (kind == BEAN_GUN && gunGloveTri(mesh, tri) && !hand))
			continue;
		memcpy(source[wanted * 3], tri->p, 9 * sizeof(float));
		wanted++;
	}
	double expected = signedVolume(source, wanted * 3) * fit->scale * fit->scale * fit->scale;
	double drawn = signedVolume(bean, nb);
	if (wanted * 3 == nb && fabs(expected) > 1000.0)
		assert(drawn / expected > 0.5 && drawn / expected < 2.0);

	double top = -1, nearest = 0;
	if (kind == BEAN_GUN) {
		/* SKEL_TOP binds at 4.7 times GoldenEye's root group (DAB gebean.c:787). */
		for (int b = 0; b < mesh->nbones; b++)
			if (!strcmp(mesh->boneName[b], "SKEL_TOP")) {
				float at[3], root[3];
				fitPoint(fit, mesh->boneBind[b], at);
				restOf(h->RootNode, root);
				top = sqrtf((at[0] - root[0]) * (at[0] - root[0]) + (at[1] - root[1]) * (at[1] - root[1]) +
				            (at[2] - root[2]) * (at[2] - root[2]));
				assert(top < 1.5);
			}
		/* Every vertex of GoldenEye's gun has Bean's nearby. */
		for (int i = 0; i < nn; i++) {
			float best = 1e30f;
			for (int j = 0; j < nb; j++) {
				float d = 0;
				for (int k = 0; k < 3; k++)
					d += (native[i][k] - bean[j][k]) * (native[i][k] - bean[j][k]);
				if (d < best)
					best = d;
			}
			nearest += sqrtf(best) / nn;
		}
		/* Bean's watch-alone magnet file (DAB gebean.c:510) lacks GoldenEye's arm. */
		assert(nearest < (strcmp(name, "GwatchmagnetattractZ") ? 30.0 : 60.0));
	}
	printf("PLACED %s nearest %.1f volume %.3f top %.2f glove %d\n", name, nearest,
	       fabs(expected) > 1000.0 && wanted * 3 == nb ? drawn / expected : 0.0, top, hand != NULL);
	free(source);
	free(bean);
	free(native);
}

static int influenceCompare(const void *a,const void *b)
{
    const struct beanSkinVert *x=a,*y=b;
    int c=memcmp(x->p,y->p,sizeof(x->p));if(c)return c;
    c=memcmp(x->n,y->n,sizeof(x->n));if(c)return c;
    c=memcmp(x->matrix,y->matrix,sizeof(x->matrix));if(c)return c;
    c=memcmp(x->weight,y->weight,sizeof(x->weight));if(c)return c;
    return memcmp(&x->tint,&y->tint,sizeof(x->tint));
}

static void posedBodyCheck(ModelFileHeader *header,struct beanSkin *body)
{
    Model model={0};model.obj=header;
    model.render_pos=calloc(header->numMatrices,sizeof(*model.render_pos));assert(model.render_pos);
    for(int pose=0;pose<3;pose++) {
        for(int b=0;b<header->numMatrices;b++) {
            float (*m)[4]=model.render_pos[b].pos.m;
            float angle=.17f*(b+1)*(pose+1),s=sinf(angle),c=cosf(angle);
            memset(m,0,sizeof(model.render_pos[b].pos.m));
            m[0][0]=c*(1+.02f*b);m[0][1]=s*(1+.02f*b);
            m[1][0]=-s;m[1][1]=c;m[2][2]=1+.01f*b;m[3][3]=1;
            m[3][0]=100+3*b;m[3][1]=-80+pose*7+b;m[3][2]=60-2*b;
        }
        Gfx *g=gevrBeanWholeModelGdl(&model);assert(g && g[1].words.w0>>24==G_GEVR_SKIN);
        GevrSkinDraw *draw=(void*)g[1].words.w1;
        const GevrSkinVertex *vertices=draw->mesh->vertices;
        const float (*anchor)[4]=model.render_pos[body->anchor].pos.m;
        for(int v=0;v<body->nverts;v++) {
            float expected[3]={0},local[3]={0},total=0;
            for(int w=0;w<4;w++) {
                int weight=body->verts[v].weight[w];if(!weight)continue;
                const float (*m)[4]=model.render_pos[body->verts[v].matrix[w]].pos.m;
                const float *p=body->verts[v].p[w];
                const float *rows=draw->palette.rows[vertices[v].bone[w]];
                for(int k=0;k<3;k++) {
                    expected[k]+=weight*(m[0][k]*p[0]+m[1][k]*p[1]+m[2][k]*p[2]+m[3][k]);
                    local[k]+=weight*(rows[k*4]*p[0]+rows[k*4+1]*p[1]+rows[k*4+2]*p[2]+rows[k*4+3]);
                }
                total+=weight;
            }
            assert(total>0);
            for(int k=0;k<3;k++) {
                float actual=anchor[3][k];
                for(int j=0;j<3;j++)actual+=anchor[j][k]*local[j]/total;
                assert(fabsf(actual-expected[k]/total)<.02f);
            }
        }
        beanFrameReset();
    }
    free(model.render_pos);
}

static void combinedBodyCheck(ModelFileHeader *header,struct gevrBeanMesh *mesh,int kind,const struct beanFit *fit)
{
    if(kind!=BEAN_CHR || mesh->watchArm)return;
    int count=0,parts=0;
    for(int i=0;i<s_nswap;i++)if(s_swap[i].skin){
        int duplicate=0;
        for(int j=0;j<i;j++)duplicate|=s_swap[j].skin==s_swap[i].skin;
        if(!duplicate){count+=s_swap[i].skin->nverts;parts++;}
    }
    if(parts<4)return;
    struct beanSkinVert *before=calloc(count,sizeof(*before));assert(before);
    int n=0;
    for(int i=0;i<s_nswap;i++)if(s_swap[i].skin){
        int duplicate=0;
        for(int j=0;j<i;j++)duplicate|=s_swap[j].skin==s_swap[i].skin;
        if(duplicate)continue;
        memcpy(before+n,s_swap[i].skin->verts,s_swap[i].skin->nverts*sizeof(*before));n+=s_swap[i].skin->nverts;
    }
    qsort(before,count,sizeof(*before),influenceCompare);
    /* Reset the registry/storage but keep the independently loaded source mesh. */
    gevrBeanReset();s_want=s_available=1;
    FILE *f=fopen("gevr_body_batch.txt","w");assert(f);fputs("1",f);fclose(f);
    applyMesh(header,mesh,kind,fit);remove("gevr_body_batch.txt");
    int afterCount=0,afterParts=0;
    for(int i=0;i<s_nswap;i++)if(s_swap[i].skin){
        int duplicate=0;
        for(int j=0;j<i;j++)duplicate|=s_swap[j].skin==s_swap[i].skin;
        if(!duplicate){afterCount+=s_swap[i].skin->nverts;afterParts++;}
    }
    /* Switched bodies intentionally retain their per-part draws. */
    if(afterParts==1) {
        assert(afterCount==count);
        struct beanSkin *body=NULL;
        for(int i=0;i<s_nswap;i++)if(s_swap[i].skin)body=s_swap[i].skin;
        struct beanSkinVert *after=malloc(afterCount*sizeof(*after));assert(after);
        memcpy(after,body->verts,afterCount*sizeof(*after));
        qsort(after,afterCount,sizeof(*after),influenceCompare);
        for(int i=0;i<count;i++)assert(!influenceCompare(before+i,after+i));
        assert(beanSkinMesh(body) && body->mesh->numIndices==(unsigned)count);
        posedBodyCheck(header,body);
        printf("COMBINED %d parts -> 1, %d identical weighted corners, %u material draws, 3 affine poses\n",parts,count,body->mesh->numRuns);
        free(after);
    } else assert(afterParts==parts && afterCount==count);
    free(before);
}

/* GoldenEye's skeletons by the name the model header gives (the game's own
 * are compiled from assets/embedded/skeletons); only these few are told apart. */
ModelSkeleton skeleton_cctv, skeleton_eyelid_door, skeleton_iris_door, skeleton_door, skeleton_prop_weapon;
static ModelSkeleton s_otherSkeleton;
static ModelSkeleton *skeletonNamed(const char *name)
{
	return !strcmp(name, "cctv") ? &skeleton_cctv : !strcmp(name, "eyelid_door") ? &skeleton_eyelid_door
	     : !strcmp(name, "iris_door") ? &skeleton_iris_door : !strcmp(name, "door") ? &skeleton_door
	     : !strcmp(name, "prop_weapon") ? &skeleton_prop_weapon : !strcmp(name, "none") ? NULL : &s_otherSkeleton;
}

/* A screen's width along its first edge and across it (beanFindScreens()'s axes). */
static void screenExtent(const Vertex *q, const struct beanScreen *s, float out[2])
{
	for (int a = 0; a < 2; a++) {
		float lo = 1e30f, hi = -1e30f;
		for (int c = 0; c < 4; c++) {
			float on = 0;
			for (int k = 0; k < 3; k++)
				on += (q[c].coord.AsArray[k] - s->origin[k]) * s->axis[a][k];
			lo = on < lo ? on : lo;
			hi = on > hi ? on : hi;
		}
		out[a] = hi - lo;
	}
}

/* GoldenEye's monitor screens under Bean's mesh (gevr_bean_screens.inc.h, DAB
 * gebeanBuildRigid() and xblamesh.c): the panes of beanVertexDrops[] are not
 * drawn where Bean has them (black behind a screen, else left out), a screen
 * list the programme wrote is the game's while its monitor is named and Bean's
 * otherwise, and a fitted screen takes the programme's corners. */
static void checkScreens(ModelFileHeader *h, const struct gevrBeanMesh *mesh, int kind, const struct beanFit *fit,
                         const char *name)
{
	if (kind != BEAN_PROP)
		return;
	const __typeof__(s_screenCounts) counts = s_screenCounts; /* applyMesh's, as its log gives them */
	int panes = 0, panesDrawn = 0, handed = 0, fitted = 0, recess = 0, mainScreen = 0;
	float pane[2] = {0, 0}, quad[2] = {0, 0};
	struct beanScreen screens[4];
	int numscreens = beanFindScreens(h, screens);
	struct beanSwap *main = NULL;
	for (int i = 0; i < s_nswap && !main; i++)
		if (s_swap[i].owner == h && s_swap[i].ours != s_blank)
			main = &s_swap[i];
	for (int d = 0; d < mesh->ndraws; d++) {
		int shared = 0; /* draws share a buffer: count its vertices once */
		for (int e = 0; e < d; e++)
			shared |= mesh->draws[e].state && mesh->draws[e].vboff == mesh->draws[d].vboff;
		for (uint32_t v = 0; !shared && mesh->draws[d].state && v < mesh->draws[d].nverts; v++)
			panes += (mesh->draws[d].state[v] & GEVR_BEAN_V_DROPPED) != 0;
	}
	/* The panes' triangles alone through the production emitter: Bean's grey
	 * card is drawn only black, 2% of its screen's size behind it, or not at all */
	if (panes && fit && main && mesh->triSrc) {
		struct gevrBeanMesh only = *mesh;
		struct beanScreenBuild sb;
		struct beanRigidBinding binding;
		void *gdl = NULL, *vtx = NULL;
		only.tris = calloc(mesh->ntris, sizeof(*only.tris));
		only.triSrc = calloc(mesh->ntris, sizeof(*only.triSrc));
		assert(only.tris && only.triSrc);
		only.ntris = 0;
		for (int t = 0; t < mesh->ntris; t++)
			if (mesh->triSrc[t].pane) {
				only.tris[only.ntris] = mesh->tris[t];
				only.triSrc[only.ntris++] = mesh->triSrc[t];
			}
		memset(&binding, 0, sizeof(binding));
		beanScreensBuild(&sb, h, mesh, fit, &binding, main->node);
		s_screenBuild = &sb;
		if (only.ntris && emitRigid(&only, BEAN_PROP, 0, main->node, fit, NULL, -1, NULL, -1, &gdl, &vtx)) {
			for (const Gfx *g = gdl; (g->words.w0 >> 24) != (G_ENDDL & 255); g++) {
				if ((g->words.w0 >> 24) != (G_VTX & 255))
					continue;
				const Vtx *v = (const Vtx *)(uintptr_t)g->words.w1;
				for (int j = 0; j < (int)((g->words.w0 & 0xffff) / sizeof(Vtx)); j++, panesDrawn++) {
					float best = 1e30f, behind = 0;
					assert(!(v[j].v.cn[0] | v[j].v.cn[1] | v[j].v.cn[2]));
					for (int i = 0; i < numscreens; i++) {
						float w = 0;
						for (int k = 0; k < 3; k++)
							w += (v[j].v.ob[k] - screens[i].origin[k]) * screens[i].axis[2][k];
						if (fabsf(w + screens[i].size * 0.02f) < best) {
							best = fabsf(w + screens[i].size * 0.02f);
							behind = w;
						}
					}
					assert(best <= 1.0f && behind < 0);
				}
			}
			free(gdl);
			free(vtx);
		}
		s_screenBuild = NULL;
		beanScreensFinish(&sb, NULL, NULL, NULL, 0);
		free(only.tris);
		free(only.triSrc);
	}

	Model model = {0};
	u32 datas[64] = {0};
	int rw = 0;
	model.obj = h;
	model.datas = datas;
	for (int i = 0; i < numscreens; i++) {
		ModelNode *n = h->Switches[screens[i].part];
		Vertex *verts, moved[4];
		int count, type;
		Gfx *primary;
		dlVerts(n, &verts, &count, &type, &primary);
		/* The programme's corners: Bean's screen when it has one of its own */
		memcpy(moved, verts, sizeof(moved));
		recess |= gevrBeanScreenQuad(&model, n, moved) << screens[i].part;
		if (memcmp(moved, verts, sizeof(moved))) {
			fitted |= 1 << screens[i].part;
			if (!pane[0]) {
				screenExtent(moved, &screens[i], pane);
				screenExtent(verts, &screens[i], quad);
			}
			/* a hundredth of the screen's size in front of its plane */
			for (int c = 0; c < 4; c++) {
				float w = 0;
				for (int k = 0; k < 3; k++)
					w += (moved[c].coord.AsArray[k] - screens[i].origin[k]) * screens[i].axis[2][k];
				assert(fabsf(w - screens[i].size * 0.01f) <= 1.0f);
			}
			s_want = 0; /* Bean off: GoldenEye's quad */
			memcpy(moved, verts, sizeof(moved));
			assert(!gevrBeanScreenQuad(&model, n, moved) && !memcmp(moved, verts, sizeof(moved)));
			s_want = 1;
		}
		/* A list the programme wrote this frame is the game's (DAB
		 * xblaMeshNodeIsLiveScreen()), only while its monitor is named */
		struct beanSwap *s = swapOf(n);
		if (nodeOp(n) != MODELNODE_OPCODE_DLCOLLISION || !s || rw + 4 > 64)
			continue;
		ModelRwData_DisplayList_CollisionRecord *record = (void *)&datas[rw];
		n->Data->DisplayListCollisions.RwDataIndex = (u16)rw;
		rw += sizeof(*record) / 4;
		Gfx programme[1];
		gSPEndDisplayList(programme);
		record->gdl = primary;
		gevrBeanSetScreens(&model);
		assert(gevrBeanShownGdl(n, primary) == s->ours && gevrBeanShownModelType(n, type) == 0);
		record->gdl = programme;
		assert(gevrBeanShownGdl(n, programme) == programme && gevrBeanShownModelType(n, type) == type);
		assert(gevrBeanRenderGdl(n, programme, &model) == programme);
		/* the mesh's own list stays Bean's (a CCTV's mesh hangs on its part 0,
		 * but only a monitor is ever named) */
		mainScreen |= main && main->node == n;
		assert(!main || main->node == n || gevrBeanShownGdl(main->node, main->original) == main->ours);
		gevrBeanSetScreens(NULL);
		assert(gevrBeanShownGdl(n, programme) == s->ours && gevrBeanShownModelType(n, type) == 0);
		s_want = 0;
		assert(gevrBeanShownGdl(n, programme) == programme && gevrBeanShownModelType(n, type) == type);
		s_want = 1;
		record->gdl = NULL;
		handed++;
	}
	printf("SCREENS %s backing %d recess %d fitted %d panes %d screens %d handed %d drawn %d main %d pane %.0fx%.0f "
	       "quad %.0fx%.0f\n", name, counts.numbacking, counts.numrecess, fitted, panes, numscreens, handed, panesDrawn,
	       mainScreen, pane[0], pane[1], quad[0], quad[1]);
	assert(fitted == counts.screenfit && recess == counts.screenrecess);
}

/*
 * The floating hands (gevr_remote_arms.c, Discussion #423): a remote VR
 * player's hands wear one shared sleeve in the outfit, from the wrist. The
 * release's hands carry their own forearm past it (the fist its own grey-blue
 * sleeve, the watch arm and the PP7 hand bare skin to the elbow), thicker than
 * the sleeve, so it stood over the sleeve and hid it. Laid out with the
 * sleeve's cut (gevrBeanSetArmCut, gevr_remote_arms_cut.h) no corner of the
 * hand may reach past it, and most of the hand must stay.
 */
static int floatingHandFit(const char *name)
{
	static const struct { const char *name; int fit; } hands[] = {
		{ "GfistZ", RA_FIT_FIST }, { "GwppkZ", RA_FIT_PPK }, { "GwatchlaserZ", RA_FIT_POINT },
		{ "Csuit_lf_handZ", RA_FIT_WATCHARM },
	};
	for (size_t i = 0; i < sizeof(hands) / sizeof(hands[0]); i++)
		if (!strcmp(name, hands[i].name))
			return hands[i].fit;
	return -1;
}

struct armCutCount { int corners, past, hand; float worst; };

static void armCutCorner(struct armCutCount *count, const float *plane, const float *p)
{
	const float over = p[0] * plane[0] + p[1] * plane[1] + p[2] * plane[2] - plane[3];
	count->corners++;
	/* the emitted vertex is rounded to a whole unit */
	count->past += over > 2.0f;
	/* the hand itself: before the sleeve's start */
	count->hand += over < -RA_ARM_CUT_INTO;
	if (over > count->worst)
		count->worst = over;
}

/* a rigid list's corners in the model's own coordinates: its vertices and its rest */
static void armCutList(struct armCutCount *count, const float *plane, Gfx *g, const float *rest, int depth)
{
	static Vtx *loaded[64];
	for (int k = 0; k < 100000 && depth < 8; k++, g++) {
		const unsigned op = (unsigned)(g->words.w0 >> 24) & 255;
		if (op == (G_ENDDL & 255))
			return;
		if (op == (G_DL & 255)) {
			armCutList(count, plane, (Gfx *)g->words.w1, rest, depth + 1);
			if ((g->words.w0 >> 16) & 255)
				return;
		} else if (op == (G_VTX & 255)) {
			const unsigned n = (g->words.w0 & 0xffff) / sizeof(Vtx), first = (g->words.w0 >> 16) & 15;
			for (unsigned j = 0; j < n && first + j < 64; j++)
				loaded[first + j] = (Vtx *)g->words.w1 + j;
		} else if (op == (G_TRI1 & 255)) {
			const unsigned w = (unsigned)g->words.w1;
			const int corner[3] = { ((w >> 16) & 255) / 10, ((w >> 8) & 255) / 10, (w & 255) / 10 };
			for (int c = 0; c < 3; c++) {
				float p[3];
				for (int a = 0; a < 3; a++)
					p[a] = loaded[corner[c]]->v.ob[a] + rest[a];
				armCutCorner(count, plane, p);
			}
		}
	}
}

static struct armCutCount armCutLaidOut(const ModelFileHeader *header, const float *plane)
{
	struct armCutCount count = { 0, 0, 0, -1e9f };
	for (int i = 0; i < s_nswap; i++) {
		if (s_swap[i].ours == s_blank)
			continue;
		if (s_swap[i].skin) {
			/* a skin's corner on matrix 0, the hand's */
			const struct beanSkin *skin = s_swap[i].skin;
			for (int v = 0; v < skin->nverts; v++)
				for (int w = 0; w < 4; w++)
					if (skin->verts[v].weight[w] && skin->verts[v].matrix[w] == 0) {
						armCutCorner(&count, plane, skin->verts[v].p[w]);
						break;
					}
			continue;
		}
		float rest[3] = { 0 };
		for (ModelNode *up = s_swap[i].node; up; up = up->Parent)
			if (nodeOp(up) == MODELNODE_OPCODE_GROUP && up->Data)
				for (int a = 0; a < 3; a++)
					rest[a] += up->Data->Group.Origin.f[a];
		armCutList(&count, plane, s_swap[i].ours, rest, 0);
	}
	(void)header;
	return count;
}

/* A picture's open edges: each edge one of its triangles has and no other has the other
 * way round. Through one a hand is hollow, its far wall culled. Every Bean hand first
 * person or Floating arms draws is checked closed: the gun glove, the watch items'
 * pressing hand and the watch arm's hand. */
static int beanHandEdges(const struct gevrBeanMesh *mesh, int tex, int *pieces, int firstPatch)
{
	int open = 0;
	/* Join by shared edges. Three individually sealed shells still leave
	 * two fingers floating clear of the hand. */
	int *parent = malloc(mesh->ntris * sizeof(*parent));
	assert(parent);
	for (int a = 0; a < mesh->ntris; a++)
		parent[a] = a;
	for (int a = 0; a < mesh->ntris; a++) {
		if (mesh->tris[a].tex != tex)
			continue;
		for (int c = 0; c < 3; c++) {
			const float *p = &mesh->tris[a].p[c * 3], *q = &mesh->tris[a].p[((c + 1) % 3) * 3];
			int shared = 0;
			for (int b = 0; b < mesh->ntris && !shared; b++) {
				if (b == a || mesh->tris[b].tex != tex)
					continue;
				for (int d = 0; d < 3 && !shared; d++) {
					const float *r = &mesh->tris[b].p[d * 3], *s = &mesh->tris[b].p[((d + 1) % 3) * 3];
					shared = fabsf(p[0] - s[0]) + fabsf(p[1] - s[1]) + fabsf(p[2] - s[2]) < 0.02f &&
					         fabsf(q[0] - r[0]) + fabsf(q[1] - r[1]) + fabsf(q[2] - r[2]) < 0.02f;
					if (shared) {
						/* Compare both ends against this edge's actual UV island,
						 * not another triangle sharing the same position. The
						 * generated atlas stores V one repeat below the release. */
						if (a < firstPatch && b >= firstPatch) {
							for (int k = 0; k < 2; k++) {
								int x = (c + k) % 3, y = (d + 1 - k) % 3;
								const struct gevrBeanTri *src = &mesh->tris[a], *dst = &mesh->tris[b];
								assert(src->uv[2 * x] == dst->uv[2 * y]);
								assert(src->uv[2 * x + 1] == dst->uv[2 * y + 1] + 1.0f);
								assert(!memcmp(src->rgba + 4 * x, dst->rgba + 4 * y, 4));
							}
						}
						int i = a, j = b;
						while (parent[i] != i)
							i = parent[i];
						while (parent[j] != j)
							j = parent[j];
						parent[i] = j;
					}
				}
			}
			open += !shared;
		}
	}
	if (pieces) {
		*pieces = 0;
		for (int a = 0; a < mesh->ntris; a++)
			*pieces += mesh->tris[a].tex == tex && parent[a] == a;
	}
	free(parent);
	return open;
}

static int beanOpenEdges(const struct gevrBeanMesh *mesh, int tex)
{
	return beanHandEdges(mesh, tex, NULL, 0);
}

/* The picture the watch items' pressing hand is drawn with: the one skinned to SKEL_FINGER
 * (gevr_bean.c pressHand()), -1 when there is none or more than one. */
static int beanPressPicture(const struct gevrBeanMesh *mesh)
{
	int finger = -1, tex = -1;
	for (int b = 0; b < mesh->nbones && b < 64; b++)
		if (!strcmp(mesh->boneName[b], "SKEL_FINGER"))
			finger = b;
	for (int t = 0; t < mesh->ntris && finger >= 0; t++)
		for (int c = 0; c < 12; c++)
			if (mesh->tris[t].bone[c] == finger && mesh->tris[t].weight[c] && mesh->tris[t].tex >= 0) {
				if (tex >= 0 && tex != mesh->tris[t].tex)
					return -1;
				tex = mesh->tris[t].tex;
			}
	return tex;
}

/* Deform both emitted lists together through the floating hand's ten
 * degrees of travel. A rigid split or mismatched weights at the new
 * seams would pass the bind-pose test but leave open edges here. */
static void beanPressPose(const ModelFileHeader *header, const struct gevrBeanMesh *mesh)
{
	const int finger = nodeMatrix(header->Switches[6]);
	const int tex = beanPressPicture(mesh);
	int expected = 0, lists = 0, blended = 0, moving = 0;
	for (int i = 0; i < mesh->ntris; i++)
		expected += mesh->tris[i].tex == tex;
	struct gevrBeanMesh posed = {0};
	posed.tris = calloc(expected, sizeof(*posed.tris));
	assert(posed.tris);
	float rest[2][3];
	restOf(header->RootNode, rest[0]);
	restOf(header->Switches[6], rest[1]);
	for (int i = 0; i < s_nswap; i++) {
		const struct beanSkin *skin = s_swap[i].skin;
		if (!skin)
			continue;
		lists++;
		assert(skin->anchor == nodeMatrix(header->RootNode));
		assert(skin->nverts % 3 == 0 && posed.ntris + skin->nverts / 3 <= expected);
		for (int j = 0; j < skin->nverts; j++) {
			const struct beanSkinVert *v = &skin->verts[j];
			float *p = posed.tris[posed.ntris + j / 3].p + 3 * (j % 3);
			int total = 0, press = 0;
			for (int w = 0; w < 4; w++) {
				if (!v->weight[w])
					continue;
				const int on = v->matrix[w] == finger;
				assert(on || v->matrix[w] == nodeMatrix(header->RootNode));
				const float *q = v->p[w];
				float x = q[0], y = q[1];
				if (on) {
					x = 0.98480775f * q[0] - 0.17364818f * q[1];
					y = 0.17364818f * q[0] + 0.98480775f * q[1];
					press += v->weight[w];
				}
				total += v->weight[w];
				p[0] += (x + rest[on][0]) * v->weight[w] / 255;
				p[1] += (y + rest[on][1]) * v->weight[w] / 255;
				p[2] += (q[2] + rest[on][2]) * v->weight[w] / 255;
			}
			assert(total == 255);
			blended += press > 0 && press < 255;
			moving += press == 255;
		}
		posed.ntris += skin->nverts / 3;
	}
	assert(lists == 2 && moving && blended && posed.ntris == expected);
	assert(beanOpenEdges(&posed, 0) == 0);
	free(posed.tris);
}

static void floatingHandCheck(ModelFileHeader *header, struct gevrBeanMesh *mesh, int kind, const char *name)
{
	const int fit = floatingHandFit(name);
	float plane[4];
	if (fit < 0)
		return;
	gevrRemoteArmsCutPlane(fit, plane);
	const struct armCutCount whole = armCutLaidOut(header, plane);
	gevrBeanForgetModel(header);
	gevrBeanSetArmCut(plane);
	applyMesh(header, mesh, kind, fitForName(name));
	gevrBeanSetArmCut(NULL);
	const struct armCutCount cut = armCutLaidOut(header, plane);
	if (mesh->triggerCuffs)
		beanPressPose(header, mesh);
	printf("FLOATINGHAND %s: %d of %d corners past the shared sleeve's start before the cut, %d of %d after "
	       "(worst %.1f), %d of the hand's %d kept\n", name, whole.past, whole.corners, cut.past, cut.corners,
	       cut.worst, cut.hand, whole.hand);
	/* the release's own forearm was there, the cut took it, and the hand stayed */
	assert(whole.past > 0);
	assert(cut.past == 0);
	assert(cut.hand * 10 >= whole.hand * 9);
}

int main(int argc, char **argv)
{
	assert(argc == 9);
	ModelFileHeader header;
	void *native = beanNativeModel(argv[1], argv[2], atoi(argv[3]), atoi(argv[4]), atoi(argv[5]), &header);
	assert(native);
	header.Skeleton = skeletonNamed(argv[8]);
	char source[192];
	int kind = sourceForName(argv[2], source, sizeof(source));
	assert(kind);
	struct gevrBeanMesh *mesh = NULL;
	if (kind == BEAN_GUN)
		mesh = cachedLoad(argv[6], 1, kind);
	else
		gevrBeanLoad(argv[6], 1, &mesh);
	if (!mesh) {
		printf("FALLBACK %s\n", argv[2]);
		free(native);
		return 0;
	}
	static const char *const patched[] = {
		"GwppkZ", "GwppksilZ", "GgoldwppkZ", "GsilverwppkZ", "Gtt33Z",
		"GrugerZ", "GgoldengunZ", "GknifeZ", "GthrowknifeZ",
	};
	for (size_t i = 0; i < sizeof(patched) / sizeof(patched[0]); i++) {
		if (strcmp(argv[2], patched[i]))
			continue;
		struct gevrBeanMesh *raw = NULL;
		assert(gevrBeanLoad(argv[6], 1, &raw));
		/* the sculpted patch's 297, and the 43 that close the opening it leaves round
		 * the handle (gevr_bean_armseal.inc.h beanSealGunHand): the lining's inner edge */
		assert(mesh->ntris == raw->ntris + 297 + 43);
		int tex = mesh->tris[raw->ntris].tex;
		assert(beanGunHandTexture(mesh, tex) && mesh->standin[tex] == raw->standin[tex]);
		for (int t = raw->ntris; t < mesh->ntris; t++)
			assert(mesh->tris[t].tex == tex);
		/* A different UV layout on the same mesh must not reuse this patch. */
		for (int t = 0; t < raw->ntris; t++) {
			if (raw->tris[t].tex == tex) {
				raw->tris[t].uv[0] += .01f;
				break;
			}
		}
		int rawCount = raw->ntris;
		beanPatchGunHand(raw);
		assert(raw->ntris == rawCount);
		gevrBeanMeshFree(raw);
		/* dressed and closed, the glove has no open edge left: every edge two triangles' */
		assert(beanOpenEdges(mesh, tex) == 0);
		printf("HANDPATCH %s 297 triangles and 43 closing it, existing atlas %d\n", argv[2], tex);
		break;
	}
	/* The watch laser's and the detonator's pressing hand, which the headset's grip and
	 * Floating arms' pointing hand draw alone, from every side: closed by the patch made
	 * in Blender (gevr_bean_handpatch.inc.h). The release's is a back
	 * shell, its palm and finger undersides open. */
	if (!strcmp(argv[2], "GtriggerZ") || !strcmp(argv[2], "GwatchlaserZ")) {
		struct gevrBeanMesh *raw = NULL;
		assert(gevrBeanLoad(argv[6], 1, &raw));
		const int press = beanPressPicture(raw);
		assert(press >= 0 && beanPressPicture(mesh) == press);
		int shells, pieces;
		const int before = beanHandEdges(raw, press, &shells, 0);
		const int after = beanHandEdges(mesh, press, &pieces, raw->ntris);
		printf("PRESSHAND components %d before, %d after\n", shells, pieces);
		assert(shells == 3 && pieces == 1);
		printf("PRESSHAND %s picture %d: %d triangles added, open edges %d before, %d after\n", argv[2], press,
		       mesh->ntris - raw->ntris, before, after);
		assert(before == 116 && mesh->ntris > raw->ntris);
		for (int t = raw->ntris; t < mesh->ntris; t++) {
			assert(mesh->tris[t].tex == press && mesh->tris[t].cuff == -1);
			const float *st = mesh->tris[t].uv;
			assert((st[2] - st[0]) * (st[5] - st[1]) != (st[4] - st[0]) * (st[3] - st[1]));
		}
		assert(after == 0);
		gevrBeanMeshFree(raw);
	}
	/* the watch arm's hand (its picture 3), as cachedLoad() seals it */
	if (!strcmp(argv[2], "Csuit_lf_handZ")) {
		struct gevrBeanMesh *arm = NULL;
		assert(gevrBeanLoad(argv[6], 1, &arm) && arm->watchArm);
		const int before = beanOpenEdges(arm, ARMSEAL_FIRST_TEX);
		beanSealWatchArm(arm);
		const int after = beanOpenEdges(arm, ARMSEAL_FIRST_TEX);
		printf("WATCHARM %s hand picture: open edges %d before the seal, %d after\n", argv[2], before, after);
		assert(after == 0);
		gevrBeanMeshFree(arm);
	}
	s_want = s_available = 1;
    FILE *legacy=fopen("gevr_body_batch.txt","w");assert(legacy);fputs("0",legacy);fclose(legacy);
	/* a guard's body lays out under a head file without its own head section (beanOwnNeck) */
	s_ownNeckBody = kind == BEAN_CHR;
	for (unsigned i = 0; s_ownNeckBody && i < sizeof(s_files) / sizeof(s_files[0]); i++)
		s_ownNeckBody = s_files[i].kind != BEAN_HEADBODY || strcmp(s_files[i].source, source) != 0;
	applyMesh(&header, mesh, kind, fitForName(argv[2]));
    remove("gevr_body_batch.txt");
	if (s_ownNeckBody && s_ownNeckMesh == mesh) {
		int sec = 0, off = 0;
		for (int t = 0; t < mesh->ntris; t++) {
			sec += mesh->tris[t].headsec;
			off += s_ownNeckOff[t];
			/* the head section is left out, but for the neck stub kept collapsed for a cut body */
			assert(!mesh->tris[t].headsec || s_ownNeckStub[t] || !triWanted(mesh, &mesh->tris[t], BEAN_CHR, 1));
		}
		printf("OWNNECK %s head section %d left out %d\n", argv[2], sec, off);
	}
	/* DAB beanGunFlashDraws(): a gun pickup's painted muzzle flash, left out */
	if (kind == BEAN_PROP && header.Skeleton == &skeleton_prop_weapon && mesh->draws && mesh->triSrc) {
		const uint64_t flash = beanGunFlashDraws(mesh);
		int flashTris = 0;
		for (int t = 0; t < mesh->ntris; t++) {
			const int draw = mesh->triSrc[t].draw;
			flashTris += draw >= 0 && draw < 64 && (flash >> draw & 1);
		}
		/* what was laid into the lists is every wanted triangle but the flash's */
		int emitted = 0, expected = 0;
		for (int i = 0; i < s_nswap; i++) {
			float (*v)[3];
			if (s_swap[i].ours != s_blank) {
				emitted += swapVerts(&s_swap[i], &v) / 3;
				free(v);
			}
		}
		s_flashMesh = mesh;
		s_flashDraws = flash;
		for (int t = 0; t < mesh->ntris; t++)
			expected += triWanted(mesh, &mesh->tris[t], BEAN_PROP, 0);
		s_flashMesh = NULL;
		s_flashDraws = 0;
		printf("FLASH %s draws %d mask %llx tris %d emitted %d expected %d\n", argv[2], mesh->ndraws,
		       (unsigned long long)flash, flashTris, emitted, expected);
		assert(!flash || emitted == expected);
	}
	int lists = 0, skin = 0;
	for (int i = 0; i < s_nswap; i++) {
		ModelNode *node = s_swap[i].node;
		Gfx *primary = nodeOp(node) == MODELNODE_OPCODE_DL ? node->Data->DisplayList.Primary
		                                                     : node->Data->DisplayListCollisions.Primary;
		int type = nodeOp(node) == MODELNODE_OPCODE_DL ? node->Data->DisplayList.ModelType
		                                                : node->Data->DisplayListCollisions.ModelType;
		assert(primary == s_swap[i].original && type == s_swap[i].origType);
		assert(!primary || ((uintptr_t)primary >> 24) == 5);
		if (s_swap[i].ours == s_blank)
			continue;
        if (kind == BEAN_GUN) {
            /* GoldenEye's flash lists carry the HD flash cards (DAB fpBuildCards(),
             * gevr_bean.c gunFlashCards()), drawn as the flash is: not the body */
            if (gunFlashNode(&header, node)) {
                assert(!s_swap[i].skin);
                continue;
            }
            /* the body on the root's list; a moving part on its own matrix's
             * untoggled list (DAB gebeanBuildFirstPerson()) */
            assert(gunHandNode(&header, node) || nodeMatrix(node) == nodeMatrix(header.RootNode) ||
                   !listToggled(&header, node));
        }
		lists++;
		skin += s_swap[i].skin != NULL;
		int matrix = nodeMatrix(s_swap[i].node);
		if (kind == BEAN_HEAD || kind == BEAN_HEADBODY) {
			assert(s_swap[i].deferredMatrix);
			continue;
		}
		assert(matrix >= 0 && matrix < header.numMatrices);
		assert(((Gfx *)s_swap[i].ours)->words.w0 >> 24 == (G_MTX & 255));
		assert(((Gfx *)s_swap[i].ours)->words.w1 == 0x03000000u + matrix * sizeof(Mtx));
		if (s_swap[i].skin) {
			struct beanSkin *pose = s_swap[i].skin;
            assert(beanSkinMesh(pose));
            assert(pose->mesh->numVertices == (unsigned)pose->nverts);
            assert(pose->mesh->numIndices == (unsigned)pose->nverts);
            assert(pose->mesh->numRuns > 0 && pose->nbones <= GEVR_SKIN_BONES);
            unsigned groups=0;
            for(int c=0;c<pose->ncommands;c++) groups += (pose->gdl[c].words.w0>>24)==G_GEVR_ROOM_STATE;
            assert(pose->mesh->numRuns<=groups); /* Tint loads must never split a material draw. */
            const GevrSkinVertex *gpu=pose->mesh->vertices;
            for(int v=0;v<pose->nverts;v++) assert(!memcmp(&gpu[v].tint,&pose->verts[v].tint,sizeof(GevrVertexTint)));
			for (int v = 0; v < pose->nverts; v++)
				for (int w = 0; w < 4; w++) {
					if (!pose->verts[v].weight[w])
						continue;
					assert(pose->verts[v].matrix[w] >= 0 && pose->verts[v].matrix[w] < header.numMatrices);
					for (int k = 0; k < 3; k++)
						assert(isfinite(pose->verts[v].p[w][k]));
				}
		}
	}
    checkRigid(&header, mesh, kind, fitForName(argv[2]), argv[2]);
    checkPropPlace(&header, kind, fitForName(argv[2]), argv[2]);
    /* DAB fpRound: only the rocket launcher has a build for an empty tube,
     * on the same list, smaller by its round */
    assert(gevrBeanHasRound(&header) == !strcmp(argv[2], "GrocketlaunchZ"));
    for (int i = 0; i < s_nswap; i++)
        if (s_swap[i].spent) {
            struct beanSwap loaded = s_swap[i], spent = s_swap[i];
            float (*a)[3], (*b)[3];
            spent.ours = spent.spent;
            const int na = swapVerts(&loaded, &a), nb = swapVerts(&spent, &b);
            printf("ROUND %s loaded %d spent %d vertices\n", argv[2], na, nb);
            assert(nb > 0 && na - nb >= 3 * 100);
            free(a);
            free(b);
        }
    /* A gun with a magazine to take out (gevr_beanmag.h): only the table's guns,
     * and its body list then has two more builds on the same matrix - the gun
     * with its magazine out, and the magazine alone, seated where the well is. */
    {
        const struct beanFit *magFit = fitForName(argv[2]);
        struct gevrBeanMagInfo info;
        const int wants = kind == BEAN_GUN && magFit && gevrBeanMagFor(magFit->source) != NULL;
        assert(gevrBeanGunMagazine(&header, &info) == wants);
        for (int i = 0; i < s_nswap; i++) {
            assert(!s_swap[i].magInfo == !s_swap[i].open && !s_swap[i].open == !s_swap[i].magazine);
            assert(!s_swap[i].magInfo == !s_swap[i].ghost[0] && !s_swap[i].ghost[0] == !s_swap[i].ghost[1]);
            /* a moving part that is the magazine (a cylinder): its own list stands down with it */
            if (s_swap[i].magPart) {
                void *part = s_swap[i].original ? s_swap[i].original : NULL;
                assert(wants && !s_swap[i].magInfo);
                if (part && gevrBeanShownGdl(s_swap[i].node, part) == s_swap[i].ours) {
                    gevrBeanSetMagazine(GEVR_BEAN_MAG_OUT);
                    assert(gevrBeanShownGdl(s_swap[i].node, part) == s_blank);
                    gevrBeanSetMagazine(GEVR_BEAN_MAG_IN);
                    assert(gevrBeanShownGdl(s_swap[i].node, part) == s_swap[i].ours);
                    printf("MAGAZINE %s part on matrix %d stands down\n", argv[2], nodeMatrix(s_swap[i].node));
                }
            }
            if (!s_swap[i].magInfo)
                continue;
            struct beanSwap whole = s_swap[i], open = s_swap[i], mag = s_swap[i];
            float (*a)[3], (*b)[3], (*c)[3], rest[3], lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
            void *current = s_swap[i].original ? s_swap[i].original : NULL;
            open.ours = open.open;
            mag.ours = mag.magazine;
            const int na = swapVerts(&whole, &a), nb = swapVerts(&open, &b), nc = swapVerts(&mag, &c);
            printf("MAGAZINE %s whole %d open %d magazine %d vertices\n", argv[2], na, nb, nc);
            assert(wants && info.node == s_swap[i].node && info.matrix == nodeMatrix(s_swap[i].node));
            /* some twenty triangles or more left the gun (the floor is not as many); a loose
             * round is a copy, and the gun keeps what it was copied from */
            /* (one the port makes, the sniper rifle's, is its box and plate, and the gun is whole) */
            assert(nb > 0 && nc >= 3 * (info.made ? 24 : 40));
            assert(info.single || info.made ? nb == na : nb <= na - 3 * 20);
            /* the well runs up the gun (its y), and the magazine fills it from mouth to top */
            restOf(s_swap[i].node, rest);
            for (int v = 0; v < nc; v++)
                for (int k = 0; k < 3; k++) {
                    if (c[v][k] < lo[k]) lo[k] = c[v][k];
                    if (c[v][k] > hi[k]) hi[k] = c[v][k];
                }
            /* into the gun: up, or for the RC-P90's on the gun's top, down; the top is
             * the mouth's side of the magazine that way */
            {
                const float unit = info.axis[0] * info.axis[0] + info.axis[1] * info.axis[1] + info.axis[2] * info.axis[2];
                float along = 0;
                for (int k = 0; k < 3; k++)
                    along += (info.top[k] - info.mouth[k]) * info.axis[k];
                assert(fabsf(unit - 1.0f) < 1e-3f && (info.single || along >= -1e-3f));
                assert(!info.pullUp || info.axis[1] < -0.7f);
            }
            for (int k = 0; k < 3; k++) {
                /* a loose round's mouth is the gun's port, away from the round */
                assert(info.single || (info.mouth[k] + rest[k] > lo[k] - 2.0f && info.mouth[k] + rest[k] < hi[k] + 2.0f));
                assert(info.top[k] + rest[k] > lo[k] - 2.0f && info.top[k] + rest[k] < hi[k] + 2.0f);
                assert(info.foot[k] + rest[k] > lo[k] - 2.0f && info.foot[k] + rest[k] < hi[k] + 2.0f);
                assert(info.hold[k] + rest[k] > lo[k] - 2.0f && info.hold[k] + rest[k] < hi[k] + 2.0f);
            }
            /* the draw's three states, and back */
            if (gevrBeanShownGdl(s_swap[i].node, current) == s_swap[i].ours) {
                gevrBeanSetMagazine(GEVR_BEAN_MAG_OUT);
                assert(gevrBeanShownGdl(s_swap[i].node, current) == s_swap[i].open);
                gevrBeanSetMagazine(GEVR_BEAN_MAG_ITSELF);
                assert(gevrBeanShownGdl(s_swap[i].node, current) == s_swap[i].magazine);
                gevrBeanSetMagazine(GEVR_BEAN_MAG_GHOST);
                assert(gevrBeanShownGdl(s_swap[i].node, current) == s_swap[i].ghost[0]);
                gevrBeanSetMagazine(GEVR_BEAN_MAG_GHOST_READY);
                assert(gevrBeanShownGdl(s_swap[i].node, current) == s_swap[i].ghost[1]);
                gevrBeanSetMagazine(GEVR_BEAN_MAG_IN);
                assert(gevrBeanShownGdl(s_swap[i].node, current) == s_swap[i].ours);
                printf("MAGAZINE %s draws in, out and alone\n", argv[2]);
            }
            free(a);
            free(b);
            free(c);
        }
    }
    checkScreens(&header, mesh, kind, fitForName(argv[2]), argv[2]);
    if (kind == BEAN_GUN) {
        Model model = {0}; model.obj = &header;
        model.render_pos = calloc(header.numMatrices, sizeof(*model.render_pos));
        float root[4][4] = {{0,2,0,0},{-2,0,0,0},{0,0,2,0},{17,23,41,1}};
        assert(gevrBeanPreviewPose(&model, root));
        /* the watch draws the root's lists with the root at the origin */
        float origin[3]; restOf(header.RootNode,origin);
        for(int i=0;i<s_nswap;i++) {
            const struct beanSwap *s=&s_swap[i]; if(s->ours==s_blank) continue;
            int matrix=nodeMatrix(s->node); float rest[3]; restOf(s->node,rest);
            for(int k=0;k<3;k++) rest[k]-=origin[k];
            float (*mv)[4]=model.render_pos[matrix].pos.m;
            for(int k=0;k<3;k++) {
                float expected=root[3][k]; for(int j=0;j<3;j++) expected+=rest[j]*root[j][k];
                assert(fabsf(mv[3][k]-expected)<1e-3f);
            }
            if (s->skin) {
                assert(mesh->triggerCuffs && s->skin->mesh && s->skin->mesh->numRuns);
                continue; /* both skinned lists are posed together in beanPressPose */
            }
            Gfx *body=(void *)((Gfx *)s->ours)[1].words.w1;
            assert((body[0].words.w0>>24)==G_GEVR_MESH);
            GevrStaticMesh *gpu=(void *)body[0].words.w1;
            assert(gpu->numIndices && gpu->numRuns);
            /* The retained VBO's first point lands where the fitted list did. */
            const Vtx *v=gpu->vertices; int index=gpu->indices[0];
            for(int k=0;k<3;k++) {
                float actual=mv[3][k],expected=root[3][k];
                for(int j=0;j<3;j++) { actual+=v[index].v.ob[j]*mv[j][k]; expected+=(v[index].v.ob[j]+rest[j])*root[j][k]; }
                assert(fabsf(actual-expected)<.02f);
            }
        }
        s_want=0; assert(!gevrBeanPreviewPose(&model,root)); s_want=1;
        free(model.render_pos);
    }

    if (!strcmp(argv[2], "CdjbondZ") || !strcmp(argv[2], "Cgreatguard2Z")) {
        /* Check actual cartridge joint identities against the mesh sections,
         * rather than merely accepting valid but wrong matrix indices. */
        static const int skForJoint[16] = {-1, 0, 1, 2, 4, 7, 5, 8, 6, 9, 10, 13, 11, 14, 12, 15};
        unsigned seen = 0;
        for (int i = 0; i < s_nswap; i++) {
            if (!s_swap[i].skin) continue;
            ModelNode *joint = s_swap[i].node;
            while (joint && nodeOp(joint) != MODELNODE_OPCODE_GROUP) joint = joint->Parent;
            assert(joint && joint->Data->Group.JointID < 16);
            int expected = skForJoint[joint->Data->Group.JointID], triangles = 0;
            assert(expected >= 0);
            seen |= 1u << expected;
            for (int t = 0; t < mesh->ntris; t++)
                if (triWanted(mesh, &mesh->tris[t], BEAN_CHR, 1) &&
                    (mesh->tris[t].sk == expected ||
                     (expected == GEVR_BEAN_SK_BASE && (mesh->tris[t].sk == GEVR_BEAN_SK_POS || !mesh->haveBind[mesh->tris[t].sk]))))
                    triangles++;
            assert(s_swap[i].skin->nverts == triangles * 3);
        }
        /* Base, back, neck and all four full limbs (a guard's neck list holds only
         * the stub a cut body draws once its head is off, beanOwnNeck) */
        assert(seen == 0xfff7u);
    }
	printf("REGISTERED %s %d lists %d skinned %d bones\n", argv[2], lists, skin, mesh->nbones);
	if (!lists) {
		fprintf(stderr, "swaps %d, dominant bones:", s_nswap);
		int counts[16] = {0};
		for (int t = 0; t < mesh->ntris; t++)
			counts[mesh->tris[t].sk]++;
		for (int k = 0; k < 16; k++)
			fprintf(stderr, " %d:%d", k, counts[k]);
		fprintf(stderr, "\n");
	}
	assert(lists > 0);
	if (!strcmp(argv[2], "Csuit_lf_handZ")) {
		assert(lists == 7); /* One bare watch, six outfit switches. */
		int clock[3] = {0}, glass = 0;
		for (int i = 0; i < s_nswap; i++)
			if (s_swap[i].skin) {
                struct beanSkin *pose = s_swap[i].skin;
                uintptr_t texture = 0;
                for (int c=0;c<pose->ncommands;c++) {
                    Gfx *g=&pose->gdl[c]; unsigned op=g->words.w0>>24;
                    if(op==(G_SETTIMG&255)) texture=g->words.w1;
                    if(op==(G_TRI1&255)&&texture==(uintptr_t)mesh->standin[11]) glass++;
                }
				for (int v = 0; v < pose->nverts; v++)
					for (int w = 0; w < 4; w++)
						if (pose->verts[v].weight[w] && pose->verts[v].matrix[w] >= 1 &&
						    pose->verts[v].matrix[w] <= 3)
							clock[pose->verts[v].matrix[w] - 1]++;
			}
		assert(clock[0] && clock[1] && clock[2]);
		assert(glass == 135); /* The six outfits do not multiply the glass. */
	}
	if (!strcmp(argv[2], "GtriggerZ") || !strcmp(argv[2], "GwatchlaserZ")) {
		/* the body, six outfit sleeves, and the pressing hand on GoldenEye's
		 * palm and finger (Switches[6]), which the headset's grip draws alone */
		assert(lists == 9 && mesh->triggerCuffs);
		beanPressPose(&header, mesh);
		int finger = 0;
		for (int i = 0; i < s_nswap; i++)
			finger += s_swap[i].ours != s_blank && nodeMatrix(s_swap[i].node) == nodeMatrix(header.Switches[6]);
		assert(finger == 1);
		int cuffs[6] = {0};
		for (int t = 0; t < mesh->ntris; t++)
			if (mesh->tris[t].cuff >= 0) {
				assert(mesh->tris[t].cuff < 6);
				cuffs[mesh->tris[t].cuff]++;
			}
		for (int c = 0; c < 6; c++)
			assert(cuffs[c]);
	}
	if (!strcmp(argv[2], "PhelicopterZ")) {
		assert(lists == 3); /* Body and two animated rotors. */
		int pilot = 0;
		for (int i = 0; i < s_nswap; i++) {
			Gfx *wrapper = s_swap[i].ours;
			if (wrapper == s_blank)
				continue;
			Gfx *body = (void *)wrapper[1].words.w1;
			if ((body[0].words.w0 >> 24) == (G_DL & 255) && (body[1].words.w0 >> 24) == (G_DL & 255))
				pilot++;
		}
		assert(pilot == 1);
	}
	if (!strcmp(argv[2], "PnintendologoZ")) {
        assert(mesh->nativeChrome && lists > 0);
        for (int i = 0; i < s_nswap; i++) {
            if (s_swap[i].ours == s_blank) continue;
            Gfx *wrapper = s_swap[i].ours;
            Gfx *list = (void *)wrapper[1].words.w1;
            int generated = 0, textured = 0, vertices = 0;
            for (Gfx *g = list; (g->words.w0 >> 24) != (G_ENDDL & 255); g++) {
                unsigned op = g->words.w0 >> 24;
                textured |= op == (G_SETTIMG & 255);
                generated |= op == (G_SETGEOMETRYMODE & 255) && (g->words.w1 & G_TEXTURE_GEN);
                if (op == (G_VTX & 255)) {
                    Vtx *v = (void *)g->words.w1;
                    unsigned count = (g->words.w0 & 0xffff) / sizeof(Vtx);
                    for (unsigned j = 0; j < count; j++) {
                        assert(v[j].n.a == 255);
                        assert(abs(v[j].n.n[0]) + abs(v[j].n.n[1]) + abs(v[j].n.n[2]) > 100);
                    }
                    vertices += count;
                }
            }
            assert(generated && textured && vertices == mesh->ntris * 3);
        }
		for (int t = 0; t < mesh->ntris; t++)
			for (int k = 0; k < 3; k++) assert(mesh->tris[t].rgba[k * 4 + 3] == 255);
	}
	/* Surface's dish (#218): fitted to its truss (matrix 1, no root list),
	 * the truss on matrix 1 and the dish once on matrix 2, its switch list
	 * blank - not all of it 3927 too high on the dish's matrix, twice */
	if (!strcmp(argv[2], "PsevdishZ")) {
		int onMatrix[3] = {0};
		for (int i = 0; i < s_nswap; i++)
			if (s_swap[i].ours != s_blank) {
				int m = nodeMatrix(s_swap[i].node);
				assert(m >= 0 && m < 3);
				onMatrix[m]++;
			}
		printf("DISH lists on matrices 0/1/2: %d %d %d\n", onMatrix[0], onMatrix[1], onMatrix[2]);
		assert(onMatrix[0] == 0 && onMatrix[1] == 1 && onMatrix[2] == 1);
	}
	/* The CCTV: Bean's mount (SKEL_TOP) on the mount's matrix, the crumpled
	 * list, and its camera (SKEL_CAM) on the camera's body list - not the whole
	 * camera on the camera's matrix, the bracket turning with it (2026-10-30).
	 * Its mount is then its own wreck and needs no guest. */
	if (!strcmp(argv[2], "PcctvZ")) {
		int onMatrix[2] = {0};
		for (int i = 0; i < s_nswap; i++)
			if (s_swap[i].ours != s_blank) {
				int m = nodeMatrix(s_swap[i].node);
				assert(m >= 0 && m < 2 && !s_swap[i].wreckGuest && !listToggled(&header, s_swap[i].node));
				onMatrix[m]++;
			}
		printf("CCTV lists on matrices 0/1: %d %d\n", onMatrix[0], onMatrix[1]);
		assert(onMatrix[0] == 1 && onMatrix[1] == 1 && s_swap[0].node == firstCollisionList(&header));
	}
	/* A prop whose crumpled list (objDeform's, the first collision list) Bean
	 * draws in another: that list follows every list it draws for, and takes
	 * the crumpling where its vertices lie on the crumpled one. The CCTV
	 * (v0.5.14-test.16): Bean's camera is in its body's list; the mount
	 * crumples and the camera, nearest its own body, stays. Not its lens's
	 * list, under the switch the broken glass turns off (test.17). */
	for (int i = 0; i < s_nswap; i++) {
		struct beanSwap *host = &s_swap[i];
		Vertex *hv;
		int hc, type;
		Gfx *list;
		if (!host->wreckGuest)
			continue;
		assert(host->wreckGuest->ours == s_blank && host->wreckGuest->node == firstCollisionList(&header));
		assert(host->nwreckSources >= 2 && host->wreckSources[0].node == host->wreckGuest->node);
		dlVerts(host->node, &hv, &hc, &type, &list);
		struct beanScorch *sc = beanScorchMap(host, hc > 0 ? hv : NULL, hc);
		assert(sc);
		int onCrumpled = 0;
		for (int v = 0; v < host->emittedVerts; v++)
			onCrumpled += sc->source[v] == 0;
		/* the triangles a wreck keeps: those wholly on the crumpled list
		 * (gevrBeanScorchedGdl folds the rest, as the cartridge cuts them) */
		int kept = 0;
		for (int t = 0; t + 2 < host->emittedVerts; t += 3)
			kept += (sc->source[t] == 0) + (sc->source[t + 1] == 0) + (sc->source[t + 2] == 0) == 3;
		printf("WRECKGUEST %s %d of %d vertices follow the crumpled list, %d lists followed, %d of %d triangles kept\n",
		       argv[2], onCrumpled, host->emittedVerts, host->nwreckSources, kept, host->emittedVerts / 3);
		fflush(stdout);
	}
	combinedBodyCheck(&header,mesh,kind,fitForName(argv[2]));
	floatingHandCheck(&header, mesh, kind, argv[2]);
	/* the batched layout leaves the same triangles out */
	free(s_ownNeckOff);
	s_ownNeckOff = NULL;
	s_ownNeckMesh = NULL;
	s_ownNeckBody = 0;
	if (kind != BEAN_GUN)
		gevrBeanMeshFree(mesh);
	gevrBeanReset();
	free(native);
	return 0;
}
/* no Community Edition overlay in these fixtures (gevr_bean_ce.c) */
const char *gevrBeanCeRoot(void) { return 0; }
