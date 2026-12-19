/* The first-person Bean glove uses the N64 hand's open shell. Its denser
 * rim needs its own stitches, and its added faces use the existing atlas.
 * The generator transfers the sculpted N64 fingers to the Bean rim.
 *
 * The watch laser's and the detonator's pressing hand (new/gun/trigger, the
 * one picture skinned to SKEL_FINGER: gevr_bean.c pressHand(), and Floating
 * arms' pointing hand) arrives in three pieces. Draws 71-80 supply all 594
 * triangles. Two curled fingers have no connection to the palm, even in
 * bind pose. Join them and fair the three rims before attaching the new
 * faces. Each corner inherits its own anchor's skin weights. */
struct beanHandPoint {
	uint16_t corner;       /* triangle/corner ordinal within the glove atlas */
	int16_t offset[3];     /* 1/16 Bean unit, zero on the original rim */
};
struct beanHandVertex {
	uint16_t point, u, v;  /* atlas coordinates in units of 1/32768, V down */
	uint8_t shade;
};
struct beanPressUV {
	uint16_t corner, u, v;
};
struct beanHandPatch {
	int gloveTris;
	uint32_t fingerprint;
	const struct beanHandPoint *points;
	const struct beanHandVertex *vertices;
	const uint16_t (*faces)[3];
	int nfaces;
	int pressing;
};

#include "gevr_bean_handpatch_data.inc.h"

static int beanGunHandTexture(const struct gevrBeanMesh *mesh, int tex)
{
	return tex >= 0 && tex < mesh->ntex && mesh->texW[tex] == 512 && mesh->texH[tex] == 511;
}

static uint32_t beanHandHash(uint32_t hash, const float *values, int count, float scale)
{
	for (int i = 0; i < count; i++)
		hash = (hash ^ (uint32_t)lroundf(values[i] * scale)) * 16777619u;
	return hash;
}

static void beanPatchHandAtlas(struct gevrBeanMesh *mesh, int tex)
{
	/* Check the decoded vertex order and UV layout before following any
	 * corner reference. A different CAFF can use the same size atlas. */
	int glove[BEAN_HAND_MAX_TRIS], count = 0;
	uint32_t hash = 2166136261u;
	for (int i = 0; i < mesh->ntris; i++) {
		const struct gevrBeanTri *t = &mesh->tris[i];
		if (t->tex != tex)
			continue;
		if (count == BEAN_HAND_MAX_TRIS)
			return;
		glove[count++] = i;
		hash = beanHandHash(hash, t->p, 9, 16.0f);
		hash = beanHandHash(hash, t->uv, 6, 32768.0f);
	}
	const struct beanHandPatch *patch = NULL;
	for (size_t i = 0; i < sizeof(s_beanHandPatches) / sizeof(s_beanHandPatches[0]); i++) {
		if (s_beanHandPatches[i].gloveTris == count && s_beanHandPatches[i].fingerprint == hash) {
			patch = &s_beanHandPatches[i];
			break;
		}
	}
	if (!patch)
		return;

	const int total = mesh->ntris + patch->nfaces;
	if (total > mesh->tricaps) {
		struct gevrBeanTri *grown = realloc(mesh->tris, (size_t)total * sizeof(*grown));
		if (!grown)
			return;
		mesh->tris = grown;
		mesh->tricaps = total;
	}
	if (patch->pressing) {
		/* Keep the outer knuckle and its stitches on skin, clear of
		 * the adjacent non-skin island. The release stores V upward. */
		const struct beanPressUV *fix = &s_beanPressKnuckle;
		float *uv = mesh->tris[glove[fix->corner / 3]].uv + 2 * (fix->corner % 3);
		uv[0] = fix->u / 32768.0f;
		uv[1] = 1.0f - fix->v / 32768.0f;
		for (size_t i = 0; i < sizeof(s_beanPressOffsets) / sizeof(s_beanPressOffsets[0]); i++) {
			const struct beanHandPoint *move = &s_beanPressOffsets[i];
			float *p = mesh->tris[glove[move->corner / 3]].p + 3 * (move->corner % 3);
			for (int k = 0; k < 3; k++)
				p[k] += move->offset[k] / 16.0f;
		}
	}
	for (int i = 0; i < patch->nfaces; i++) {
		struct gevrBeanTri *t = &mesh->tris[mesh->ntris++];
		const int first = patch->vertices[patch->faces[i][0]].point;
		*t = mesh->tris[glove[patch->pressing ? patch->points[first].corner / 3 : 0]];
		for (int c = 0; c < 3; c++) {
			const struct beanHandVertex *v = &patch->vertices[patch->faces[i][c]];
			const struct beanHandPoint *point = &patch->points[v->point];
			const struct gevrBeanTri *anchor = &mesh->tris[glove[point->corner / 3]];
			const int from = point->corner % 3;
			if (patch->pressing) {
				memcpy(t->bone + c * 4, anchor->bone + from * 4, 4);
				memcpy(t->weight + c * 4, anchor->weight + from * 4, 4);
			}
			int onRim = patch->pressing || !(point->offset[0] || point->offset[1] || point->offset[2]);
			for (int k = 0; k < 3; k++) {
				t->p[c * 3 + k] = anchor->p[from * 3 + k] + point->offset[k] / 16.0f;
				t->n[c * 3 + k] = anchor->n[from * 3 + k];
				const int shade = anchor->rgba[from * 4 + k];
				t->rgba[c * 4 + k] = (onRim ? shade : (shade + 164) / 2) * v->shade / 255;
			}
			t->uv[c * 2] = v->u / 32768.0f;
			t->uv[c * 2 + 1] = -v->v / 32768.0f;
		}
	}
}

/* Every patched atlas: the gun glove (the gun's one 512x511 picture) and the
 * pressing hand. A picture is a candidate when its triangle count is a patch's;
 * the fingerprint decides. */
static void beanPatchGunHand(struct gevrBeanMesh *mesh)
{
	int glove = -1;
	for (int i = 0; i < mesh->ntex; i++) {
		if (!beanGunHandTexture(mesh, i))
			continue;
		if (glove >= 0)
			return;   /* two gloves: neither is the one the patch was made on */
		glove = i;
	}
	for (int i = 0; i < mesh->ntex && i < 256; i++) {
		int count = 0, wanted = 0;
		if (!mesh->standin[i])
			continue;
		for (int t = 0; t < mesh->ntris; t++)
			count += mesh->tris[t].tex == i;
		for (size_t p = 0; p < sizeof(s_beanHandPatches) / sizeof(s_beanHandPatches[0]); p++)
			wanted |= s_beanHandPatches[p].gloveTris == count;
		if (wanted)
			beanPatchHandAtlas(mesh, i);
	}
}
