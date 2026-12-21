/*
 * Project Bean CAFF -> triangles. Characters, guns, props, rooms and skies
 * all come through here. The display lists are built by gevr_bean.c.
 */

#include "gevr_bean_log.h"

#include "gevr_bean_int.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_DRAWS 8192
#define MAX_BONES 64
#define MAX_IBS   4096
#define MAX_INST  256
#define MAX_TEX   256

/*
 * A level's front-load (boss.c gevrBeanFrontLoad, #269): a hook that draws a
 * loading screen between steps (port/vr/gevr_loading.cpp). progress 0..1 moves the bar, < 0 only
 * keeps it moving, > 1 ends it. Nothing is drawn outside a front-load.
 */
static void (*s_beanLoadingHook)(float progress);
static int s_beanLoading;
void gevrBeanSetLoadingHook(void (*hook)(float progress)) { s_beanLoadingHook = hook; }
void gevrBeanLoadingTick(float progress) { if (s_beanLoading) s_beanLoadingHook(progress); }
void gevrBeanLoadingBegin(void) { s_beanLoading = s_beanLoadingHook != NULL; gevrBeanLoadingTick(0.0f); }
void gevrBeanLoadingEnd(void) { gevrBeanLoadingTick(1.0f); s_beanLoading = 0; }

#include "gevr_bean_cache.inc.h"

const char *gevrBeanCacheStamp = NULL;   /* main.c: the build id; NULL keeps the cache off */
const char *gevrBeanCacheDir = NULL;     /* main.c: $S/gevr_cache */

/* The level passes' results: the triangles (reflections by slot), the cast
 * shadows' flag and the cut-outs' clamps */
struct beanLevelCache {
	int32_t ntris, shadows;
	uint8_t texClamp[256];
	float texClampBase[256][2];
};

static int beanCacheLevelApply(struct gevrBeanMesh *mesh, const char *source, uint64_t key)
{
	size_t size = 0;
	uint8_t *blob = (uint8_t *)beanCacheRead(source, "passes", key, &size);
	struct beanLevelCache head;
	struct gevrBeanTri *tris;
	if (!blob)
		return 0;
	if (size < sizeof(head)) {
		free(blob);
		return 0;
	}
	memcpy(&head, blob, sizeof(head));
	if (head.ntris <= 0 || size != sizeof(head) + (size_t)head.ntris * sizeof(struct gevrBeanTri)) {
		free(blob);
		return 0;
	}
	tris = (struct gevrBeanTri *)malloc((size_t)head.ntris * sizeof(*tris));
	if (!tris) {
		free(blob);
		return 0;
	}
	memcpy(tris, blob + sizeof(head), (size_t)head.ntris * sizeof(*tris));
	free(blob);
	for (int i = 0; i < head.ntris; i++) {
		const intptr_t r = (intptr_t)tris[i].reflection;
		if (r < 0 || r > 256 || (r > 0 && !mesh->reflection[r - 1])) {
			free(tris);
			return 0;
		}
		tris[i].reflection = r ? mesh->reflection[r - 1] : NULL;
	}
	free(mesh->tris);
	mesh->tris = tris;
	mesh->ntris = head.ntris;
	mesh->tricaps = head.ntris;
	mesh->shadows = head.shadows;
	memcpy(mesh->texClamp, head.texClamp, sizeof(head.texClamp));
	memcpy(mesh->texClampBase, head.texClampBase, sizeof(head.texClampBase));
	return 1;
}

static void beanCacheLevelStore(const struct gevrBeanMesh *mesh, const char *source, uint64_t key)
{
	struct beanLevelCache head;
	const size_t size = sizeof(head) + (size_t)mesh->ntris * sizeof(struct gevrBeanTri);
	uint8_t *blob;
	if (mesh->ntris <= 0)
		return;
	blob = (uint8_t *)malloc(size);
	if (!blob)
		return;
	memset(&head, 0, sizeof(head));
	head.ntris = mesh->ntris;
	head.shadows = mesh->shadows;
	memcpy(head.texClamp, mesh->texClamp, sizeof(head.texClamp));
	memcpy(head.texClampBase, mesh->texClampBase, sizeof(head.texClampBase));
	memcpy(blob, &head, sizeof(head));
	struct gevrBeanTri *tris = (struct gevrBeanTri *)(blob + sizeof(head));
	memcpy(tris, mesh->tris, (size_t)mesh->ntris * sizeof(*tris));
	for (int i = 0; i < mesh->ntris; i++) {
		const int r = beanCacheReflection(mesh, tris[i].reflection);
		if (r < 0) {   /* a picture this mesh does not hold: not kept */
			free(blob);
			return;
		}
		tris[i].reflection = (const void *)(intptr_t)r;
	}
	beanCacheWrite(source, "passes", key, blob, size);
	free(blob);
}
#define MAX_TRIS  500000

struct beanDraw {
	uint32_t vb, tex, prim, count, ib, vs, masktex, matpc;
	uint8_t maskslot;
    uint32_t reflectSpot,reflectLand; uint8_t reflectAmount[4],reflectionDiffuse,reflectionAlphaBase; uint32_t reflectionColour;
	int16_t inst;
	uint8_t blend, alpha, alphatest, terrainBlend, tree, ownmat;
	uint8_t scratch;   /* its material lays the glass map over it: a pane, never a stencil */
	uint8_t repaint;   /* 1 + its s_repaints[] row: another picture, laid from the position */
	uint8_t alpharef;  /* its alpha test's reference (render state 0x64), 0 for none set */
	uint8_t pal[GEVR_BEAN_MAXPAL];
	uint8_t numpal;
	uint32_t colour;
	int8_t cuff;
	int8_t piece;   /* record 0x30's fourth word, -1 for a 0x01 draw (DAB beandraw.piece) */
	uint8_t headsec; /* drawn in the 0x17 section of kind 0: a body file's head and neck */
};

/*
 * DAB gebean.c fpDrawIsCard(): in a first-person gun file a draw of piece 0
 * is one of the release's flash cards, which it draws only for the frame of a
 * shot - the ZMG's streaks on SKEL_TOP as well as the cards on the muzzle - so
 * it is the flash with whatever hangs off the muzzle's bones. Drawn as part of
 * the gun it was always lit: the RC-P90's cards on SKEL_TOP, the Automatic
 * Shotgun's on the muzzle and SKEL_TOP together, which the bone test alone
 * misses. DAB's fpRows (the 25 GoldenEye guns), with the gold and silver PP7
 * this port maps to files of their own; not the gadgets, whose piece 0 is
 * their body (the taser, the controller) or the trigger hand's cuffs.
 */
static int fpGunFile(const char *source)
{
	static const char *const files[] = {
		"ppk", "ppksilenced", "tt33", "skorpion", "ak47", "uzi", "mp5k", "mp5ksilenced", "spectre", "m16",
		"fnp90", "shotgun", "automaticshotgun", "sniperrifle", "ruger", "goldengun", "laser", "grenadelauncher",
		"rocketlauncher", "knife", "throwingknife", "grenade", "timedmine", "proximitymine", "remotemine",
		"goldppk", "silverppk",
	};
	for (unsigned i = 0; i < sizeof(files) / sizeof(files[0]); i++) {
		char folder[48];
		snprintf(folder, sizeof(folder), "/gun/%s/", files[i]);
		if (strstr(source, folder))
			return 1;
	}
	return 0;
}

/*
 * DAB gebean.c fpMends[] and fpMendVertex() (port/licenses/dabs-mod.txt):
 * pieces of the release's first-person guns modelled out of line, moved back
 * where GoldenEye's own model has them. Each is the release's vertices past
 * zmin along the barrel and above ymin, in the file's own units, moved dx
 * across. The KF7's front sight ring stands 26 units left of the barrel's
 * middle (its ring centred at x -24.1 over a barrel centred at 2.2), so at the
 * sights the post leant off the bore: "crooked ironsight". GoldenEye's own KF7
 * has its post on the bore's line to within half a unit.
 */
static const struct { const char *gun; float zmin, ymin, dx; } s_fpMends[] = {
	{ "ak47", 2950.0f, 150.0f, 26.3f },
};

static int fpMendOf(const char *source)
{
	for (unsigned i = 0; i < sizeof(s_fpMends) / sizeof(s_fpMends[0]); i++) {
		char folder[48];
		snprintf(folder, sizeof(folder), "/gun/%s/", s_fpMends[i].gun);
		if (strstr(source, folder))
			return (int)i;
	}
	return -1;
}

/* path names .../new/prop/NAME/default.bin (below) */
static int sourceIs(const char *path, const char *source);

/*
 * DAB gebean.c beanRepaints[], beanRepaintDraws(), beanRepaintUv()
 * (port/licenses/dabs-mod.txt): pictures the release's HD props wear that do
 * not fit them, swapped for another of the same file's and laid again from
 * the vertex position, a repeat every unit of the file's own units from origin
 * (x or z across by the face's normal, y up; UVs in repeats).
 *
 * - cryptdoor1b, the 200x100 block under Egyptian's hieroglyph slab: its
 *   front and back carry a 512x512 photograph of an Akhenaten relief at UV
 *   0..1, the whole square squashed into the 2:1 face, which read as a strip
 *   of carved wood under the door. On the cartridge the block wears the wall's
 *   sandstone. The block-stone picture its sides already wear, at the sides'
 *   own 75 units a repeat up the face and square texels across it.
 */
static const struct {
	const char *source, *oldpic, *newpic;
	float unit, origin[2];
} s_repaints[] = {
	{ "new/prop/cryptdoor1b", "_0x01460E75", "_0x08A255B5", 75.0f, { 2750.0f, 400.0f } },
};

static void repaintDraws(struct beanDraw *draws, int ndraws, const char *source, const struct gevrCaff *c,
                         const int *texfile, int ntex)
{
	for (unsigned k = 0; k < sizeof(s_repaints) / sizeof(s_repaints[0]); k++) {
		int from = -1, to = -1;
		if (!sourceIs(source, s_repaints[k].source))
			continue;
		for (int t = 0; t < ntex; t++) {
			const char *name = gevrCaffAssetName(c, c->files[texfile[t]].asset);
			if (!name)
				continue;
			if (!strncmp(name, s_repaints[k].oldpic, strlen(s_repaints[k].oldpic)))
				from = t;
			else if (!strncmp(name, s_repaints[k].newpic, strlen(s_repaints[k].newpic)))
				to = t;
		}
		if (from < 0 || to < 0) {
			GEVR_BEAN_LOG("gevr bean: %s: repaint %s -> %s: picture not in the file\n", source, s_repaints[k].oldpic,
			              s_repaints[k].newpic);
			continue;
		}
		int n = 0;
		for (int i = 0; i < ndraws; i++)
			if (draws[i].tex == (uint32_t)from) {
				draws[i].tex = (uint32_t)to;
				draws[i].repaint = (uint8_t)(k + 1);
				n++;
			}
		GEVR_BEAN_LOG("gevr bean: %s: %d draws repainted %s -> %s\n", source, n, s_repaints[k].oldpic,
		              s_repaints[k].newpic);
	}
}

static void repaintUv(int repaint, const float pos[3], const float nrm[3], float uv[2])
{
	const int k = repaint - 1;
	const float across = fabsf(nrm[0]) > fabsf(nrm[2]) ? pos[2] : pos[0];
	uv[0] = (across - s_repaints[k].origin[0]) / s_repaints[k].unit;
	uv[1] = (pos[1] - s_repaints[k].origin[1]) / s_repaints[k].unit;
}

/*
 * DAB gebean.c beanVertexColourFixes[] and beanFixVertexColour(): vertex
 * colours the release's HD props got wrong, mended where the release's own
 * colour is still there (the Community Edition's copy already carries the
 * mended one, and is left alone). By file, vertex buffer (its .gpu offset) and
 * vertex range, checked against GoldenEye's own:
 *
 * - doorprison1, Bunker 2's cell door: every vertex white where GoldenEye's
 *   are dark grey, so the door stood out bright against the dark bars of the
 *   cells either side; the Community Edition's greys, a step lighter for the
 *   HD texture.
 * - woodentable1: its legs opaque black in the HD file and in GoldenEye's own;
 *   the Community Edition's dark grey keeps them dark.
 * - cryptdoor1b: its two end faces are baked dark (10% and 35%) for Egyptian,
 *   where the block sits in the wall. Temple's six doors are the same model
 *   squashed across that axis, so those ends are the doors' big faces - near
 *   black on one side and dim on the other ("lit wrong on certain sides").
 *   They take the release's front's mean colour.
 */
static const struct {
	const char *source;
	uint32_t vboff;
	uint16_t first, last;
	uint32_t old, fix;
} s_colourFixes[] = {
	{ "new/prop/doorprison1", 0, 0, 5, 0xffffffffu, 0xff4a4a4au },
	{ "new/prop/doorprison1", 0, 6, 7, 0xffffffffu, 0xff666666u },
	{ "new/prop/doorprison1", 0, 8, 9, 0xffffffffu, 0xff4a4a4au },
	{ "new/prop/doorprison1", 0, 10, 11, 0xffffffffu, 0xff666666u },
	{ "new/prop/woodentable1", 0, 0, 67, 0xff000000u, 0xff292929u },
	{ "new/prop/cryptdoor1b", 0, 12, 15, 0xff584a3bu, 0xffab9173u },
	{ "new/prop/cryptdoor1b", 0, 20, 23, 0xff191510u, 0xffab9173u },
};

static int colourFixesFor(const char *source)
{
	for (unsigned i = 0; i < sizeof(s_colourFixes) / sizeof(s_colourFixes[0]); i++)
		if (sourceIs(source, s_colourFixes[i].source))
			return 1;
	return 0;
}

static uint32_t fixVertexColour(const char *source, uint32_t vboff, uint32_t vi, uint32_t argb)
{
	for (unsigned i = 0; i < sizeof(s_colourFixes) / sizeof(s_colourFixes[0]); i++)
		if (s_colourFixes[i].vboff == vboff && vi >= s_colourFixes[i].first && vi <= s_colourFixes[i].last &&
		    argb == s_colourFixes[i].old && sourceIs(source, s_colourFixes[i].source))
			return s_colourFixes[i].fix;
	return argb;
}

/*
 * DAB gebean.c beanVertexUvFixes, beanFixVertexUv() (port/licenses/dabs-mod.txt):
 * UVs the release got wrong, mended where its own UV is still there (the
 * Community Edition's copy carries the mended one). By file, vertex buffer
 * (.gpu offset) and vertex; UVs raw, as the file has them. stool1: the seat's
 * rim quad (vertices 40-43) stops 3% short of its strip of the picture at one
 * end and runs a 32nd past it at the other, so a band of the wrong texels
 * showed round the seat's edge.
 */
static const struct {
	const char *source;
	uint32_t vboff;
	uint16_t vi;
	int16_t old[2], fix[2];
} s_uvFixes[] = {
	{ "new/prop/stool1", 0, 40, { -8191, 15455 }, { -7936, 16384 } },
	{ "new/prop/stool1", 0, 41, { 0, 15455 }, { 0, 16384 } },
	{ "new/prop/stool1", 0, 42, { 0, 8191 }, { 0, 8192 } },
	{ "new/prop/stool1", 0, 43, { -8192, 8192 }, { -7936, 8192 } },
};

static int uvFixesFor(const char *source)
{
	for (unsigned i = 0; i < sizeof(s_uvFixes) / sizeof(s_uvFixes[0]); i++)
		if (sourceIs(source, s_uvFixes[i].source))
			return 1;
	return 0;
}

static int fixVertexUv(const char *source, uint32_t vboff, uint32_t vi, float uvscale, float uv[2])
{
	for (unsigned i = 0; i < sizeof(s_uvFixes) / sizeof(s_uvFixes[0]); i++)
		if (s_uvFixes[i].vboff == vboff && s_uvFixes[i].vi == vi &&
		    (int32_t)floorf(uv[0] * uvscale + 0.5f) == s_uvFixes[i].old[0] &&
		    (int32_t)floorf(uv[1] * uvscale + 0.5f) == s_uvFixes[i].old[1] && sourceIs(source, s_uvFixes[i].source)) {
			uv[0] = s_uvFixes[i].fix[0] / uvscale;
			uv[1] = s_uvFixes[i].fix[1] / uvscale;
			return 1;
		}
	return 0;
}

/*
 * DAB fpTint, beanShadeTint() and beanGoldPicture(): the Golden Gun's two
 * pictures are a near-white scratch and shine map, which its shader lays under
 * a gold reflection map on a second sampler (c12 1.77, c14 -0.77); one sampler
 * drew it white. Its vertices take the gold, lit by their normals, and in first
 * person the map is added as its reflection; the pickup takes the tint alone.
 * The gold and silver PP7s carry the same material (no row of DAB's: DAB draws
 * neither), so they take the same in their own metal.
 */
struct beanMetal {
	const char *folder;
	uint32_t tint;
	float hue[3];
};
static const struct beanMetal s_metals[] = {
	{ "/gun/goldengun/", 0xfff0c86eu, { 1.25f, 1.05f, 0.45f } },
	{ "/prop/chrgolden/", 0xfff0c86eu, { 1.25f, 1.05f, 0.45f } },
	{ "/gun/goldppk/", 0xfff0c86eu, { 1.25f, 1.05f, 0.45f } },
	{ "/gun/silverppk/", 0xffd8d8d8u, { 1.0f, 1.0f, 1.0f } },
};

static const struct beanMetal *beanMetalOf(const char *source)
{
	for (unsigned i = 0; i < sizeof(s_metals) / sizeof(s_metals[0]); i++)
		if (strstr(source, s_metals[i].folder))
			return &s_metals[i];
	return NULL;
}

/* DAB beanShadeTint(): a tinted gun's colour lit by its normal from light -
 * a flat tint read as matte paint (ambient 0.5, diffuse 0.45, a d^8 shine) */
static uint32_t beanShadeTint(uint32_t argb, const float *nrm, const float *light)
{
	const float len = sqrtf(nrm[0] * nrm[0] + nrm[1] * nrm[1] + nrm[2] * nrm[2]);
	float d = len > 0.0f ? (nrm[0] * light[0] + nrm[1] * light[1] + nrm[2] * light[2]) / len : 0.0f;
	uint32_t out = argb & 0xff000000u;
	d = d < 0.0f ? 0.0f : d;
	const float d2 = d * d, shade = 0.5f + 0.45f * d + 0.4f * d2 * d2 * d2 * d2;
	for (int shift = 16; shift >= 0; shift -= 8) {
		const float c = ((argb >> shift) & 0xff) * shade;
		out |= (uint32_t)(c > 255.0f ? 255.0f : c) << shift;
	}
	return out;
}

/*
 * DAB gebean.c beanFixLettering() (port/licenses/dabs-mod.txt): the
 * release's first-person guns are mostly symmetric and paint both sides from
 * one picture, the far side's triangles the near side's mirrored on the same
 * texels, so their lettering reads backwards on one side. In the headset a
 * gun is turned over in the hand and both are seen. Each patch below is where
 * a piece of lettering lies in its picture (u across, v down), DAB's, found
 * by eye in the release's textures; a triangle over one whose picture is laid
 * the other way round from its surface (the mirrored side) draws from a copy
 * of the picture with each patch turned over along u, the gun's length. A
 * dual-wielded left gun is mirrored whole by GoldenEye (MIRROR_DUAL), which
 * no picture can undo.
 */
struct beanLettering {
	const char *gun;   /* the folder under gun/ */
	int tex;           /* the model's picture index */
	float patch[4];    /* u0, v0, u1, v1 */
};
static const struct beanLettering s_lettering[] = {
	/* "Ракетно-картофельная пусковая установка", "сброс горячий", "оптический прицел" */
	{ "rocketlauncher", 1, { 0.330f, 0.600f, 0.520f, 0.710f } },
	{ "rocketlauncher", 2, { 0.215f, 0.150f, 0.410f, 0.185f } },
	{ "rocketlauncher", 2, { 0.400f, 0.855f, 0.795f, 0.905f } },
	/* "P90 cal 5.7x28", and "P90 - 50 ROUND MAGAZINE" on the magazine */
	{ "fnp90", 5, { 0.160f, 0.520f, 0.510f, 0.590f } },
	{ "fnp90", 6, { 0.310f, 0.460f, 0.730f, 0.530f } },
	/* "KLOBB" */
	{ "skorpion", 0, { 0.650f, 0.460f, 0.760f, 0.520f } },
	/* the scope's maker's plate (not its rings' numbers, which run round it) */
	{ "sniperrifle", 0, { 0.310f, 0.670f, 0.410f, 0.720f } },
	/* the AR33's receiver: maker, selector, serial block */
	{ "m16", 1, { 0.510f, 0.560f, 0.850f, 0.625f } },
	{ "m16", 1, { 0.120f, 0.570f, 0.260f, 0.800f } },
	/* the Phantom's slide */
	{ "spectre", 5, { 0.330f, 0.205f, 0.820f, 0.240f } },
	/* the D5K's receiver serial */
	{ "mp5k", 5, { 0.170f, 0.005f, 0.310f, 0.040f } },
	{ "mp5ksilenced", 5, { 0.170f, 0.005f, 0.310f, 0.040f } },
};

/* the picture laid on a triangle the other way round from its surface: the
 * mirrored half of a mirrored gun (DAB beanTriFacesBack()) */
static int letteringFacesBack(const struct gevrBeanTri *t)
{
	float e1[3], e2[3], g[3], d = 0.0f;
	for (int k = 0; k < 3; k++) {
		e1[k] = t->p[3 + k] - t->p[k];
		e2[k] = t->p[6 + k] - t->p[k];
	}
	g[0] = e1[1] * e2[2] - e1[2] * e2[1];
	g[1] = e1[2] * e2[0] - e1[0] * e2[2];
	g[2] = e1[0] * e2[1] - e1[1] * e2[0];
	for (int k = 0; k < 3; k++)
		d += g[k] * (t->n[k] + t->n[3 + k] + t->n[6 + k]);
	const float s = (t->uv[2] - t->uv[0]) * (t->uv[5] - t->uv[1]) - (t->uv[4] - t->uv[0]) * (t->uv[3] - t->uv[1]);
	return s != 0.0f && d != 0.0f && (s > 0.0f) == (d > 0.0f);
}

/* a triangle's corners in the picture on a patch, in the repeat its middle is in */
static int letteringOnPatch(const struct gevrBeanTri *t, const float patch[4])
{
	float lo[2] = { 1e30f, 1e30f }, hi[2] = { -1e30f, -1e30f }, mid[2];
	for (int a = 0; a < 2; a++)
		mid[a] = floorf((t->uv[a] + t->uv[2 + a] + t->uv[4 + a]) / 3.0f);
	for (int k = 0; k < 3; k++)
		for (int a = 0; a < 2; a++) {
			const float c = t->uv[k * 2 + a] - mid[a];
			if (c < lo[a]) lo[a] = c;
			if (c > hi[a]) hi[a] = c;
		}
	return hi[0] > patch[0] && lo[0] < patch[2] && hi[1] > patch[1] && lo[1] < patch[3];
}

static void fixLettering(struct gevrBeanMesh *mesh, const char *source)
{
	char folder[48];
	for (int tex = 0; tex < mesh->ntex && mesh->ntex < 256; tex++) {
		float patches[8][4];
		int npatch = 0, count = 0;
		for (unsigned i = 0; i < sizeof(s_lettering) / sizeof(s_lettering[0]) && npatch < 8; i++) {
			snprintf(folder, sizeof(folder), "/gun/%s/", s_lettering[i].gun);
			if (s_lettering[i].tex == tex && strstr(source, folder))
				memcpy(patches[npatch++], s_lettering[i].patch, sizeof(patches[0]));
		}
		if (!npatch || !mesh->standin[tex])
			continue;
		const int turned = mesh->ntex;
		for (int t = 0; t < mesh->ntris; t++) {
			struct gevrBeanTri *tri = &mesh->tris[t];
			if (tri->tex != tex || !letteringFacesBack(tri))
				continue;
			for (int k = 0; k < npatch; k++)
				if (letteringOnPatch(tri, patches[k])) {
					tri->tex = (int16_t)turned;
					count++;
					break;
				}
		}
		if (!count)
			continue;
		char key[160];
		snprintf(key, sizeof(key), "%s:%d:lettering", source, tex);
		const void *standin = gevrBeanTexTurnPatches(mesh->standin[tex], key, (const float (*)[4])patches, npatch);
		if (!standin) {
			for (int t = 0; t < mesh->ntris; t++)
				if (mesh->tris[t].tex == turned)
					mesh->tris[t].tex = (int16_t)tex;
			continue;
		}
		mesh->standin[turned] = standin;
		mesh->texW[turned] = mesh->texW[tex];
		mesh->texH[turned] = mesh->texH[tex];
		mesh->texCut[turned] = mesh->texCut[tex];
		mesh->texClamp[turned] = mesh->texClamp[tex];
		memcpy(mesh->texClampBase[turned], mesh->texClampBase[tex], sizeof(mesh->texClampBase[0]));
		mesh->ntex++;
		GEVR_BEAN_LOG("gevr bean: %s: %d triangles of the mirrored side's lettering on picture %d turned round\n",
		              source, count, tex);
	}
}


struct beanIb {
	uint32_t obj, off, size, width;
};

struct beanVb {
	uint32_t stride, off, count;
	int col28, uv20;
};

static uint32_t be32(const uint8_t *p)
{
	return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

static uint32_t be16(const uint8_t *p)
{
	return ((uint32_t)p[0] << 8) | p[1];
}

static float bef(const uint8_t *p)
{
	uint32_t w = be32(p);
	float f;
	memcpy(&f, &w, sizeof(f));
	return f;
}

static int fits(uint64_t ofs, uint64_t n, uint64_t size)
{
	return n <= size && ofs <= size - n;
}

static const char *const s_skelName[GEVR_BEAN_SK_COUNT] = {
	"SKEL_BASE", "SKEL_BACK", "SKEL_NECK", "SKEL_POSITION",
	"SKEL_LF_SHOULDER", "SKEL_LF_ELBOW", "SKEL_LF_WRIST",
	"SKEL_RT_SHOULDER", "SKEL_RT_ELBOW", "SKEL_RT_WRIST",
	"SKEL_LF_HIP", "SKEL_LF_KNEE", "SKEL_LF_ANKLE",
	"SKEL_RT_HIP", "SKEL_RT_KNEE", "SKEL_RT_ANKLE"
};

static int boneIs(const char *name, const char *joint)
{
	size_t n = strlen(joint);
	if (strncmp(name, joint, n) != 0) {
		return 0;
	}
	if (name[n] == '\0') {
		return 1;
	}
	if (name[n] != '_') {
		return 0;
	}
	for (const char *c = name + n; *c; c++) {
		if (*c != '_' && *c != 'W' && *c != 'P' && *c != 'R' && *c != 'E') {
			return 0;
		}
	}
	return 1;
}

static uint32_t colourArgb(uint32_t abgr)
{
	return (abgr & 0xff00ff00u) | ((abgr >> 16) & 0xffu) | ((abgr & 0xffu) << 16);
}

static void unpackNormal(uint32_t w, float *o)
{
	for (int i = 0; i < 3; i++) {
		int v = (int)((w >> (10 * i)) & 1023u);
		if (v & 512) {
			v -= 1024;
		}
		o[i] = v / 511.0f;
	}
}

static int readVb(const uint8_t *data, uint32_t dlen, const uint8_t *gpu, uint32_t glen,
		uint32_t desc, int uv20file, struct beanVb *vb)
{
	uint32_t size;
	memset(vb, 0, sizeof(*vb));
	if (!fits(desc, 16, dlen)) {
		return 0;
	}
	vb->stride = be32(data + desc);
	vb->off = be32(data + desc + 8);
	size = be32(data + desc + 12);
	if ((vb->stride < 12) || (vb->stride != 12 && vb->stride < 16) || !fits(vb->off, size, glen) || vb->stride == 0) {
		return 0;
	}
	if (vb->stride != 12 && vb->stride != 16 && vb->stride != 20 && vb->stride != 24
			&& vb->stride != 28 && vb->stride != 32 && vb->stride != 36) {
		return 0;
	}
	vb->count = size / vb->stride;
	vb->uv20 = vb->stride == 20 && uv20file;
	if (vb->stride == 28) {
		vb->col28 = 1;
		for (uint32_t i = 0; i < vb->count; i++) {
			if (gpu[vb->off + i * 28 + 24] != 0xff) {
				vb->col28 = 0;
				break;
			}
		}
	}
	return 1;
}

struct beanVtx {
	float pos[3];
	float nrm[3];
	float uv[2];
	int slot[4];
	uint8_t weight[4];
	uint32_t argb;
	int hasuv;
};

static int readVtx(const uint8_t *gpu, const struct beanVb *vb, uint32_t i, float uvscale, int skinned, struct beanVtx *v)
{
	const uint8_t *p;
	uint32_t k;
	if (i >= vb->count) {
		return 0;
	}
	p = gpu + vb->off + i * vb->stride;
	memset(v, 0, sizeof(*v));
	v->weight[0] = 255;
	v->argb = 0xffffffffu;
	v->hasuv = 1;
	for (int j = 0; j < 4; j++) {
		v->slot[j] = -1;
	}
	/* The rigid stride-36 shader fetches FLOAT3 at dword 1, normal at
	 * 4, diffuse UV at 5 and colour at 8. Dword 0 is another UV set.
	 * Skinned stride-36 has a different layout (position at dword 0). */
	uint32_t posoff = !skinned && vb->stride == 36 ? 4 : 0;
	for (int j = 0; j < 3; j++) {
		v->pos[j] = bef(p + posoff + j * 4);
		if (!isfinite(v->pos[j])) return 0;
	}
	if (!skinned && vb->stride >= 28) {
		k = posoff + 12;
		/* DAB's level layout: stride 32 has UV2 at +20, blend at
		 * +24 and the lit colour at +28. UV bytes are not a colour. */
		v->argb = colourArgb(be32(p + (vb->stride == 36 ? 32 : vb->stride == 32 ? 28 : 20)));
		unpackNormal(be32(p + k), v->nrm);
		v->uv[0] = (int16_t)be16(p + k + 4) / uvscale;
		v->uv[1] = (int16_t)be16(p + k + 6) / uvscale;
		return 1;
	}
	switch (vb->stride) {
	case 28:
	case 32:
	case 36:
		for (int j = 0; j < 4; j++) {
			uint32_t s = be16(p + 12 + j * 2);
			v->slot[j] = (s == 0xf000 || s / 3 >= GEVR_BEAN_MAXPAL) ? -1 : (int)(s / 3);
		}
		if (vb->stride == 36) {
			for (int j = 0; j < 4; j++) {
				v->weight[j] = p[23 - j];
			}
			k = 24;
		} else {
			k = 20;
		}
		v->hasuv = !(vb->stride == 28 && vb->col28);
		if (vb->stride != 28 || vb->col28) {
			v->argb = colourArgb(be32(p + vb->stride - 4));
		}
		break;
	case 20:
		k = 12;
		v->hasuv = vb->uv20;
		if (!vb->uv20) {
			v->argb = colourArgb(be32(p + 16));
		}
		break;
	case 16:
		k = 12;
		v->hasuv = 0;
		break;
	case 24:
		k = 12;
		v->argb = colourArgb(be32(p + 20));
		break;
	case 12:
		return 1;
	default:
		return 0;
	}
	unpackNormal(be32(p + k), v->nrm);
	if (v->hasuv && uvscale > 0.0f) {
		v->uv[0] = (int16_t)be16(p + k + 4) / uvscale;
		v->uv[1] = (int16_t)be16(p + k + 6) / uvscale;
	}
	return 1;
}

/*
 * DAB gebean.c beanDrawIsSphereMapped(), beanSphereFrame(), beanSphereUv()
 * (port/licenses/dabs-mod.txt): a draw the release sphere-maps. Its vertices
 * carry no UV (stride 16, or 20 with a colour) and its material has a picture
 * of its own, the round reflection map the shader looks up by the normal as
 * GoldenEye's texgen did: the satellite's blue panels in Silo, the car's
 * windows, the Yale key. With no UV to read they drew the map's first texel -
 * black, the corner outside the sphere. Each vertex takes where its normal
 * would land for a viewer square to the draw, the draw's surface spread across
 * the middle of the map as a mirror's reflection travels across it: the draw's
 * mean normal is the view, up the model's +y (+z for a face looking straight
 * up or down), so the map's sky stays above its horizon; a draw round a solid
 * (the key) has no mean to speak of and is looked at from the front. Kept
 * within the sphere's disc.
 */
struct beanSphere {
	float t[3], b[3];   /* across and up the map */
	float c[3];         /* the draw's middle */
	float reach;        /* half its biggest extent */
	float spread;       /* how far its surface travels across the map */
};

static void sphereCross(const float a[3], const float b[3], float out[3])
{
	out[0] = a[1] * b[2] - a[2] * b[1];
	out[1] = a[2] * b[0] - a[0] * b[2];
	out[2] = a[0] * b[1] - a[1] * b[0];
}

static void sphereFrame(const struct beanVtx *v, int count, struct beanSphere *sp)
{
	float n[3] = { 0, 0, 0 }, lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f };
	float up[3] = { 0, 1, 0 }, len;
	for (int i = 0; i < count; i++) {
		/* a panel's back is in the same draw as its front, facing the other
		 * way: both sides are square to one view */
		const float side = v[i].nrm[0] * v[0].nrm[0] + v[i].nrm[1] * v[0].nrm[1] + v[i].nrm[2] * v[0].nrm[2] < 0.0f ? -1.0f : 1.0f;
		for (int k = 0; k < 3; k++) {
			n[k] += v[i].nrm[k] * side;
			lo[k] = fminf(lo[k], v[i].pos[k]);
			hi[k] = fmaxf(hi[k], v[i].pos[k]);
		}
	}
	len = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
	sp->spread = 0.2f;
	if (count == 0 || len < 0.5f * count) {
		n[0] = n[1] = 0.0f;
		n[2] = 1.0f;
		sp->spread = 0.0f;
	} else {
		for (int k = 0; k < 3; k++)
			n[k] /= len;
	}
	if (fabsf(n[1]) > 0.9f) {
		up[1] = 0.0f;
		up[2] = 1.0f;
	}
	sphereCross(up, n, sp->t);
	len = sqrtf(sp->t[0] * sp->t[0] + sp->t[1] * sp->t[1] + sp->t[2] * sp->t[2]);
	for (int k = 0; k < 3; k++)
		sp->t[k] /= len > 0.0f ? len : 1.0f;
	sphereCross(n, sp->t, sp->b);
	sp->reach = 0.0f;
	for (int k = 0; k < 3 && count > 0; k++) {
		sp->c[k] = (lo[k] + hi[k]) * 0.5f;
		sp->reach = fmaxf(sp->reach, (hi[k] - lo[k]) * 0.5f);
	}
	if (sp->reach <= 0.0f) {
		sp->spread = 0.0f;
		sp->reach = 1.0f;
	}
}

static void sphereUv(const struct beanSphere *sp, struct beanVtx *v)
{
	float d[3], s, w, r;
	for (int k = 0; k < 3; k++)
		d[k] = (v->pos[k] - sp->c[k]) / sp->reach;
	s = 0.45f * (v->nrm[0] * sp->t[0] + v->nrm[1] * sp->t[1] + v->nrm[2] * sp->t[2]) +
	    sp->spread * (d[0] * sp->t[0] + d[1] * sp->t[1] + d[2] * sp->t[2]);
	w = 0.45f * (v->nrm[0] * sp->b[0] + v->nrm[1] * sp->b[1] + v->nrm[2] * sp->b[2]) +
	    sp->spread * (d[0] * sp->b[0] + d[1] * sp->b[1] + d[2] * sp->b[2]) + sp->spread * 0.5f;
	r = sqrtf(s * s + w * w);
	if (r > 0.45f) {
		s *= 0.45f / r;
		w *= 0.45f / r;
	}
	v->uv[0] = 0.5f + s;
	v->uv[1] = 0.5f - w;
	v->hasuv = 1;
}


#include "gevr_bean_tree.inc.h"

/* A tree's first copy has no instance record. Mark every draw of a buffer
 * that is instanced elsewhere; other stride-20/28 layouts keep their UVs. */
static void markTreeBuffers(struct beanDraw *draws, int count)
{
	for (int i = 0; i < count; i++)
		if (draws[i].inst >= 0 && !draws[i].tree)
			for (int j = 0; j < count; j++)
				if (draws[j].vb == draws[i].vb)
					draws[j].tree = 1;
}

/* The mean alpha of a picture's first and of its last row (DAB xblatex.c
 * xblaTexImageEdgeAlpha()); 0 when the picture is not decoded. */
static int levelTexEdgeAlpha(const struct gevrBeanMesh *mesh, int tex, int *first, int *last)
{
	const uint8_t *rgba;
	int w, h;
	uint32_t top = 0, bottom = 0;
	if (tex < 0 || tex >= mesh->ntex || !gevrBeanTexture(mesh->standin[tex], &rgba, &w, &h) || w <= 0 || h <= 0)
		return 0;
	const uint8_t *end = rgba + (size_t)(h - 1) * (size_t)w * 4;
	for (int x = 0; x < w; x++) {
		top += rgba[x * 4 + 3];
		bottom += end[x * 4 + 3];
	}
	*first = (int)(top / (uint32_t)w);
	*last = (int)(bottom / (uint32_t)w);
	return 1;
}

/*
 * DAB gebeanstage.c clampCutouts(): a cut-out picture whose triangles keep v
 * within one repeat is drawn with t clamped. Wrapped, the filter at its clear
 * edge reached round to the far edge: Surface's forest wall (clear at the
 * top, snow at the foot) drew its top edge as a line of snow across the sky.
 *
 * So is a picture of triangles the release fades by their vertices (fades,
 * levelFadingTextures()) when their v starts at a repeat and runs on past it
 * by less than half, and the picture is itself a fade - opaque at one edge,
 * clear at the other - which does not repeat: the rows past its end are its
 * clear edge's, not its opaque edge again. Dam's server room lamp throws a
 * cone of light (v 0 at the lamp to 1.32 at the floor); wrapped, its foot was
 * a band of the lamp end, a solid white skirt round a flat grey cone (#441).
 */
#define LEVEL_CLAMP_SLACK (1.0f / 32.0f)   /* of a repeat, past either end of a clamped cut-out */
static void clampLevelCutouts(struct gevrBeanMesh *mesh, const uint8_t *texAlpha, const uint8_t *fades)
{
	float lo[MAX_TEX], hi[MAX_TEX];
	for (int i = 0; i < MAX_TEX; i++) { lo[i] = 1e30f; hi[i] = -1e30f; }
	for (int i = 0; i < mesh->ntris; i++) {
		const struct gevrBeanTri *t = &mesh->tris[i];
		if (t->tex < 0 || t->tex >= mesh->ntex) continue;
		for (int c = 0; c < 3; c++) {
			float v = t->uv[c * 2 + 1];
			if (v < lo[t->tex]) lo[t->tex] = v;
			if (v > hi[t->tex]) hi[t->tex] = v;
		}
	}
	for (int tex = 0; tex < mesh->ntex && tex < MAX_TEX; tex++) {
		float base = floorf(lo[tex] + LEVEL_CLAMP_SLACK);
		int first, last;
		if (texAlpha[tex] && lo[tex] <= hi[tex] &&
		    (hi[tex] <= base + 1 + LEVEL_CLAMP_SLACK ||
		     (fades && fades[tex] && lo[tex] <= base + 1.0f / 2048.0f && hi[tex] < base + 1.5f &&
		      levelTexEdgeAlpha(mesh, tex, &first, &last) && (first - last >= 0x80 || last - first >= 0x80)))) {
			mesh->texClamp[tex] |= 2;
			mesh->texClampBase[tex][1] = base;
		}
	}
}

/*
 * DAB gebean.c beanClampCards() (port/licenses/dabs-mod.txt): a rigid prop's
 * cut-out pictures laid once across their triangles - every UV of every
 * triangle with the picture within 0 to 1, give or take a texel - are sampled
 * clamped. Repeating, the filter at a card's edge reads the opposite edge's
 * texels: Jungle's vine tree (prop/jungle3tree) hangs its vines from the top
 * of their picture, so the foot of every vine card drew a row of the vines'
 * tops as dark dashes floating in the air under it. Glass (a draw laying the
 * scratch map over it) is left repeating. Returns how many were clamped.
 */
static int clampPropCards(struct gevrBeanMesh *mesh, const uint8_t *texAlpha, const struct beanDraw *draws, int ndraws)
{
	const float slack = 1.0f / 64.0f;   /* the vine cards reach a texel or so past 0 */
	uint8_t inside[MAX_TEX], used[MAX_TEX], glass[MAX_TEX];
	int num = 0;
	memset(inside, 1, sizeof(inside));
	memset(used, 0, sizeof(used));
	memset(glass, 0, sizeof(glass));
	for (int i = 0; i < ndraws; i++)
		if (draws[i].scratch && draws[i].blend && draws[i].tex < MAX_TEX)
			glass[draws[i].tex] = 1;
	for (int t = 0; t < mesh->ntris; t++) {
		const struct gevrBeanTri *tri = &mesh->tris[t];
		if (tri->tex < 0 || tri->tex >= mesh->ntex || tri->tex >= MAX_TEX)
			continue;
		used[tri->tex] = 1;
		for (int k = 0; k < 3; k++) {
			const float u = tri->uv[k * 2], v = tri->uv[k * 2 + 1];
			if (u < -slack || u > 1.0f + slack || v < -slack || v > 1.0f + slack)
				inside[tri->tex] = 0;
		}
	}
	for (int x = 0; x < mesh->ntex && x < MAX_TEX; x++)
		if (used[x] && inside[x] && texAlpha[x] && !glass[x]) {
			mesh->texClamp[x] = 3;
			mesh->texClampBase[x][0] = mesh->texClampBase[x][1] = 0.0f;
			num++;
		}
	return num;
}

static void applyInst(float *p, const float *m)
{
	float x = p[0], y = p[1], z = p[2];
	p[0] = x * m[0] + y * m[4] + z * m[8] + m[12];
	p[1] = x * m[1] + y * m[5] + z * m[9] + m[13];
	p[2] = x * m[2] + y * m[6] + z * m[10] + m[14];
}

static void applyInstN(float *n, const float *m)
{
	float x = n[0], y = n[1], z = n[2];
	n[0] = x * m[0] + y * m[4] + z * m[8];
	n[1] = x * m[1] + y * m[5] + z * m[9];
	n[2] = x * m[2] + y * m[6] + z * m[10];
}

static uint32_t texArea(const struct gevrCaff *c, const int *texfile, int ntex, uint32_t t)
{
	uint32_t len = 0;
	const uint8_t *b;
	if (t >= (uint32_t)ntex) {
		return 0;
	}
	b = gevrCaffBlob(c, texfile[t], &len);
	if (!b || len < 0x28) {
		return 0;
	}
	return (uint32_t)be16(b + 0x24) * be16(b + 0x26);
}

/* Surface-map classification follows DAB's importer; see port/licenses/dabs-mod.txt. */
static int reflectionTex(const struct gevrCaff *c, const int *texfile, int ntex, uint32_t t)
{
	static const char *const names[] = {
	    "_0x059B9F65.tga.bin", "_0x00B5FD45.bin",     "_0x00B5FD45.bmp.bin", "_0x03B30B95.tga.bin",
	    "_0x018952E5.tga.bin", "_0x0F0BCEB5.tga.bin", "_0x0E1C2BF5.tga.bin", "_0x081346B5.tga.bin",
	    "_0x0B9D6195.tga.bin", "_0x0C2BCE25.tga.bin", "_0x018248E5.tga.bin",
	};
	const char *name;
	if (t >= (uint32_t)ntex)
		return 1;
	name = gevrCaffAssetName(c, c->files[texfile[t]].asset);
	for (unsigned i = 0; name && i < sizeof(names) / sizeof(names[0]); i++)
		if (!strcmp(name, names[i]))
			return 1;
	return 0;
}

static int sphereTex(const struct gevrCaff *c,const int *texfile,int ntex,uint32_t t)
{
    if(t>=(uint32_t)ntex)return 0;
    const char *name=gevrCaffAssetName(c,c->files[texfile[t]].asset);
    if(!name)return 0;
    if(!strcmp(name,"_0x0E1C2BF5.tga.bin") || !strcmp(name,"_0x081346B5.tga.bin") ||
       !strcmp(name,"_0x0B9D6195.tga.bin"))return 1;
    if(!strcmp(name,"_0x0C2BCE25.tga.bin") || !strcmp(name,"_0x018248E5.tga.bin"))return 2;
    return 0;
}

/* The two-input scratch/glass shader uses R=c12*normalMap and
 * out=lit*(c13-R)+R. Only its c13=white form fits the screen combiner. */
static int scratchTex(const struct gevrCaff *c,const int *texfile,int ntex,uint32_t t)
{
    if(t>=(uint32_t)ntex)return 0;
    const char *name=gevrCaffAssetName(c,c->files[texfile[t]].asset);
    static const char *const names[]={"_0x059B9F65.tga.bin","_0x00B5FD45.bin",
        "_0x00B5FD45.bmp.bin","_0x03B30B95.tga.bin","_0x018952E5.tga.bin","_0x0F0BCEB5.tga.bin"};
    for(unsigned i=0;name && i<sizeof(names)/sizeof(names[0]);i++)if(!strcmp(name,names[i]))return 1;
    return 0;
}

static uint32_t materialTex(const struct gevrCaff *c, const uint8_t *st, uint32_t pc, uint32_t size,
		uint32_t len, const int *texfile, int ntex)
{
	static const uint16_t samplers[4] = { 0, 0, 1, 2 };
	uint32_t count = size >= 20 ? (size - 12) / 8 : 0;
	uint32_t value[4] = { 0, 0, 0, 0 };
	uint32_t best = 0, bestarea = 0, read = 0;
	int found = 0, geshape = count == 4;
	for (uint32_t k = 0; k < count && fits(pc + 12 + 8 * k, 8, len) && 12 + 8 * k + 8 <= size; k++) {
		uint32_t t = be32(st + pc + 12 + 8 * k);
		uint32_t where = be32(st + pc + 16 + 8 * k);
		uint32_t area = texArea(c, texfile, ntex, t);
		read = k + 1;
		if (k < 4) {
			value[k] = t;
			if ((where >> 16) != k || (k < 3 ? (where & 0xffff) != samplers[k] : (where & 0xffff) < samplers[k])) {
				geshape = 0;
			}
		}
		if (!found || (!reflectionTex(c, texfile, ntex, t) && reflectionTex(c, texfile, ntex, best)) ||
		    (reflectionTex(c, texfile, ntex, t) == reflectionTex(c, texfile, ntex, best) &&
		     area >= bestarea)) {
			found = 1;
			best = t;
			bestarea = area;
		}
	}
	if (geshape && read == 4 && value[3] < (uint32_t)ntex) {
		return value[3];
	}
	return found ? best : 0;
}

/* DAB beanReflectingSurfacePictures: Complex binds two animated bumps,
 * a reflection, and its own translucent water picture in slots 0..3.
 * Shader offsets differ between release/CE files; identify the authored
 * binding instead. The largest input is the reflection, never the surface. */
static uint32_t surfaceTex(const struct gevrCaff *c, const uint8_t *st, uint32_t pc,
        uint32_t size, const int *texfile, int ntex, const char *source, uint32_t chosen)
{
    if (!strstr(source, "new/background/complex/") && !strstr(source, "new\\background\\complex\\"))
        return chosen;
    uint32_t extra = be16(st + pc + 10), inputs[4] = {~0u, ~0u, ~0u, ~0u};
    for (uint32_t k = extra; 12 + 8*k + 8 <= size; k++) {
        uint32_t slot = be32(st + pc + 16 + 8*k) >> 16;
        if (slot < 4) inputs[slot] = be32(st + pc + 12 + 8*k);
    }
    for (int k = 0; k < 4; k++) if (inputs[k] >= (uint32_t)ntex) return chosen;
    for (int k = 0; k < 2; k++) {
        uint32_t len = 0;
        const uint8_t *b = gevrCaffBlob(c, texfile[inputs[k]], &len);
        if (!b || len < 0x40 || be32(b + 0x1c) != 5) return chosen;
    }
    const char *name = gevrCaffAssetName(c, c->files[texfile[inputs[2]]].asset);
    return name && !strcmp(name, "_0x0A8065B5.bin") ? inputs[3] : chosen;
}

static int pushTri(struct gevrBeanMesh *mesh, const struct beanVtx *a, const struct beanVtx *b,
		const struct beanVtx *c, int tex, int alpha, int alphatest, const uint8_t *pal,
		int numpal, const int *boneSk, const uint8_t *muzzle, const uint8_t *slide)
{
	struct gevrBeanTri *t;
	const struct beanVtx *corner[3] = { a, b, c };
	int sk = 0, flags = 0, named = 0, flash = 1, slideAll = 1;
	int total[GEVR_BEAN_SK_COUNT] = {0};
	if (mesh->ntris >= MAX_TRIS) {
		return 0;
	}
	if (mesh->ntris >= mesh->tricaps) {
		int cap = mesh->tricaps ? mesh->tricaps * 2 : 1024;
		struct gevrBeanTri *grown;
		if (cap > MAX_TRIS) {
			cap = MAX_TRIS;
		}
		if (cap <= mesh->ntris) {
			return 0;
		}
		grown = realloc(mesh->tris, (size_t)cap * sizeof(*grown));
		if (!grown) {
			return 0;
		}
		mesh->tris = grown;
		mesh->tricaps = cap;
	}
	for (int k = 0; k < numpal; k++) {
		int bone = pal[k];
		if (bone < 0 || bone >= MAX_BONES) {
			continue;
		}
		named++;
		if (!muzzle[bone]) {
			flash = 0;
		}
		if (!slide[bone]) {
			slideAll = 0;
		}
	}
	if (named == 0) {
		flash = 0;
		slideAll = 0;
	}
	t = &mesh->tris[mesh->ntris++];
	memset(t, 0, sizeof(*t));
	for (int cnr = 0; cnr < 3; cnr++) {
		const struct beanVtx *v = corner[cnr];
		for (int s = 0; s < 4; s++) {
			int slot = v->slot[s];
			int b = slot >= 0 && slot < numpal ? pal[slot] : -1;
			t->bone[cnr * 4 + s] = b >= 0 && b < MAX_BONES ? b : 255;
			t->weight[cnr * 4 + s] = b >= 0 && b < MAX_BONES ? v->weight[s] : 0;
		}
        /* DAB deals a triangle by the total weight of all three corners,
         * not the largest individual influence at one corner. */
        for (int s = 0; s < 4; s++) {
            int slot = v->slot[s];
            int bone = slot >= 0 && slot < numpal ? pal[slot] : -1;
            int joint = bone >= 0 && bone < MAX_BONES ? boneSk[bone] : -1;
            if (joint >= 0 && joint < GEVR_BEAN_SK_COUNT)
                total[joint] += v->weight[s];
        }
		for (int j = 0; j < 3; j++) {
			t->p[cnr * 3 + j] = v->pos[j];
			t->n[cnr * 3 + j] = v->nrm[j];
		}
		t->uv[cnr * 2] = v->uv[0];
		t->uv[cnr * 2 + 1] = v->uv[1];
		t->rgba[cnr * 4] = (uint8_t)((v->argb >> 16) & 255);
		t->rgba[cnr * 4 + 1] = (uint8_t)((v->argb >> 8) & 255);
		t->rgba[cnr * 4 + 2] = (uint8_t)(v->argb & 255);
		t->rgba[cnr * 4 + 3] = (uint8_t)((v->argb >> 24) & 255);
	}
    for (int joint = 1; joint < GEVR_BEAN_SK_COUNT; joint++)
        if (total[joint] > total[sk]) sk = joint;
	t->tex = (int16_t)tex;
	t->alpha = (uint8_t)alpha;
	t->alphatest = (uint8_t)alphatest;
	t->sk = (uint8_t)(sk < 0 ? 0 : sk);
	if (flash) {
		flags |= GEVR_BEAN_F_FLASH;
	}
	if (slideAll) {
		flags |= GEVR_BEAN_F_SLIDE;
	}
	if (t->sk == GEVR_BEAN_SK_NECK) {
		flags |= GEVR_BEAN_F_NECK;
	}
	t->flags = (uint8_t)flags;
	return 1;
}

static float levelUv(const uint8_t *gpu, uint32_t len, const char *source)
{
	int n128 = 0, n256 = 0;
	/* Jungle too (player report: the ladder's right rail missing). Its shaders
	 * carry no scale literal and 1024 was taken from the leaves' maximum, but
	 * that spans cards a repeat over: every one of its 2748 whole-picture cards
	 * spans 512, and the ladder at 1/512 covers its picture as the N64's does
	 * (ROM room 35, texture 0x9AB: both rails, 14.6 rungs). At 1/1024 every
	 * Jungle face showed half its picture. Dab's Mod reads it at 1024 too. */
	if (source && (strstr(source, "silo")
			|| strstr(source, "background/jungle/") || strstr(source, "background\\jungle\\"))) {
		return 512.0f;
	}
	for (uint32_t at = 0; gpu && at + 4 <= len; at += 4) {
		uint32_t w = be32(gpu + at);
		if (w == 0x3c000000u) {
			n128++;
		} else if (w == 0x3b800000u) {
			n256++;
		}
	}
	if (n128 >= 3 && n128 > n256) {
		return 128.0f;
	}
	if (n256 >= 3 && n256 > n128) {
		return 256.0f;
	}
	return 1024.0f;
}

static float measureUv(const uint8_t *data, uint32_t dlen, const uint8_t *gpu, uint32_t glen,
		const struct beanDraw *draws, int ndraws, const struct beanIb *ibs, int nibs,
		int uv20, int skinned, const struct gevrCaff *c, const int *texfile, int ntex)
{
	uint32_t biggest[MAX_TEX];
	uint8_t drawn[MAX_TEX];
	uint32_t sorted[MAX_TEX];
	int n = 0;
	uint32_t scale;
	memset(biggest, 0, sizeof(biggest));
	memset(drawn, 0, sizeof(drawn));
	for (int di = 0; di < ndraws; di++) {
		const struct beanDraw *d = &draws[di];
		struct beanVb vb;
		uint32_t uvo, *tris = NULL;
		const struct beanIb *ib = NULL;
		struct gevrBeanTriIn in;
		int ntris;
		if (d->tex >= MAX_TEX || !readVb(data, dlen, gpu, glen, d->vb, uv20, &vb)) {
			continue;
		}
		if ((int)d->tex < ntex) {
			uint32_t blen = 0;
			const uint8_t *b = gevrCaffBlob(c, texfile[d->tex], &blen);
			if (b && blen >= 0x28 && (uint32_t)be16(b + 0x24) * be16(b + 0x26) <= 4) {
				continue;
			}
		}
		switch (vb.stride) {
		case 36: uvo = 28; break;
		case 32: case 28: uvo = 24; break;
		case 24: case 20: uvo = 16; break;
		default: continue;
		}
		if (!skinned && vb.stride >= 28) uvo = vb.stride == 36 ? 20 : 16;
		if ((vb.stride == 20 && !vb.uv20) || (vb.stride == 28 && vb.col28)) {
			continue;
		}
		for (int i = 0; i < nibs; i++) {
			if (ibs[i].obj == d->ib) {
				ib = &ibs[i];
				break;
			}
		}
		if (!ib) {
			continue;
		}
		memset(&in, 0, sizeof(in));
		in.prim = d->prim;
		in.count = d->count;
		in.idx = gpu + ib->off;
		in.idxBytes = ib->size;
		in.width = ib->width;
		ntris = gevrBeanTriangles(&in, &tris);
		for (int i = 0; i < ntris * 3; i++) {
			const uint8_t *p;
			int u, w;
			if (tris[i] >= vb.count) {
				continue;
			}
			p = gpu + vb.off + tris[i] * vb.stride + uvo;
			u = (int16_t)be16(p);
			w = (int16_t)be16(p + 2);
			if (u < 0) u = -u;
			if (w < 0) w = -w;
			if ((uint32_t)u > biggest[d->tex]) biggest[d->tex] = (uint32_t)u;
			if ((uint32_t)w > biggest[d->tex]) biggest[d->tex] = (uint32_t)w;
		}
		if (ntris > 0) {
			drawn[d->tex] = 1;
		}
		free(tris);
	}
	for (int t = 0; t < MAX_TEX; t++) {
		if (!drawn[t]) {
			continue;
		}
		int at = n++;
		while (at > 0 && sorted[at - 1] > biggest[t]) {
			sorted[at] = sorted[at - 1];
			at--;
		}
		sorted[at] = biggest[t];
	}
	if (n == 0) {
		return 32768.0f;
	}
	for (scale = 1024; scale < 32768 && scale * 1.25f < sorted[(n - 1) / 2]; scale *= 2) {
	}
	return (float)scale;
}

/* DAB's picture flags (xblatex.c xblaTexImageInfo()): alpha when a texel is
 * under 0xf0, soft when under one percent of its texels reach it. */
static void textureAlphaFlags(const struct gevrBeanMesh *mesh, uint8_t *alpha, uint8_t *soft)
{
	for (int t = 0; t < MAX_TEX; t++) {
		const uint8_t *rgba;
		int w, h;
		uint64_t opaque = 0, total;
		alpha[t] = soft[t] = 0;
		if (t >= mesh->ntex || !gevrBeanTexture(mesh->standin[t], &rgba, &w, &h) || w <= 0 || h <= 0)
			continue;
		total = (uint64_t)w * (uint64_t)h;
		for (uint64_t i = 0; i < total; i++)
			opaque += rgba[i * 4 + 3] >= 0xf0;
		alpha[t] = opaque < total;
		soft[t] = opaque * 100 < total;
	}
}

static float triNormalArea(const float *p, float *n)
{
	float e1[3], e2[3], len;
	for (int k = 0; k < 3; k++) {
		e1[k] = p[3 + k] - p[k];
		e2[k] = p[6 + k] - p[k];
	}
	n[0] = e1[1] * e2[2] - e1[2] * e2[1];
	n[1] = e1[2] * e2[0] - e1[0] * e2[2];
	n[2] = e1[0] * e2[1] - e1[1] * e2[0];
	len = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
	if (!(len > 0.0f))
		return 0.0f;
	for (int k = 0; k < 3; k++)
		n[k] /= len;
	return len * 0.5f;
}

/* Rigid models' decals: DAB gebean.c beanMarkDecals()/beanDecalPair()/
 * beanOutPointInTri(), pinned adef1dc2; port/licenses/dabs-mod.txt. DAB
 * marks rigid props and guns (gebeanBuildRigid(), gebeanBuildFirstPerson())
 * and never a character: there a decal is drawn only over depth already in
 * place and writes none, so a dial or sleeve wrongly marked showed through. */
#define RDECAL_GRID 32
#define RDECAL_BIGCELLS 512

static int rigidPointInTri(const float *p, const float *n, const float *q)
{
	for (int e = 0; e < 3; e++) {
		const float *a = p + e * 3, *b = p + ((e + 1) % 3) * 3;
		const float ab[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
		const float aq[3] = { q[0] - a[0], q[1] - a[1], q[2] - a[2] };
		const float c[3] = { ab[1] * aq[2] - ab[2] * aq[1], ab[2] * aq[0] - ab[0] * aq[2], ab[0] * aq[1] - ab[1] * aq[0] };
		if (c[0] * n[0] + c[1] * n[1] + c[2] * n[2] < 0.0f)
			return 0;
	}
	return 1;
}

/* Whether triangle j makes triangle i, whose middle is mid, a decal. DAB's
 * group and bone are its first corner's first influence here, and the
 * trigger sleeve a gun file's draw belongs to. */
static int rigidDecalPair(const struct gevrBeanMesh *mesh, const float (*nrm)[4], const uint8_t *texAlpha,
		int i, int j, const float *mid)
{
	const struct gevrBeanTri *t = &mesh->tris[i], *u = &mesh->tris[j];
	const float *ni = nrm[i], *nu = nrm[j];
	const float ai = nrm[i][3], au = nrm[j][3];
	const int alphai = t->tex >= 0 && t->tex < MAX_TEX && texAlpha[t->tex];
	const int alphau = u->tex >= 0 && u->tex < MAX_TEX && texAlpha[u->tex];
	/* A thousandth of the surface's size: Bean's are exactly in its plane */
	const float tol = 0.001f * sqrtf(au);
	int flat = 1;
	if (j == i || au <= 0.0f || t->bone[0] != u->bone[0] || t->cuff != u->cuff)
		return 0;
	if (ni[0] * nu[0] + ni[1] * nu[1] + ni[2] * nu[2] < 0.999f)
		return 0;
	for (int v = 0; v < 3 && flat; v++) {
		const float *q = &t->p[v * 3];
		flat = fabsf((q[0] - u->p[0]) * nu[0] + (q[1] - u->p[1]) * nu[1] + (q[2] - u->p[2]) * nu[2]) <= tol;
	}
	if (!flat || !rigidPointInTri(u->p, nu, mid))
		return 0;
	return alphai != alphau ? alphai > alphau
		: ai < au * 0.999f ? 1
		: ai <= au * 1.001f && i > j;
}

static void markRigidDecals(struct gevrBeanMesh *mesh, const uint8_t *texAlpha)
{
	const int n = mesh->ntris;
	float (*nrm)[4] = n ? malloc((size_t)n * sizeof(*nrm)) : NULL;
	float (*box)[6] = n ? malloc((size_t)n * sizeof(*box)) : NULL;
	int (*cellof)[6] = n ? malloc((size_t)n * sizeof(*cellof)) : NULL;
	uint8_t *decal = n ? calloc((size_t)n, 1) : NULL;
	int *big = n ? malloc((size_t)n * sizeof(int)) : NULL;
	int *start = NULL, *filed = NULL, *fill = NULL;
	int dims[3] = { 1, 1, 1 }, numbig = 0, numfiled = 0, numcells;
	float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f };
	float cellsize[3] = { 1.0f, 1.0f, 1.0f }, longest = 0.0f;
	if (!nrm || !box || !cellof || !decal || !big)
		goto done;
	for (int i = 0; i < n; i++)
		nrm[i][3] = triNormalArea(mesh->tris[i].p, nrm[i]);
	/* Each triangle's box, grown by its plane tolerance and a margin for the
	 * rounding of the inside test, and the box round them all */
	for (int j = 0; j < n; j++) {
		float extent = 0.0f, grow;
		if (nrm[j][3] <= 0.0f)
			continue;
		for (int k = 0; k < 3; k++) {
			box[j][k] = 1e30f;
			box[j][3 + k] = -1e30f;
			for (int v = 0; v < 3; v++) {
				const float c = mesh->tris[j].p[v * 3 + k];
				box[j][k] = c < box[j][k] ? c : box[j][k];
				box[j][3 + k] = c > box[j][3 + k] ? c : box[j][3 + k];
			}
			extent = box[j][3 + k] - box[j][k] > extent ? box[j][3 + k] - box[j][k] : extent;
		}
		grow = 0.001f * sqrtf(nrm[j][3]) + 0.01f * extent + 0.001f;
		for (int k = 0; k < 3; k++) {
			box[j][k] -= grow;
			box[j][3 + k] += grow;
			lo[k] = box[j][k] < lo[k] ? box[j][k] : lo[k];
			hi[k] = box[j][3 + k] > hi[k] ? box[j][3 + k] : hi[k];
		}
	}
	for (int k = 0; k < 3; k++)
		longest = hi[k] - lo[k] > longest ? hi[k] - lo[k] : longest;
	for (int k = 0; k < 3 && longest > 0.0f; k++) {
		const float ext = hi[k] - lo[k];
		dims[k] = (int)(RDECAL_GRID * ext / longest);
		dims[k] = dims[k] < 1 ? 1 : dims[k] > RDECAL_GRID ? RDECAL_GRID : dims[k];
		cellsize[k] = ext > 0.0f ? ext / dims[k] : 1.0f;
	}
	numcells = dims[0] * dims[1] * dims[2];
	start = calloc((size_t)numcells + 1, sizeof(int));
	fill = malloc((size_t)numcells * sizeof(int));
	if (!start || !fill)
		goto done;
	/* The cells each one's box covers, counted then filed */
	for (int j = 0; j < n; j++) {
		int *c = cellof[j], cells = 1;
		c[0] = -1;
		if (nrm[j][3] <= 0.0f)
			continue;
		for (int k = 0; k < 3; k++) {
			const int a = (int)((box[j][k] - lo[k]) / cellsize[k]);
			const int z = (int)((box[j][3 + k] - lo[k]) / cellsize[k]);
			c[k] = a < 0 ? 0 : a >= dims[k] ? dims[k] - 1 : a;
			c[3 + k] = z < 0 ? 0 : z >= dims[k] ? dims[k] - 1 : z;
			cells *= c[3 + k] - c[k] + 1;
		}
		if (cells > RDECAL_BIGCELLS) {
			big[numbig++] = j;
			c[0] = -1;
			continue;
		}
		for (int x = c[0]; x <= c[3]; x++)
			for (int y = c[1]; y <= c[4]; y++)
				for (int z = c[2]; z <= c[5]; z++) {
					start[(x * dims[1] + y) * dims[2] + z + 1]++;
					numfiled++;
				}
	}
	for (int cell = 0; cell < numcells; cell++)
		start[cell + 1] += start[cell];
	filed = malloc((size_t)(numfiled ? numfiled : 1) * sizeof(int));
	if (!filed)
		goto done;
	memcpy(fill, start, (size_t)numcells * sizeof(int));
	for (int j = 0; j < n; j++) {
		const int *c = cellof[j];
		if (nrm[j][3] <= 0.0f || c[0] < 0)
			continue;
		for (int x = c[0]; x <= c[3]; x++)
			for (int y = c[1]; y <= c[4]; y++)
				for (int z = c[2]; z <= c[5]; z++)
					filed[fill[(x * dims[1] + y) * dims[2] + z]++] = j;
	}
	for (int i = 0; i < n; i++) {
		float mid[3];
		int cell = -1, inside = 1;
		if (nrm[i][3] <= 0.0f)
			continue;
		for (int k = 0; k < 3; k++) {
			mid[k] = (mesh->tris[i].p[k] + mesh->tris[i].p[3 + k] + mesh->tris[i].p[6 + k]) / 3.0f;
			if (!(mid[k] >= lo[k] && mid[k] <= hi[k]))
				inside = 0;
		}
		if (inside) {
			int c[3];
			for (int k = 0; k < 3; k++) {
				c[k] = (int)((mid[k] - lo[k]) / cellsize[k]);
				c[k] = c[k] < 0 ? 0 : c[k] >= dims[k] ? dims[k] - 1 : c[k];
			}
			cell = (c[0] * dims[1] + c[1]) * dims[2] + c[2];
		}
		for (int b = 0; b < numbig && !decal[i]; b++)
			decal[i] = (uint8_t)rigidDecalPair(mesh, (const float (*)[4])nrm, texAlpha, i, big[b], mid);
		for (int f = cell >= 0 ? start[cell] : 0; cell >= 0 && f < start[cell + 1] && !decal[i]; f++)
			decal[i] = (uint8_t)rigidDecalPair(mesh, (const float (*)[4])nrm, texAlpha, i, filed[f], mid);
	}
	for (int i = 0; i < n; i++)
		mesh->tris[i].flags = (uint8_t)((mesh->tris[i].flags & ~GEVR_BEAN_F_DECAL) | (decal[i] ? GEVR_BEAN_F_DECAL : 0));
done:
	free(nrm);
	free(box);
	free(cellof);
	free(decal);
	free(big);
	free(start);
	free(fill);
	free(filed);
}

/* A level's decals: DAB gebeanstage.c markDecals(), decalCovered(),
 * decalPick(), markCandidate(), markPointsOn(), triOther(), decalLater() and
 * pointTriDist(), pinned adef1dc2; port/licenses/dabs-mod.txt. DAB measures
 * in its converted level, Bean units times the stage row's scale
 * (gebeanstagetable.h), so its distances are divided by that scale here.
 * markBacked() and markFights() are markLevelSides(), and a face either
 * marks is DAB's triCulled(); markOverlaps() is not ported. The blended
 * faces a later blended one paints over, which DAB leaves out, are
 * levelPainted(). */
#define LDECAL_DIST 1.0f
#define LDECAL_COS 0.999f
#define LDECAL_CELL 64.0f
#define LDECAL_SHADE_APART 48.0f
#define LDECAL_GRID_BITS 20
#define LDECAL_PASS_BLEND 1
#define LDECAL_PASS_TWIN 2
#define LDECAL_MAX_CELLS 4096.0

static float levelDecalScale(const char *source)
{
	static const struct { const char *bean; float scale; } rows[] = {
		{ "archives", 1.072400836f }, { "control", 1.616580623f }, { "facility", 0.531318270f },
		{ "aztec", 1.475407422f }, { "library", 0.573907333f }, { "cavern", 0.501072787f },
		{ "cradle", 1.828668257f }, { "temple", 0.921010121f }, { "dam", 4.280101153f },
		{ "depot", 0.805820509f }, { "frigate", 0.821433927f }, { "multitemple", 3.119410587f },
		{ "jungle", 0.706146978f }, { "caves", 0.715800060f }, { "streets", 1.239411313f },
		{ "complex", 0.401740938f }, { "runway", 0.508383572f }, { "bunker", 0.429214082f },
		{ "bunker2", 0.429214887f }, { "surface", 0.497385395f }, { "silo", 0.615140709f },
		{ "statuepark", 0.007471857f }, { "train", 1.300371514f },
	};
	const char *name = strstr(source, "background/");
	size_t len;
	if (!name)
		name = strstr(source, "background\\");
	if (!name)
		return 1.0f;
	name += 11;
	len = strcspn(name, "/\\");
	for (unsigned i = 0; i < sizeof(rows) / sizeof(rows[0]); i++)
		if (strlen(rows[i].bean) == len && !strncmp(name, rows[i].bean, len))
			return rows[i].scale;
	return 1.0f;
}

struct levelDecals {
	const struct gevrBeanMesh *mesh;
	const uint8_t *pass, *texAlpha;
	int npass;
	float (*nrm)[4];
	float *shade;
	uint8_t *decal;
	int8_t *full;
	int *base, *head, *next, *item, nent, capent;
	float dist, cell;
};

static uint32_t levelDecalKey(int x, int y, int z)
{
	return ((uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u ^ (uint32_t)z * 83492791u) &
	       ((1u << LDECAL_GRID_BITS) - 1);
}

static uint32_t levelDecalPointKey(const struct levelDecals *l, const float *p)
{
	return levelDecalKey((int)floorf(p[0] / l->cell), (int)floorf(p[1] / l->cell), (int)floorf(p[2] / l->cell));
}

/* The grid cells triangle t spans (doubles: a sky triangle overflows int) */
static double levelDecalCells(const struct levelDecals *l, int t)
{
	const float *p = l->mesh->tris[t].p;
	double cells = 1;
	for (int k = 0; k < 3; k++) {
		const float mn = fminf(p[k], fminf(p[3 + k], p[6 + k])), mx = fmaxf(p[k], fmaxf(p[3 + k], p[6 + k]));
		cells *= floor(mx / l->cell) - floor(mn / l->cell) + 1;
	}
	return cells;
}

static void levelDecalAdd(struct levelDecals *l, int t)
{
	int lo[3], hi[3];
	const float *p = l->mesh->tris[t].p;
	/* A triangle that big is sky or distant scenery (tgridAdd()) */
	if (levelDecalCells(l, t) > LDECAL_MAX_CELLS)
		return;
	for (int k = 0; k < 3; k++) {
		const float mn = fminf(p[k], fminf(p[3 + k], p[6 + k])), mx = fmaxf(p[k], fmaxf(p[3 + k], p[6 + k]));
		lo[k] = (int)floorf(mn / l->cell);
		hi[k] = (int)floorf(mx / l->cell);
	}
	for (int x = lo[0]; x <= hi[0]; x++)
		for (int y = lo[1]; y <= hi[1]; y++)
			for (int z = lo[2]; z <= hi[2]; z++) {
				const uint32_t key = levelDecalKey(x, y, z);
				if (l->nent >= l->capent) {
					const int cap = l->capent ? l->capent * 2 : 65536;
					int *next = realloc(l->next, (size_t)cap * sizeof(int));
					if (next)
						l->next = next;
					int *item = next ? realloc(l->item, (size_t)cap * sizeof(int)) : NULL;
					if (item)
						l->item = item;
					if (!next || !item)
						return;
					l->capent = cap;
				}
				l->next[l->nent] = l->head[key];
				l->item[l->nent] = t;
				l->head[key] = l->nent++;
			}
}

static float levelDot(const float *a, const float *b)
{
	return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

/* Squared distance from p to the triangle abc (Ericson, closest point on a triangle). */
static float levelPointTriDist(const float *p, const float *a, const float *b, const float *c)
{
	float ab[3], ac[3], ap[3], bp[3], cp[3], q[3], d[3];
	float d1, d2, d3, d4, d5, d6, va, vb, vc, v, w, denom;
	for (int k = 0; k < 3; k++) {
		ab[k] = b[k] - a[k];
		ac[k] = c[k] - a[k];
		ap[k] = p[k] - a[k];
	}
	d1 = levelDot(ab, ap);
	d2 = levelDot(ac, ap);
	if (d1 <= 0 && d2 <= 0) {
		memcpy(q, a, sizeof(q));
		goto done;
	}
	for (int k = 0; k < 3; k++)
		bp[k] = p[k] - b[k];
	d3 = levelDot(ab, bp);
	d4 = levelDot(ac, bp);
	if (d3 >= 0 && d4 <= d3) {
		memcpy(q, b, sizeof(q));
		goto done;
	}
	vc = d1 * d4 - d3 * d2;
	if (vc <= 0 && d1 >= 0 && d3 <= 0) {
		v = d1 / (d1 - d3);
		for (int k = 0; k < 3; k++)
			q[k] = a[k] + ab[k] * v;
		goto done;
	}
	for (int k = 0; k < 3; k++)
		cp[k] = p[k] - c[k];
	d5 = levelDot(ab, cp);
	d6 = levelDot(ac, cp);
	if (d6 >= 0 && d5 <= d6) {
		memcpy(q, c, sizeof(q));
		goto done;
	}
	vb = d5 * d2 - d1 * d6;
	if (vb <= 0 && d2 >= 0 && d6 <= 0) {
		w = d2 / (d2 - d6);
		for (int k = 0; k < 3; k++)
			q[k] = a[k] + ac[k] * w;
		goto done;
	}
	va = d3 * d6 - d5 * d4;
	if (va <= 0 && (d4 - d3) >= 0 && (d5 - d6) >= 0) {
		w = (d4 - d3) / ((d4 - d3) + (d5 - d6));
		for (int k = 0; k < 3; k++)
			q[k] = b[k] + (c[k] - b[k]) * w;
		goto done;
	}
	denom = 1.0f / (va + vb + vc);
	v = vb * denom;
	w = vc * denom;
	for (int k = 0; k < 3; k++)
		q[k] = a[k] + ab[k] * v + ac[k] * w;
done:
	for (int k = 0; k < 3; k++)
		d[k] = p[k] - q[k];
	return levelDot(d, d);
}

static float levelTriDist(const struct levelDecals *l, const float *p, int o)
{
	const float *u = l->mesh->tris[o].p;
	return levelPointTriDist(p, u, u + 3, u + 6);
}

static int levelBlend(const struct levelDecals *l, int i)
{
	return i < l->npass && (l->pass[i] & LDECAL_PASS_BLEND);
}

static int levelTwin(const struct levelDecals *l, int i)
{
	return i < l->npass && (l->pass[i] & LDECAL_PASS_TWIN);
}

static int levelAlpha(const struct levelDecals *l, int i)
{
	const int tex = l->mesh->tris[i].tex;
	return tex >= 0 && tex < MAX_TEX && l->texAlpha[tex];
}

/* Coincident, equally wound faces can sample the same image differently.
 * Match spatial corners before comparing UVs/tints: adjacent triangles and
 * authored front/back sheets must keep their ordinary depth modes. A single
 * integer UV translation repeats the same image; different repeat counts or
 * rotations do not, even when every corner differs by an integer. */
static int levelCoincidentPaintDiffers(const struct levelDecals *l, int i, int o)
{
    const struct gevrBeanTri *a = &l->mesh->tris[i], *b = &l->mesh->tris[o];
    int match[3];
    if (levelDot(l->nrm[i], l->nrm[o]) < LDECAL_COS) return 0;
    for (int v = 0; v < 3; v++) {
        match[v] = -1;
        for (int w = 0; w < 3; w++)
            if (a->p[v * 3] == b->p[w * 3] && a->p[v * 3 + 1] == b->p[w * 3 + 1]
                    && a->p[v * 3 + 2] == b->p[w * 3 + 2]) {
                match[v] = w;
                break;
            }
        if (match[v] < 0) return 0;
    }
    for (int k = 0; a->tex >= 0 && k < 2; k++) {
        const float delta = a->uv[k] - b->uv[match[0] * 2 + k];
        if (fabsf(delta - roundf(delta)) > 0.0001f) return 1;
        for (int v = 1; v < 3; v++)
            if (fabsf(a->uv[v * 2 + k] - b->uv[match[v] * 2 + k] - delta) > 0.0001f) return 1;
    }
    for (int v = 0; v < 3; v++)
        if (memcmp(a->rgba + v * 4, b->rgba + match[v] * 4, 4)) return 1;
    return 0;
}

/* Another picture, a shade change, or a different painting of the same face. */
static int levelOther(const struct levelDecals *l, int i, int o)
{
	return l->mesh->tris[o].tex != l->mesh->tris[i].tex || fabsf(l->shade[i] - l->shade[o]) > LDECAL_SHADE_APART
        || levelCoincidentPaintDiffers(l, i, o);
}

/* markCandidate(MARKFILTER_DECAL) */
static int levelCandidate(const struct levelDecals *l, int i, const float *ni, int o)
{
	const float *nu = l->nrm[o], *tp = l->mesh->tris[i].p, *up = l->mesh->tris[o].p;
	float cosang;
	if (o == i || l->nrm[o][3] <= 0)
		return 0;
	cosang = levelDot(ni, nu);
	if ((cosang < LDECAL_COS && cosang > -LDECAL_COS) || !levelOther(l, i, o))
		return 0;
	/* back to back and both drawn culled: each side shows its own face */
	if (cosang < 0 && l->mesh->tris[i].side && l->mesh->tris[o].side)
		return 0;
	for (int k = 0; k < 3; k++) {
		const float rel[3] = { tp[k * 3] - up[0], tp[k * 3 + 1] - up[1], tp[k * 3 + 2] - up[2] };
		if (fabsf(levelDot(rel, nu)) > l->dist)
			return 0;
	}
	return 1;
}

/* markPointsOn(..., all): triangle i's middle, and its corners and the
 * middles of its edges pulled a tenth of the way in, each within reach of a
 * triangle o that on(l, i, o) accepts */
static int levelPointsOn(const struct levelDecals *l, int i, int (*on)(const struct levelDecals *, int, int))
{
	const float *p = l->mesh->tris[i].p;
	float pts[7][3], mid[3];
	uint32_t key[7];
	uint8_t hit[7] = { 0 }, done[7] = { 0 };
	for (int j = 0; j < 3; j++)
		mid[j] = (p[j] + p[3 + j] + p[6 + j]) / 3.0f;
	memcpy(pts[0], mid, sizeof(mid));
	for (int k = 0, n = 1; k < 3; k++) {
		for (int j = 0; j < 3; j++)
			pts[n][j] = p[k * 3 + j] + (mid[j] - p[k * 3 + j]) * 0.1f;
		n++;
		for (int j = 0; j < 3; j++) {
			const float edge = (p[k * 3 + j] + p[((k + 1) % 3) * 3 + j]) * 0.5f;
			pts[n][j] = edge + (mid[j] - edge) * 0.1f;
		}
		n++;
	}
	for (int k = 0; k < 7; k++)
		key[k] = levelDecalPointKey(l, pts[k]);
	for (int k = 0; k < 7; k++) {
		int left = 0;
		if (done[k])
			continue;
		for (int m = k; m < 7; m++)
			if (key[m] == key[k]) {
				done[m] = 1;
				left++;
			}
		for (int e = l->head[key[k]]; e >= 0 && left > 0; e = l->next[e]) {
			const int o = l->item[e];
			if (!on(l, i, o))
				continue;
			for (int m = k; m < 7; m++)
				if (key[m] == key[k] && !hit[m] && levelTriDist(l, pts[m], o) <= l->dist * l->dist) {
					hit[m] = 1;
					left--;
				}
		}
		if (left > 0)
			return 0;
	}
	return 1;
}

static int levelCoveredBy(const struct levelDecals *l, int i, int o)
{
	return levelCandidate(l, i, l->nrm[i], o);
}

/* decalCovered(): every point on a triangle of another picture */
static int levelCovered(struct levelDecals *l, int i)
{
	if (l->full[i] >= 0)
		return l->full[i];
	l->full[i] = 0;
	if (l->nrm[i][3] <= 0)
		return 0;
	return l->full[i] = (int8_t)levelPointsOn(l, i, levelCoveredBy);
}

/* decalLater(): the blended pass is drawn after the opaque one, a twin with
 * its opaque draw, and within a pass the stream's order */
static int levelLater(const struct levelDecals *l, int i, int o)
{
	const int tpass = levelBlend(l, i) && !levelTwin(l, i), upass = levelBlend(l, o) && !levelTwin(l, o);
	return tpass != upass ? tpass > upass : i > o;
}

/* A blended face o drawn after the blended face i, in its plane and facing
 * its way, that leaves nothing of i showing where it lies: no alpha in its
 * picture or its vertices. Not a plain face (no picture of its own:
 * fixPlainLevelFaces() may drop it) and not an all-black one (a cast shadow,
 * drawn see-through: markLevelShadows()). */
static int levelPainter(const struct levelDecals *l, int i, int o)
{
	const struct gevrBeanTri *u = &l->mesh->tris[o];
	int black = 1;
	if (!levelBlend(l, o) || !levelLater(l, o, i) || levelAlpha(l, o) || (u->flags & GEVR_BEAN_F_PLAIN) ||
	    levelDot(l->nrm[i], l->nrm[o]) < LDECAL_COS || !levelCandidate(l, i, l->nrm[i], o))
		return 0;
	for (int k = 0; k < 3; k++) {
		if (u->rgba[k * 4 + 3] != 255)
			return 0;
		black &= !u->rgba[k * 4] && !u->rgba[k * 4 + 1] && !u->rgba[k * 4 + 2];
	}
	return !black;
}

/* DAB decalPick()/markDecals() (painted, left out of the level): the
 * release's blended pass writes no depth, so of two blended faces in one
 * plane the later paints over the earlier, and a blended face wholly under
 * later ones with no alpha anywhere is never seen. Archives' bulletin board
 * is a blended cork, at its wall's depth to the bit, drawn after three
 * blended papers, and the release shows the board bare (DAB, F3
 * 20261001-043410). Here the papers and the cork were both decals, pulled
 * off the wall by the same reach, and the papers fought the cork in a grain
 * that came and went as you moved (user, Archives, 2026-11-02). DAB asks of
 * the first painter its pick meets whether the face lies wholly on other
 * pictures; here each of decalCovered()'s seven points must lie on a
 * painter, whatever order the grid walks them in, so a face that is only
 * partly painted over stays. */
static int levelPainted(const struct levelDecals *l, int i)
{
	if (!levelBlend(l, i) || l->nrm[i][3] <= 0)
		return 0;
	return levelPointsOn(l, i, levelPainter);
}

/* decalPick(): the face triangle i is drawn as the decal of, or -1 */
static int levelPick(struct levelDecals *l, int i, int redo, int *bystrip)
{
	const float *tp = l->mesh->tris[i].p, *ni = l->nrm[i];
	const float ai = l->nrm[i][3], d2 = l->dist * l->dist;
	float mid[3];
	uint32_t keys[7];
	int numkeys = 0;
	*bystrip = 0;
	if (ai <= 0)
		return -1;
	for (int j = 0; j < 3; j++)
		mid[j] = (tp[j] + tp[3 + j] + tp[6 + j]) / 3.0f;
	for (int k = 0; k < 7; k++) {
		float p[3];
		uint32_t key;
		int seen = 0;
		for (int j = 0; j < 3; j++) {
			const float from = k == 0 ? mid[j]
			                   : k < 4 ? tp[(k - 1) * 3 + j]
			                           : (tp[(k - 4) * 3 + j] + tp[((k - 3) % 3) * 3 + j]) * 0.5f;
			p[j] = from + (mid[j] - from) * 0.1f;
		}
		key = levelDecalPointKey(l, p);
		for (int q = 0; q < numkeys; q++)
			seen |= keys[q] == key;
		if (!seen)
			keys[numkeys++] = key;
	}
	for (int c = 0; c < numkeys; c++)
		for (int e = l->head[keys[c]]; e >= 0; e = l->next[e]) {
			const int o = l->item[e];
			const float *up = l->mesh->tris[o].p, *nu = l->nrm[o];
			const int alphai = levelAlpha(l, i), alphau = levelAlpha(l, o);
			const float au = l->nrm[o][3];
			float cosang, d;
			int flat = 1, strip = 0;
			if (o == i || !levelOther(l, i, o))
				continue;
			cosang = levelDot(ni, nu);
			if (au <= 0 || (cosang < LDECAL_COS && cosang > -LDECAL_COS))
				continue;
			/* Back to back and drawn culled (markBacked(), markFights()):
			 * each side shows its own face, and a decal would show from
			 * behind as well */
			if (cosang < 0 && l->mesh->tris[i].side && l->mesh->tris[o].side)
				continue;
			for (int k = 0; k < 3 && flat; k++) {
				const float rel[3] = { tp[k * 3] - up[0], tp[k * 3 + 1] - up[1], tp[k * 3 + 2] - up[2] };
				flat = fabsf(levelDot(rel, nu)) <= l->dist;
			}
			if (!flat)
				continue;
			d = levelTriDist(l, mid, o);
			/* Two faces in one plane overlapping along a strip, neither's
			 * middle on the other: a point a tenth in from a corner or an
			 * edge lying inside the other counts */
			if (d > d2) {
				float umid[3];
				int inside = 0;
				for (int j = 0; j < 3; j++)
					umid[j] = (up[j] + up[3 + j] + up[6 + j]) / 3.0f;
				if (levelPointTriDist(umid, tp, tp + 3, tp + 6) <= d2)
					continue;
				for (int k = 0; k < 6 && !inside; k++) {
					float p[3], rel[3], off;
					for (int j = 0; j < 3; j++) {
						const float from = k < 3 ? tp[k * 3 + j] : (tp[(k - 3) * 3 + j] + tp[((k - 2) % 3) * 3 + j]) * 0.5f;
						p[j] = from + (mid[j] - from) * 0.1f;
						rel[j] = p[j] - up[j];
					}
					off = levelDot(rel, nu);
					for (int j = 0; j < 3; j++)
						p[j] -= nu[j] * off;
					/* DAB's 0.0001 square units, in Bean units */
					inside = levelTriDist(l, p, o) <= 0.0001f * d2;
				}
				if (!inside)
					continue;
				/* DAB 3c176f90 (gebeanstage.c decalPick): two cut-outs overlapping
				 * along a strip are two see-through sheets meeting, not a picture
				 * on its base: Cradle's ramp railing runs into the platform's in
				 * its plane, and as its decal the whole railing was drawn in a
				 * blended decal mode, a grey sheet where its bars were */
				if (alphai && alphau)
					continue;
				strip = 1;
			}
			if (redo && strip && l->decal[o] && l->base[o] != i)
				continue;
			/* Two blended faces: the later paints over the earlier */
			if (levelBlend(l, i) && levelBlend(l, o) && !levelLater(l, i, o))
				continue;
			if ((levelBlend(l, i) && levelBlend(l, o)) ||
			    (strip ? (alphai != alphau ? alphai > alphau : levelLater(l, i, o))
			     : levelCovered(l, i) != levelCovered(l, o) ? levelCovered(l, i)
			     : alphai != alphau ? alphai > alphau
			     : levelCovered(l, i) ? levelLater(l, i, o)
			     : ai < au * 0.999f ? 1
			     : ai <= au * 1.001f && levelLater(l, i, o))) {
				*bystrip = strip;
				return o;
			}
		}
	return -1;
}

/* A blended face lying in the plane of an opaque face too big for the grid
 * (levelDecalAdd() leaves those out, as DAB's tgridAdd() does) is its decal.
 * Dam's gorge wall ends in 48 blended triangles (texture 16, vertex alpha
 * 255 to 0) laid on the foot of the far-mountain ring (texture 46), whose
 * triangles span thousands of cells: the release draws them over that foot,
 * fading the wall into the mountains. DAB draws the ring as its backdrop, with
 * no depth, so the overlay wins there too. Undecided, the overlay was drawn
 * GL_LESS against its own plane and lost: a hard line where the wall's opaque
 * top met the ring (#250). Only exact planes count (levelCandidate()'s reach,
 * one DAB unit), and the face's middle must lie on the big face.
 * A solid face too (#269 #8): the dam top's low wall is long triangles laid
 * diagonally, past the grid's limit, and its drain grates (texture 37) lie in
 * its plane to 0.0001. Left undecided, 30 of the grates' 66 faces were drawn
 * GL_LESS against the wall and fought it frame by frame as the view swayed,
 * on the PC and the Apple TV alike. DAB has the same limit (tgridAdd()). A
 * solid face that is itself too big for the grid is left alone. */
static int levelBigBases(struct levelDecals *l)
{
	enum { G = 64 };   /* a G x G plan grid over the big faces */
	const struct gevrBeanMesh *mesh = l->mesh;
	const float d2 = l->dist * l->dist;
	float lo[2] = { 1e30f, 1e30f }, hi[2] = { -1e30f, -1e30f }, size[2];
	int *big = NULL, nbig = 0, marked = 0, *start = NULL, *item = NULL;
	for (int o = 0; o < mesh->ntris; o++) {
		if (levelBlend(l, o) || mesh->tris[o].alpha < 255 || l->nrm[o][3] <= 0 ||
		    levelDecalCells(l, o) <= LDECAL_MAX_CELLS)
			continue;
		if (!(nbig & (nbig - 1))) {
			int *grown = realloc(big, (size_t)(nbig ? nbig * 2 : 64) * sizeof(int));
			if (!grown)
				break;
			big = grown;
		}
		big[nbig++] = o;
		for (int v = 0; v < 3; v++)
			for (int a = 0; a < 2; a++) {
				const float c = mesh->tris[o].p[v * 3 + a * 2];
				lo[a] = fminf(lo[a], c);
				hi[a] = fmaxf(hi[a], c);
			}
	}
	if (!nbig)
		goto done;
	for (int a = 0; a < 2; a++)
		size[a] = fmaxf((hi[a] - lo[a]) / G, l->cell);
	/* each big face in the plan cells its box (and the reach) overlaps:
	 * counted, then laid out cell by cell */
	start = calloc(G * G + 1, sizeof(int));
	if (!start)
		goto done;
	for (int pass = 0; pass < 2; pass++) {
		for (int b = 0; b < nbig; b++) {
			const float *up = mesh->tris[big[b]].p;
			int c0[2], c1[2];
			for (int a = 0; a < 2; a++) {
				const int k = a * 2;
				const float mn = fminf(up[k], fminf(up[3 + k], up[6 + k])) - l->dist;
				const float mx = fmaxf(up[k], fmaxf(up[3 + k], up[6 + k])) + l->dist;
				c0[a] = (int)floorf((mn - lo[a]) / size[a]);
				c1[a] = (int)floorf((mx - lo[a]) / size[a]);
				c0[a] = c0[a] < 0 ? 0 : c0[a] >= G ? G - 1 : c0[a];
				c1[a] = c1[a] < 0 ? 0 : c1[a] >= G ? G - 1 : c1[a];
			}
			for (int x = c0[0]; x <= c1[0]; x++)
				for (int z = c0[1]; z <= c1[1]; z++) {
					if (pass)
						item[start[x * G + z]++] = big[b];
					else
						start[x * G + z + 1]++;
				}
		}
		if (!pass) {
			for (int c = 0; c < G * G; c++)
				start[c + 1] += start[c];
			item = malloc((size_t)(start[G * G] ? start[G * G] : 1) * sizeof(int));
			if (!item)
				goto done;
		} else {
			/* the fill moved each cell's start to its end */
			for (int c = G * G; c > 0; c--)
				start[c] = start[c - 1];
			start[0] = 0;
		}
	}
	for (int i = 0; i < mesh->ntris; i++) {
		const float *tp = mesh->tris[i].p;
		float mid[3];
		int cell[2], out = 0;
		if (l->decal[i] || l->nrm[i][3] <= 0 || (!levelBlend(l, i) && levelDecalCells(l, i) > LDECAL_MAX_CELLS))
			continue;
		for (int j = 0; j < 3; j++)
			mid[j] = (tp[j] + tp[3 + j] + tp[6 + j]) / 3.0f;
		for (int a = 0; a < 2; a++) {
			cell[a] = (int)floorf((mid[a * 2] - lo[a]) / size[a]);
			out |= cell[a] < 0 || cell[a] >= G;
		}
		if (out)
			continue;
		for (int e = start[cell[0] * G + cell[1]]; e < start[cell[0] * G + cell[1] + 1]; e++) {
			const int o = item[e];
			if (!levelCandidate(l, i, l->nrm[i], o) || levelTriDist(l, mid, o) > d2)
				continue;
			l->decal[i] = 1;
			l->base[i] = o;
			marked++;
			break;
		}
	}
done:
	free(big);
	free(start);
	free(item);
	return marked;
}

/* DAB markCandidate(MARKFILTER_BACKED, MARKFILTER_FIGHTS): a face o turned
 * the other way in i's plane, not of the translucent layer; for a sheet
 * (backed), solid with solid and cut-out with cut-out */
static int levelSideCandidate(const struct levelDecals *l, int i, int o, int backed)
{
	const float *nu = l->nrm[o], *tp = l->mesh->tris[i].p, *up = l->mesh->tris[o].p;
	if (o == i || nu[3] <= 0 || levelDot(l->nrm[i], nu) > -LDECAL_COS || levelBlend(l, o) ||
	    l->mesh->tris[o].alpha < 255)
		return 0;
	if (backed && levelAlpha(l, o) != levelAlpha(l, i))
		return 0;
	for (int k = 0; k < 3; k++) {
		const float rel[3] = { tp[k * 3] - up[0], tp[k * 3 + 1] - up[1], tp[k * 3 + 2] - up[2] };
		if (fabsf(levelDot(rel, nu)) > l->dist)
			return 0;
	}
	return 1;
}

/* DAB markPointsOn() for markBacked() (all) and markFights() (any): triangle
 * i's middle and its corners pulled a tenth of the way in, on such a face */
static int levelSideOn(const struct levelDecals *l, int i, int backed)
{
	const float *p = l->mesh->tris[i].p;
	float pts[4][3];
	for (int j = 0; j < 3; j++)
		pts[3][j] = (p[j] + p[3 + j] + p[6 + j]) / 3.0f;
	for (int k = 0; k < 3; k++)
		for (int j = 0; j < 3; j++)
			pts[k][j] = p[k * 3 + j] + (pts[3][j] - p[k * 3 + j]) * 0.1f;
	for (int k = 0; k < 4; k++) {
		int hit = 0;
		for (int e = l->head[levelDecalPointKey(l, pts[k])]; e >= 0 && !hit; e = l->next[e]) {
			const int o = l->item[e];
			hit = levelSideCandidate(l, i, o, backed) && levelTriDist(l, pts[k], o) <= l->dist * l->dist;
		}
		if (backed && !hit)
			return 0;
		if (!backed && hit)
			return 1;
	}
	return backed;
}

/* DAB markBacked() and markFights(). 4J built decks, treads and walls as
 * single planes, some with a second face the other way in the same plane,
 * and a level is drawn two-sided, so from either side the far face fought
 * the near one. A face wholly covered by faces the other way is one side of
 * a sheet, drawn culled (BACKED); one covered over part of it is drawn
 * culled and then its back on its own, pushed away from the eye, so a back
 * with no face over it still shows (FIGHTS; gevrBeanEmitList(), gfx_pc.cpp).
 * Aztec's mural wall and the sloped corridor wall behind it share z = 525,
 * and the corridor's grey fought the mural in a hatch under the ceiling
 * (#252). The translucent layer is left alone. */
static void markLevelSides(struct levelDecals *l, struct gevrBeanMesh *mesh)
{
	int count[3] = { 0, 0, 0 };
	for (int i = 0; i < mesh->ntris; i++)
		mesh->tris[i].side = 0;
	for (int side = GEVR_BEAN_SIDE_BACKED; side <= GEVR_BEAN_SIDE_FIGHTS; side++)
		for (int i = 0; i < mesh->ntris; i++) {
			struct gevrBeanTri *t = &mesh->tris[i];
			if (t->side || levelBlend(l, i) || t->alpha < 255 || l->nrm[i][3] <= 0)
				continue;
			if (levelSideOn(l, i, side == GEVR_BEAN_SIDE_BACKED)) {
				t->side = (uint8_t)side;
				count[side]++;
			}
		}
	if (count[GEVR_BEAN_SIDE_BACKED] || count[GEVR_BEAN_SIDE_FIGHTS])
		GEVR_BEAN_LOG("gevr bean: %d faces of two-faced sheets drawn culled, %d back to back over part drawn face then back\n",
		              count[GEVR_BEAN_SIDE_BACKED], count[GEVR_BEAN_SIDE_FIGHTS]);
}

static void markLevelDecals(struct gevrBeanMesh *mesh, const uint8_t *pass, int npass, const uint8_t *texAlpha,
		float scale)
{
	struct levelDecals l;
	const int n = mesh->ntris;
	uint8_t *bystrip = n ? calloc((size_t)n, 1) : NULL;
	memset(&l, 0, sizeof(l));
	l.mesh = mesh;
	l.pass = pass;
	l.npass = pass ? npass : 0;
	l.texAlpha = texAlpha;
	l.dist = LDECAL_DIST / (scale > 0.0f ? scale : 1.0f);
	l.cell = LDECAL_CELL / (scale > 0.0f ? scale : 1.0f);
	l.nrm = n ? malloc((size_t)n * sizeof(*l.nrm)) : NULL;
	l.shade = n ? malloc((size_t)n * sizeof(float)) : NULL;
	l.decal = n ? calloc((size_t)n, 1) : NULL;
	l.full = n ? malloc((size_t)n) : NULL;
	l.base = n ? malloc((size_t)n * sizeof(int)) : NULL;
	l.head = malloc(sizeof(int) << LDECAL_GRID_BITS);
	if (!bystrip || !l.nrm || !l.shade || !l.decal || !l.full || !l.base || !l.head)
		goto done;
	for (int i = 0; i < (1 << LDECAL_GRID_BITS); i++)
		l.head[i] = -1;
	memset(l.full, -1, (size_t)n);
	for (int i = 0; i < n; i++) {
		const uint8_t *c = mesh->tris[i].rgba;
		l.nrm[i][3] = triNormalArea(mesh->tris[i].p, l.nrm[i]);
		l.shade[i] = (float)(c[0] + c[1] + c[2] + c[4] + c[5] + c[6] + c[8] + c[9] + c[10]) / 9.0f;
		l.base[i] = -1;
	}
	for (int i = 0; i < n; i++)
		levelDecalAdd(&l, i);
	/* DAB's build: markBacked(), markFights(), then markDecals() */
	markLevelSides(&l, mesh);
	for (int i = 0; i < n; i++) {
		int strip, o;
		if (!(i & 2047))
			gevrBeanLoadingTick(-1.0f);
		if (l.decal[i])
			continue;
		o = levelPick(&l, i, 0, &strip);
		if (o >= 0) {
			l.decal[i] = 1;
			l.base[i] = o;
			bystrip[i] = (uint8_t)strip;
		}
	}
	/* A face made the decal along a strip of a face that is itself a decal
	 * is decided again without that pick, until nothing changes */
	for (int round = 0; round < 4; round++) {
		int changed = 0;
		for (int i = 0; i < n; i++) {
			const int o = l.base[i];
			int strip, b;
			if (!bystrip[i] || !l.decal[i] || o < 0 || o >= n || !l.decal[o] || l.base[o] == i)
				continue;
			l.decal[i] = 0;
			l.base[i] = -1;
			bystrip[i] = 0;
			changed++;
			b = levelPick(&l, i, 1, &strip);
			if (b >= 0) {
				l.decal[i] = 1;
				l.base[i] = b;
				bystrip[i] = (uint8_t)strip;
			}
		}
		if (!changed)
			break;
	}
	{
		const int big = levelBigBases(&l);
		if (big)
			GEVR_BEAN_LOG("gevr bean: %d faces on faces too big for the decal grid drawn as their decals\n", big);
	}
	/* A twin stays marked: it is drawn blended over its own draw */
	for (int i = 0; i < n; i++)
		mesh->tris[i].flags = (uint8_t)((mesh->tris[i].flags & ~(GEVR_BEAN_F_DECAL | GEVR_BEAN_F_PAINTED)) |
		                                (l.decal[i] || levelTwin(&l, i) ? GEVR_BEAN_F_DECAL : 0) |
		                                (levelPainted(&l, i) ? GEVR_BEAN_F_PAINTED : 0));
done:
	free(bystrip);
	free(l.nrm);
	free(l.shade);
	free(l.decal);
	free(l.full);
	free(l.base);
	free(l.head);
	free(l.next);
	free(l.item);
}

/* DAB gebeanstage.c paintUnlit() (cc90f36, port/licenses/dabs-mod.txt):
 * triangles whose three corners are opaque black where the level round them
 * is lit. Rare baked no light into a few faces they did not expect to be
 * seen, and the release draws them solid black: in Aztec a block filling a
 * wall's corner at the top of a shaft drew a black L across the corner (DAB
 * F3 20260929-055243), and beside the shuttle bay a black slab stood on the
 * wall (user report, 2026-11-15). Such a face takes the light of the nearest
 * lit face (one in its own plane, facing its way, before any other); one with
 * no picture laid on it (the same UV at every corner) takes that face's
 * picture too, carried on across it. A picture black on much of its use is
 * dark on purpose (Aztec's pit, a recess), and so is a cut-out under a cast
 * shadow (markLevelShadows()). A plain face it lights is flagged: the stage
 * puts its black back where GoldenEye's own surface is dark too
 * (gevr_bean_world.c). Before the decals are matched, as in DAB.
 *
 * Plain faces (no UV, no picture of their own) are asked after the decals
 * are matched (plainPass): lit and carried on, Aztec's slab beside the
 * shuttle bay was the wall's own picture in the wall's plane, matched as no
 * decal, and once the plain face lost the picture again (fixPlainLevelFaces)
 * it fought the wall in grey (user, 2026-11-15). A black plain face that is
 * a decal lies on a whole surface: it is only flagged, and the stage leaves
 * it out where GoldenEye's surface is lit, as DAB leaves out the white plain
 * decals (fixPlainLevelFaces()), and keeps it black where that is dark. */
#define UNLIT_SHARE 0.05f   /* a picture black on more than this share of its faces is dark on purpose */
#define UNLIT_REACH 400.0f  /* how far a lit face is looked for, in DAB's units (the file's x the level's scale) */

static const float (*s_unlitMid)[3];

static int unlitCmp(const void *a, const void *b)
{
	const float xa = s_unlitMid[*(const int *)a][0], xb = s_unlitMid[*(const int *)b][0];
	return (xa > xb) - (xa < xb);
}

static int unlitBlack(const struct gevrBeanTri *t)
{
	for (int k = 0; k < 3; k++)
		if (t->rgba[k * 4] || t->rgba[k * 4 + 1] || t->rgba[k * 4 + 2] || t->rgba[k * 4 + 3] != 255)
			return 0;
	return 1;
}

static float unlitNormal(const float *p, float n[3])
{
	const float e1[3] = { p[3] - p[0], p[4] - p[1], p[5] - p[2] };
	const float e2[3] = { p[6] - p[0], p[7] - p[1], p[8] - p[2] };
	n[0] = e1[1] * e2[2] - e1[2] * e2[1];
	n[1] = e1[2] * e2[0] - e1[0] * e2[2];
	n[2] = e1[0] * e2[1] - e1[1] * e2[0];
	const float len = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
	if (len > 0)
		for (int k = 0; k < 3; k++) n[k] /= len;
	return len * 0.5f;
}

static int paintLevelUnlit(struct gevrBeanMesh *mesh, const uint8_t *pass, int npass, const uint8_t *texAlpha,
		float scale, int plainPass)
{
	const int num = mesh->ntris;
	int *total = calloc(MAX_TEX + 1, sizeof(int)), *black = calloc(MAX_TEX + 1, sizeof(int));
	float (*mid)[3] = malloc(sizeof(*mid) * (num ? num : 1));
	int *byx = malloc(sizeof(int) * (num ? num : 1));
	int painted = 0;
	/* DAB's distances are in the file's units times the level's scale */
	const float reach = UNLIT_REACH / scale, plane = 1.0f / scale;
	if (!total || !black || !mid || !byx) {
		free(total);
		free(black);
		free(mid);
		free(byx);
		return 0;
	}
	for (int t = 0; t < num; t++) {
		const struct gevrBeanTri *tri = &mesh->tris[t];
		const int slot = tri->tex >= 0 && tri->tex < MAX_TEX ? tri->tex : MAX_TEX;
		for (int j = 0; j < 3; j++)
			mid[t][j] = (tri->p[j] + tri->p[3 + j] + tri->p[6 + j]) / 3.0f;
		total[slot]++;
		if (unlitBlack(tri))
			black[slot]++;
		byx[t] = t;
	}
	/* faces in order along x, so that only those within reach are looked at */
	s_unlitMid = (const float (*)[3])mid;
	qsort(byx, num, sizeof(int), unlitCmp);
	for (int t = 0; t < num; t++) {
		struct gevrBeanTri *tri = &mesh->tris[t];
		const int slot = tri->tex >= 0 && tri->tex < MAX_TEX ? tri->tex : MAX_TEX;
		const int bare = tri->uv[0] == tri->uv[2] && tri->uv[0] == tri->uv[4]
			&& tri->uv[1] == tri->uv[3] && tri->uv[1] == tri->uv[5];
		const int alpha = tri->tex >= 0 && tri->tex < MAX_TEX && texAlpha[tri->tex];
		float n[3], best = reach * reach;
		int from = -1;
		if (!unlitBlack(tri) || !(tri->flags & GEVR_BEAN_F_PLAIN) != !plainPass
				|| (!bare && black[slot] > total[slot] * UNLIT_SHARE) || alpha
				|| unlitNormal(tri->p, n) <= 0.0f)
			continue;
		if (plainPass && (tri->flags & GEVR_BEAN_F_DECAL)) {
			tri->flags |= GEVR_BEAN_F_UNLITPLAIN;
			painted++;
			continue;
		}
		/* the nearest lit face; one in the same plane, facing the same way,
		 * before any other, whose picture then carries straight on */
		for (int round = 0; round < 2 && from < 0; round++) {
			int lo = 0, hi = num;
			while (lo < hi) {
				const int m = (lo + hi) / 2;
				if (mid[byx[m]][0] < mid[t][0] - reach)
					lo = m + 1;
				else
					hi = m;
			}
			for (int i = lo; i < num && mid[byx[i]][0] <= mid[t][0] + reach; i++) {
				const int u = byx[i];
				const struct gevrBeanTri *o = &mesh->tris[u];
				const float d[3] = { mid[u][0] - mid[t][0], mid[u][1] - mid[t][1], mid[u][2] - mid[t][2] };
				const float dist = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
				float no[3];
				if (u == t || dist >= best || unlitBlack(o) || o->tex < 0 || (o->tex < MAX_TEX && texAlpha[o->tex])
						|| (u < npass && (pass[u] & LDECAL_PASS_BLEND)) || unlitNormal(o->p, no) <= 0.0f)
					continue;
				if (round == 0) {
					const float off[3] = { o->p[0] - tri->p[0], o->p[1] - tri->p[1], o->p[2] - tri->p[2] };
					if (n[0] * no[0] + n[1] * no[1] + n[2] * no[2] < 0.99f
							|| fabsf(off[0] * n[0] + off[1] * n[1] + off[2] * n[2]) > plane)
						continue;
				}
				best = dist;
				from = u;
			}
		}
		if (from < 0)
			continue;
		const struct gevrBeanTri *o = &mesh->tris[from];
		if (bare && !plainPass) {
			/* o's picture laid on as o has it: each corner put in o's plane
			 * and given the UV o's own corners make there */
			float e1[3], e2[3];
			for (int j = 0; j < 3; j++) {
				e1[j] = o->p[3 + j] - o->p[j];
				e2[j] = o->p[6 + j] - o->p[j];
			}
			const float d00 = e1[0] * e1[0] + e1[1] * e1[1] + e1[2] * e1[2];
			const float d01 = e1[0] * e2[0] + e1[1] * e2[1] + e1[2] * e2[2];
			const float d11 = e2[0] * e2[0] + e2[1] * e2[1] + e2[2] * e2[2];
			const float den = d00 * d11 - d01 * d01;
			if (den == 0.0f)
				continue;
			for (int k = 0; k < 3; k++) {
				const float p[3] = { tri->p[k * 3] - o->p[0], tri->p[k * 3 + 1] - o->p[1], tri->p[k * 3 + 2] - o->p[2] };
				const float d20 = p[0] * e1[0] + p[1] * e1[1] + p[2] * e1[2];
				const float d21 = p[0] * e2[0] + p[1] * e2[1] + p[2] * e2[2];
				const float v = (d11 * d20 - d01 * d21) / den, w = (d00 * d21 - d01 * d20) / den;
				for (int j = 0; j < 2; j++)
					tri->uv[k * 2 + j] = o->uv[j] + v * (o->uv[2 + j] - o->uv[j]) + w * (o->uv[4 + j] - o->uv[j]);
			}
			tri->tex = o->tex;
		}
		for (int j = 0; j < 3; j++) {
			const int c = (o->rgba[j] + o->rgba[4 + j] + o->rgba[8 + j]) / 3;
			for (int k = 0; k < 3; k++)
				tri->rgba[k * 4 + j] = (uint8_t)c;
		}
		if (tri->flags & GEVR_BEAN_F_PLAIN)
			tri->flags |= GEVR_BEAN_F_UNLITPLAIN;
		painted++;
	}
	free(byx);
	free(total);
	free(black);
	free(mid);
	return painted;
}

/*
 * DAB gebeanstage.c dropTwins() (port/licenses/dabs-mod.txt): opaque triangles
 * the release's draws repeat corner for corner in another picture, of which it
 * shows only the first it draws. Its level draws in its stream's order, the
 * opaque pass with the depth test LESS: a second triangle at exactly the first
 * one's depth fails it everywhere and is never seen. Facility's walls carry
 * GoldenEye's yellow and black hazard stripes this way, under the concrete the
 * release shows, and Dam's, Runway's and Frigate's have more (445 twins over
 * the levels). The decal pass took both as lying wholly on each other and drew
 * the later one on top. A blended twin is kept (the blended pass wins its ties)
 * and left to the decal pass; so is the next twin under a first that is a
 * cut-out, which shows where the cut-out is clear (the Cradle's walkway plate
 * under its braces); and a twin in the same picture and colour is drawn the
 * same anyway. Corners compared to the bit, as the release's buffers have
 * them. Before the level's other passes, its pass bytes compacted with it.
 */
struct twinKey {
	float c[9];
	int tri;
};

static int twinCornerCmp(const void *a, const void *b)
{
	return memcmp(a, b, 3 * sizeof(float));
}

static int twinCmp(const void *a, const void *b)
{
	const struct twinKey *x = a, *y = b;
	const int r = memcmp(x->c, y->c, sizeof(x->c));
	return r ? r : (x->tri > y->tri) - (x->tri < y->tri);
}

static int dropLevelTwins(struct gevrBeanMesh *mesh, uint8_t *pass, int npass, const uint8_t *texAlpha)
{
	const int n = mesh->ntris;
	struct twinKey *keys = malloc((size_t)(n > 0 ? n : 1) * sizeof(*keys));
	uint8_t *drop = calloc((size_t)(n > 0 ? n : 1), 1);
	int dropped = 0, kept = 0;
	if (!keys || !drop) {
		free(keys);
		free(drop);
		return 0;
	}
	for (int t = 0; t < n; t++) {
		float corner[3][3];
		memcpy(corner, mesh->tris[t].p, sizeof(corner));
		qsort(corner, 3, sizeof(corner[0]), twinCornerCmp);
		memcpy(keys[t].c, corner, sizeof(keys[t].c));
		keys[t].tri = t;
	}
	qsort(keys, (size_t)n, sizeof(*keys), twinCmp);
/* blended, or a plain shader-only overlay fixPlainLevelFaces() may leave out */
#define TWIN_BLEND(t) (((t) < npass && (pass[(t)] & LDECAL_PASS_BLEND)) || (mesh->tris[(t)].flags & GEVR_BEAN_F_PLAIN))
	for (int a = 0; a < n;) {
		int b = a + 1, first = -1, second = -1;
		while (b < n && !memcmp(keys[b].c, keys[a].c, sizeof(keys[a].c)))
			b++;
		/* of the opaque ones, the one the release draws first */
		for (int k = a; k < b; k++) {
			const int t = keys[k].tri;
			if (!TWIN_BLEND(t) && (first < 0 || t < first))
				first = t;
		}
		/* a first that is a cut-out shows the next one where it is clear */
		if (first >= 0 && mesh->tris[first].alphatest && mesh->tris[first].tex >= 0 &&
		    mesh->tris[first].tex < MAX_TEX && texAlpha[mesh->tris[first].tex])
			for (int k = a; k < b; k++) {
				const int t = keys[k].tri;
				if (t != first && !TWIN_BLEND(t) && mesh->tris[t].tex != mesh->tris[first].tex &&
				    (second < 0 || t < second))
					second = t;
			}
		for (int k = a; k < b && first >= 0; k++) {
			const int t = keys[k].tri;
			if (t == first || t == second || TWIN_BLEND(t))
				continue;
			if (mesh->tris[t].tex != mesh->tris[first].tex ||
			    memcmp(mesh->tris[t].rgba, mesh->tris[first].rgba, sizeof(mesh->tris[t].rgba))) {
				drop[t] = 1;
				dropped++;
			}
		}
		a = b;
	}
#undef TWIN_BLEND
	for (int t = 0; t < n && dropped; t++) {
		if (drop[t])
			continue;
		if (kept != t) {
			mesh->tris[kept] = mesh->tris[t];
			if (kept < npass)
				pass[kept] = t < npass ? pass[t] : 0;
		}
		kept++;
	}
	if (dropped) {
		for (int t = kept; t < npass; t++)
			pass[t] = 0;
		mesh->ntris = kept;
	}
	free(keys);
	free(drop);
	return dropped;
}

/* DAB gebeanLevelTriangles()/gebeanstage.c (aae28c8): a draw without UVs
 * or a material since its vertex shader was set has no picture of its own.
 * Bunker's helipad has 107 white triangles shaded entirely by that shader.
 * Sampling the preceding draw's picture at (0,0) painted a flat grey band
 * over the textured pad. Drop these white overlays only after identifying
 * their underlying surface; other plain faces retain their vertex colours.
 * The blended faces a later blended one paints over (levelPainted()) go too;
 * their count is returned. After markLevelShadows(), which reads pass[] by
 * the triangles' indices. */
static int fixPlainLevelFaces(struct gevrBeanMesh *mesh)
{
	int kept = 0, painted = 0;
	for (int i = 0; i < mesh->ntris; i++) {
		struct gevrBeanTri *t = &mesh->tris[i];
		if (t->flags & GEVR_BEAN_F_PAINTED) {
			painted++;
			continue;
		}
		if (t->flags & GEVR_BEAN_F_PLAIN) {
			int white = 1;
			for (int k = 0; k < 12; k++) white &= t->rgba[k] == 255;
			if (white && (t->flags & GEVR_BEAN_F_DECAL)) continue;
			t->tex = -1;
			t->reflection = NULL;
		}
		if (kept != i) mesh->tris[kept] = *t;
		kept++;
	}
	mesh->ntris = kept;
	return painted;
}

/* A picture the level lays only as decals, each a whole copy of it (a poster,
 * a sign), but some of whose faces Rare left with every corner on one point
 * of it: drawn, such a face is a flat patch of one colour. Three posters on
 * the Streets wall at x 1750 (the propaganda poster and two newspapers) drew
 * as red and blue-grey cards (user, 2026-11-05); over all the release's levels
 * they are the only such faces. Each takes the picture as a whole copy on a
 * wall lays it - which way up, which way round, the same repeat - stretched
 * over its own face's extent. */
#define POSTER_FLAT_UV 0.005f
static float posterUvArea(const float *uv)
{
	return fabsf((uv[2] - uv[0]) * (uv[5] - uv[1]) - (uv[4] - uv[0]) * (uv[3] - uv[1])) * 0.5f;
}
static void posterUvSpan(const float *uv, float span[2])
{
	for (int k = 0; k < 2; k++) {
		float lo = fminf(uv[k], fminf(uv[2 + k], uv[4 + k])), hi = fmaxf(uv[k], fmaxf(uv[2 + k], uv[4 + k]));
		span[k] = hi - lo;
	}
}
static int posterFlat(const struct gevrBeanTri *t)
{
	float n[3], span[2];
	posterUvSpan(t->uv, span);
	return triNormalArea(t->p, n) > 50.0f && posterUvArea(t->uv) < POSTER_FLAT_UV && (span[0] < 0.1f || span[1] < 0.1f);
}
static int posterWhole(const struct gevrBeanTri *t)
{
	float span[2];
	posterUvSpan(t->uv, span);
	return span[0] > 0.9f && span[1] > 0.9f;
}
/* A point's place on a wall: across it (to the right seen from its front) and down it */
static void posterWallPlace(const float *n, const float *p, float *across, float *down)
{
	float right[3] = { n[2], 0.0f, -n[0] }, len = sqrtf(n[0] * n[0] + n[2] * n[2]);
	*across = (p[0] * right[0] + p[2] * right[2]) / len;
	*down = -p[1];
}
/* The faces of picture t on face i's plane and within a poster's reach of it */
static int posterSame(const struct gevrBeanMesh *mesh, int i, int o, int flat)
{
	const struct gevrBeanTri *a = &mesh->tris[i], *b = &mesh->tris[o];
	float na[3], nb[3], d = 0.0f, gap = 0.0f;
	if (b->tex != a->tex || !(b->flags & GEVR_BEAN_F_DECAL) || posterFlat(b) != flat)
		return 0;
	triNormalArea(a->p, na);
	triNormalArea(b->p, nb);
	for (int k = 0; k < 3; k++) {
		d += (b->p[k] - a->p[k]) * na[k];
		gap += ((b->p[k] + b->p[3 + k] + b->p[6 + k]) - (a->p[k] + a->p[3 + k] + a->p[6 + k])) *
		       ((b->p[k] + b->p[3 + k] + b->p[6 + k]) - (a->p[k] + a->p[3 + k] + a->p[6 + k])) / 9.0f;
	}
	return na[0] * nb[0] + na[1] * nb[1] + na[2] * nb[2] > 0.99f && fabsf(d) < 1.0f && gap < 80.0f * 80.0f;
}
/* The box on its wall of face i's copy: [across lo, down lo, across hi, down hi] */
static void posterBox(const struct gevrBeanMesh *mesh, int i, int flat, float box[4])
{
	float n[3];
	triNormalArea(mesh->tris[i].p, n);
	box[0] = box[1] = 1e30f;
	box[2] = box[3] = -1e30f;
	for (int o = 0; o < mesh->ntris; o++) {
		if (o != i && !posterSame(mesh, i, o, flat))
			continue;
		for (int c = 0; c < 3; c++) {
			float x, y;
			posterWallPlace(n, &mesh->tris[o].p[c * 3], &x, &y);
			box[0] = fminf(box[0], x);
			box[1] = fminf(box[1], y);
			box[2] = fmaxf(box[2], x);
			box[3] = fmaxf(box[3], y);
		}
	}
}
/* Decals laid over decals on one wall: Streets' propaganda poster over a
 * newspaper (players, test.17: "where they overlap they glitch out over each
 * other"). An opaque or cut-out decal writes depth (gevr_bean.c's decal render
 * modes, as Dab's Mod's materials do) and every decal stands the same distance
 * off its wall (fillEmit), so where two overlap their depths tie and the pixels
 * between them flicker. The N64 and the XBLA release draw the later one over
 * the earlier; here each decal whose inside overlaps an earlier one on its
 * plane stands DECAL_LAYER_LIFT further out than it, so it wins every pixel.
 * Faces only touching (a poster's two halves) are not stacked. */
#define DECAL_LAYER_LIFT 0.5f
#define DECAL_LAYER_MAX 4
static int decalStacks(const struct gevrBeanTri *t)
{
	return (t->flags & GEVR_BEAN_F_DECAL) && t->alpha == 255;
}
/* Whether two triangles on one plane (2D corners, x y pairs) overlap inside,
 * by more than a sliver along every edge's normal */
static int decalOverlap(const float *a, const float *b)
{
	const float *tri[2] = { a, b };
	for (int s = 0; s < 2; s++)
		for (int e = 0; e < 3; e++) {
			const float *p = &tri[s][e * 2], *q = &tri[s][((e + 1) % 3) * 2];
			const float ax = q[1] - p[1], ay = p[0] - q[0], len = sqrtf(ax * ax + ay * ay);
			if (!(len > 0.0f))
				return 0;
			float lo[2] = { 1e30f, 1e30f }, hi[2] = { -1e30f, -1e30f };
			for (int t = 0; t < 2; t++)
				for (int c = 0; c < 3; c++) {
					const float d = (tri[t][c * 2] * ax + tri[t][c * 2 + 1] * ay) / len;
					lo[t] = fminf(lo[t], d);
					hi[t] = fmaxf(hi[t], d);
				}
			if (hi[0] <= lo[1] + 0.05f || hi[1] <= lo[0] + 0.05f)
				return 0;
		}
	return 1;
}
static int liftStackedDecals(struct gevrBeanMesh *mesh)
{
	int m = 0, lifted = 0;
	for (int i = 0; i < mesh->ntris; i++)
		m += decalStacks(&mesh->tris[i]);
	if (m < 2)
		return 0;
	int *idx = malloc((size_t)m * sizeof(*idx));
	uint8_t *layer = calloc((size_t)m, 1);
	float (*nrm)[4] = malloc((size_t)m * sizeof(*nrm));   /* unit normal, distance from the origin */
	float (*flat)[6] = malloc((size_t)m * sizeof(*flat));  /* corners on the plane's own axes */
	float (*box)[6] = malloc((size_t)m * sizeof(*box));    /* min xyz, max xyz */
	if (!idx || !layer || !nrm || !flat || !box) {
		free(idx); free(layer); free(nrm); free(flat); free(box);
		return 0;
	}
	m = 0;
	for (int i = 0; i < mesh->ntris; i++)
		if (decalStacks(&mesh->tris[i]))
			idx[m++] = i;
	for (int a = 0; a < m; a++) {
		const float *p = mesh->tris[idx[a]].p;
		float n[3], u[3], v[3];
		triNormalArea(p, n);
		/* the plane's axes: u across it, v = n x u */
		const float ref[3] = { fabsf(n[1]) < 0.9f ? 0.0f : 1.0f, fabsf(n[1]) < 0.9f ? 1.0f : 0.0f, 0.0f };
		u[0] = ref[1] * n[2] - ref[2] * n[1];
		u[1] = ref[2] * n[0] - ref[0] * n[2];
		u[2] = ref[0] * n[1] - ref[1] * n[0];
		const float ul = sqrtf(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);
		for (int k = 0; k < 3; k++) u[k] = ul > 0.0f ? u[k] / ul : 0.0f;
		v[0] = n[1] * u[2] - n[2] * u[1];
		v[1] = n[2] * u[0] - n[0] * u[2];
		v[2] = n[0] * u[1] - n[1] * u[0];
		nrm[a][0] = n[0]; nrm[a][1] = n[1]; nrm[a][2] = n[2];
		nrm[a][3] = n[0] * p[0] + n[1] * p[1] + n[2] * p[2];
		for (int k = 0; k < 3; k++) { box[a][k] = 1e30f; box[a][3 + k] = -1e30f; }
		for (int c = 0; c < 3; c++) {
			const float *q = &p[c * 3];
			flat[a][c * 2] = q[0] * u[0] + q[1] * u[1] + q[2] * u[2];
			flat[a][c * 2 + 1] = q[0] * v[0] + q[1] * v[1] + q[2] * v[2];
			for (int k = 0; k < 3; k++) {
				box[a][k] = fminf(box[a][k], q[k]);
				box[a][3 + k] = fmaxf(box[a][3 + k], q[k]);
			}
		}
	}
	/* in the level's order: a later decal over an earlier one stands above it */
	for (int a = 1; a < m; a++)
		for (int b = 0; b < a; b++) {
			if (layer[a] > layer[b] || layer[b] >= DECAL_LAYER_MAX)
				continue;
			int apart = 0;
			for (int k = 0; k < 3 && !apart; k++)
				apart = box[a][k] > box[b][3 + k] + 0.5f || box[b][k] > box[a][3 + k] + 0.5f;
			if (apart || nrm[a][0] * nrm[b][0] + nrm[a][1] * nrm[b][1] + nrm[a][2] * nrm[b][2] < 0.99f)
				continue;
			const float *q = mesh->tris[idx[b]].p;
			const float off = nrm[a][0] * q[0] + nrm[a][1] * q[1] + nrm[a][2] * q[2] - nrm[a][3];
			if (fabsf(off) > 0.5f)
				continue;
			/* b's corners on a's axes */
			float bf[6];
			const float *ap = mesh->tris[idx[a]].p;
			float n[3] = { nrm[a][0], nrm[a][1], nrm[a][2] }, u[3], v[3];
			const float ref[3] = { fabsf(n[1]) < 0.9f ? 0.0f : 1.0f, fabsf(n[1]) < 0.9f ? 1.0f : 0.0f, 0.0f };
			u[0] = ref[1] * n[2] - ref[2] * n[1];
			u[1] = ref[2] * n[0] - ref[0] * n[2];
			u[2] = ref[0] * n[1] - ref[1] * n[0];
			const float ul = sqrtf(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);
			for (int k = 0; k < 3; k++) u[k] = ul > 0.0f ? u[k] / ul : 0.0f;
			v[0] = n[1] * u[2] - n[2] * u[1];
			v[1] = n[2] * u[0] - n[0] * u[2];
			v[2] = n[0] * u[1] - n[1] * u[0];
			for (int c = 0; c < 3; c++) {
				bf[c * 2] = q[c * 3] * u[0] + q[c * 3 + 1] * u[1] + q[c * 3 + 2] * u[2];
				bf[c * 2 + 1] = q[c * 3] * v[0] + q[c * 3 + 1] * v[1] + q[c * 3 + 2] * v[2];
			}
			(void)ap;
			if (decalOverlap(flat[a], bf))
				layer[a] = (uint8_t)(layer[b] + 1);
		}
	for (int a = 0; a < m; a++) {
		if (!layer[a])
			continue;
		struct gevrBeanTri *t = &mesh->tris[idx[a]];
		for (int c = 0; c < 3; c++)
			for (int k = 0; k < 3; k++)
				t->p[c * 3 + k] += nrm[a][k] * DECAL_LAYER_LIFT * layer[a];
		lifted++;
	}
	free(idx); free(layer); free(nrm); free(flat); free(box);
	return lifted;
}

static int fixFlatPosters(struct gevrBeanMesh *mesh)
{
	int fixed = 0;
	for (int t = 0; t < mesh->ntex; t++) {
		int n = 0, decals = 0, whole = 0, flat = 0, donor = -1;
		for (int i = 0; i < mesh->ntris; i++) {
			const struct gevrBeanTri *tri = &mesh->tris[i];
			float nrm[3];
			if (tri->tex != t)
				continue;
			n++;
			decals += (tri->flags & GEVR_BEAN_F_DECAL) != 0;
			if (posterFlat(tri)) {
				flat++;
				continue;
			}
			whole += posterWhole(tri);
			triNormalArea(tri->p, nrm);
			if (donor < 0 && posterWhole(tri) && (tri->flags & GEVR_BEAN_F_DECAL) && fabsf(nrm[1]) < 0.1f)
				donor = i;
		}
		if (!flat || decals != n || donor < 0 || whole * 4 < (n - flat) * 3)
			continue;
		/* the donor copy's picture as a function of its place on its wall */
		const struct gevrBeanTri *d = &mesh->tris[donor];
		float dn[3], dx[3], dy[3], dbox[4], m[2][3];
		triNormalArea(d->p, dn);
		for (int c = 0; c < 3; c++)
			posterWallPlace(dn, &d->p[c * 3], &dx[c], &dy[c]);
		const float det = (dx[1] - dx[0]) * (dy[2] - dy[0]) - (dx[2] - dx[0]) * (dy[1] - dy[0]);
		if (fabsf(det) < 1e-3f)
			continue;
		for (int k = 0; k < 2; k++) {
			const float du1 = d->uv[2 + k] - d->uv[k], du2 = d->uv[4 + k] - d->uv[k];
			m[k][1] = (du1 * (dy[2] - dy[0]) - du2 * (dy[1] - dy[0])) / det;
			m[k][2] = (du2 * (dx[1] - dx[0]) - du1 * (dx[2] - dx[0])) / det;
			m[k][0] = d->uv[k] - m[k][1] * dx[0] - m[k][2] * dy[0];
		}
		posterBox(mesh, donor, 0, dbox);
		float (*uvs)[6] = calloc((size_t)mesh->ntris, sizeof(*uvs));
		uint8_t *redo = calloc((size_t)mesh->ntris, 1);
		if (!uvs || !redo) {
			free(uvs);
			free(redo);
			return fixed;
		}
		/* every face's new place in the picture first: a face set right
		 * would leave its partner's box */
		for (int i = 0; i < mesh->ntris; i++) {
			const struct gevrBeanTri *tri = &mesh->tris[i];
			float nrm[3], box[4];
			if (tri->tex != t || !posterFlat(tri))
				continue;
			triNormalArea(tri->p, nrm);
			if (fabsf(nrm[1]) >= 0.1f)
				continue;
			posterBox(mesh, i, 1, box);
			if (!(box[2] - box[0] > 1.0f && box[3] - box[1] > 1.0f))
				continue;
			float uv[6];
			for (int c = 0; c < 3; c++) {
				float x, y;
				posterWallPlace(nrm, &tri->p[c * 3], &x, &y);
				x = dbox[0] + (x - box[0]) / (box[2] - box[0]) * (dbox[2] - dbox[0]);
				y = dbox[1] + (y - box[1]) / (box[3] - box[1]) * (dbox[3] - dbox[1]);
				for (int k = 0; k < 2; k++)
					uv[c * 2 + k] = m[k][0] + m[k][1] * x + m[k][2] * y;
			}
			memcpy(uvs[i], uv, sizeof(uv));
			redo[i] = 1;
		}
		for (int i = 0; i < mesh->ntris; i++)
			if (redo[i]) {
				memcpy(mesh->tris[i].uv, uvs[i], sizeof(uvs[i]));
				fixed++;
			}
		free(uvs);
		free(redo);
	}
	return fixed;
}

/* DAB gebeanstage.c markShadows(): a cast shadow is a decal whose corners
 * are all opaque black. Rare's release lays the thing's own picture flat under
 * it in black - the cell bars on Bunker's corridor floor, Archives' ceiling
 * fan - and draws it solid, a hard black cut-out; so is a black decal in the
 * blended pass whose picture has no alpha of its own (Bunker II's pillar
 * shadow, a solid black strip). GoldenEye's are see-through darkenings of the
 * floor: such a decal is drawn half through, in the translucent pass. Before
 * fixPlainLevelFaces(), while pass[] still follows the triangles.
 *
 * Rare drew a few such cut-outs in a dark grey instead of black: Bunker II's
 * cell bars lie on the corridor floor in their own rusty picture at grey 59,
 * a dim copy of the bars rather than their shadow (user, 2026-10-31), and a
 * Cradle grille's at grey 4. So a cut-out picture the level also draws as
 * solid faces (the thing casting it), every decal of which has its corners in
 * one and the same neutral grey no lighter than LEVEL_SHADOW_GREY, is a
 * shadow too. Over all the release's levels these are the only two. */
#define LEVEL_SHADOW_ALPHA 0x80
#define LEVEL_SHADOW_GREY 64
static int markLevelShadows(struct gevrBeanMesh *mesh, const uint8_t *pass, int npass,
                            const uint8_t *texAlpha, const uint8_t *texSoft)
{
	int marked = 0;
	/* per picture: drawn as solid faces; its decals' one grey (-1 none yet, -2 not one) */
	uint8_t solid[MAX_TEX] = {0};
	int16_t grey[MAX_TEX];
	for (int g = 0; g < MAX_TEX; g++)
		grey[g] = -1;
	for (int i = 0; i < mesh->ntris; i++) {
		const struct gevrBeanTri *t = &mesh->tris[i];
		if (t->tex < 0 || t->tex >= MAX_TEX)
			continue;
		if (!(t->flags & GEVR_BEAN_F_DECAL)) {
			solid[t->tex] = 1;
			continue;
		}
		int one = 1;
		for (int k = 0; k < 3; k++) {
			const uint8_t *c = &t->rgba[k * 4];
			one &= c[0] == t->rgba[0] && c[1] == t->rgba[0] && c[2] == t->rgba[0] && c[3] >= 0xf0;
		}
		if (!one || (grey[t->tex] >= 0 && grey[t->tex] != t->rgba[0]))
			grey[t->tex] = -2;
		else if (grey[t->tex] == -1)
			grey[t->tex] = t->rgba[0];
	}
	for (int i = 0; i < mesh->ntris; i++) {
		struct gevrBeanTri *t = &mesh->tris[i];
		const int tex = t->tex >= 0 && t->tex < MAX_TEX ? t->tex : -1;
		const int blend = i < npass && (pass[i] & LDECAL_PASS_BLEND);
		const int cutout = tex >= 0 && texAlpha[tex] && !texSoft[tex];
		int black = 1;
		if (!(t->flags & GEVR_BEAN_F_DECAL) || (!blend && !cutout))
			continue;
		for (int k = 0; k < 3; k++)
			black &= !t->rgba[k * 4] && !t->rgba[k * 4 + 1] && !t->rgba[k * 4 + 2] && t->rgba[k * 4 + 3] >= 0xf0;
		if (!black && !(cutout && solid[tex] && grey[tex] >= 0 && grey[tex] <= LEVEL_SHADOW_GREY))
			continue;
		for (int k = 0; k < 3; k++)
			t->rgba[k * 4] = t->rgba[k * 4 + 1] = t->rgba[k * 4 + 2] = 0;
		for (int k = 0; k < 3; k++)
			t->rgba[k * 4 + 3] = LEVEL_SHADOW_ALPHA;
		t->alpha = 254;   /* the translucent pass (gevrBeanEmitList) */
		t->alphatest = 0;
		marked++;
	}
	return marked;
}

/*
 * DAB gebeanstage.c triFades(), per picture: whether any of its triangles is
 * one the release fades by its vertices' alpha (below 0xf0, a fade and not a
 * rounding), the picture having alpha or the draw being in the blended pass.
 * Read as DAB's clampCutouts() reads it, after the twins are dropped and
 * before the decal and shadow passes recolour faces (clampLevelCutouts()).
 */
static void levelFadingTextures(const struct gevrBeanMesh *mesh, const uint8_t *pass, int npass,
                                const uint8_t *texAlpha, uint8_t *fades)
{
	memset(fades, 0, MAX_TEX);
	for (int i = 0; i < mesh->ntris; i++) {
		const struct gevrBeanTri *t = &mesh->tris[i];
		const int blended = pass && i < npass && (pass[i] & LDECAL_PASS_BLEND);
		if (t->tex < 0 || t->tex >= mesh->ntex || t->tex >= MAX_TEX || (!texAlpha[t->tex] && !blended))
			continue;
		if (t->rgba[3] < 0xf0 || t->rgba[7] < 0xf0 || t->rgba[11] < 0xf0)
			fades[t->tex] = 1;
	}
}

static int notePass(uint8_t **pass, int *cap, int index, uint8_t value)
{
	if (index >= *cap) {
		int grown = *cap ? *cap * 2 : 4096;
		uint8_t *p;
		while (grown <= index)
			grown *= 2;
		p = realloc(*pass, (size_t)grown);
		if (!p)
			return 0;
		memset(p + *cap, 0, (size_t)(grown - *cap));
		*pass = p;
		*cap = grown;
	}
	(*pass)[index] = value;
	return 1;
}

/* flag bit 8: decal. Kept off the public flags so flash/slide/neck stay 1/2/4. */
#include "gevr_bean_placeholder.inc.h"

struct beanLayers { int base, other, mask, blend, decal; };
/* DAB's two-picture terrain and decal shaders retain an opaque base. */
static struct beanLayers levelLayers(const struct gevrBeanMesh *mesh, const struct beanDraw *d,
        const struct beanVb *vb, const uint8_t *gpu, const uint32_t *tris, int ntris, int levelFade)
{
        int baseTex = d->tex < (uint32_t)mesh->ntex ? (int)d->tex : -1;
        int otherTex = d->masktex < (uint32_t)mesh->ntex ? (int)d->masktex : -1;
        int mask = 0, blendpic = 0, decalpic = 0;
        if (levelFade && vb->stride == 12) baseTex = -1;
        if (levelFade && vb->stride == 32 && baseTex >= 0 && otherTex >= 0) {
            mask = d->alphatest && d->maskslot == 1 && !mesh->texCut[baseTex] && mesh->texCut[otherTex];
            if (mask) baseTex = otherTex;
            if (!mask && !d->alphatest && !d->blend) {
                int amin = 255, amax = 0;
                for (int v = 0; v < ntris*3; v++) if (tris[v] < vb->count) {
                    int a = gpu[vb->off + tris[v]*32 + 24];
                    if (a < amin) amin = a;
                    if (a > amax) amax = a;
                }
                blendpic = d->maskslot == 0 && !mesh->texCut[baseTex] && !mesh->texCut[otherTex]
                         && ((amin == 0 && amax == 255) || d->terrainBlend);
                decalpic = d->maskslot == 1 && mesh->texCut[baseTex] && !mesh->texCut[otherTex];
            }
        }
    return (struct beanLayers){baseTex, otherTex, mask, blendpic, decalpic};
}

/* Identify a terrain shader from a full-range blend, then keep the same
 * material on its partial-range draws (Dam has six near the manhole). */
static void markLevelBlendShaders(const struct gevrBeanMesh *mesh, struct beanDraw *draws,
        int ndraws, const struct beanIb *ibs, int nibs, const uint8_t *data, uint32_t dlen,
        const uint8_t *gpu, uint32_t glen, int uv20)
{
    uint32_t shaders[32][2];
    int known = 0;
    for (int di=0; di<ndraws; di++) {
        struct beanDraw *d = draws+di;
        struct beanVb vb;
        if (d->alphatest || d->blend || d->maskslot != 0 ||
                !readVb(data, dlen, gpu, glen, d->vb, uv20, &vb) || vb.stride != 32) continue;
        for (int i=0; i<nibs; i++) if (ibs[i].obj == d->ib) {
            struct gevrBeanTriIn in = {.prim=d->prim, .count=d->count,
                .idx=gpu+ibs[i].off, .idxBytes=ibs[i].size, .width=ibs[i].width};
            uint32_t *tris = NULL;
            int ntris = gevrBeanTriangles(&in, &tris);
            struct beanLayers layers = levelLayers(mesh, d, &vb, gpu, tris, ntris, 1);
            free(tris);
            if (layers.blend) {
                int seen = 0;
                for (int s=0; s<known; s++) seen |= shaders[s][0] == d->vs && shaders[s][1] == d->matpc;
                if (!seen && known < 32) { shaders[known][0]=d->vs; shaders[known++][1]=d->matpc; }
            }
            break;
        }
    }
    for (int di=0; di<ndraws; di++)
        for (int s=0; s<known; s++)
            if (draws[di].vs == shaders[s][0] && draws[di].matpc == shaders[s][1])
                draws[di].terrainBlend = 1;
}

#include "gevr_bean_motion.inc.h"

/* DAB gebean.c beanVertexDrops[]/beanVertexDropped(), pinned adef1dc2
 * (port/licenses/dabs-mod.txt): by file, vertex buffer (.gpu offset) and
 * vertex range. Silo's console2 and console3 have four quads of Bean's
 * placeholder spiral on their lower screens; Dam's modem box and gate switch
 * have their screen as a quad of its own on one flat grey texel (the modem's
 * one, the gate switch's two lamps), in front of GoldenEye's quad. gevr_bean.c
 * lays such a vertex behind a screen GoldenEye runs a programme on, as DAB's
 * gebeanBuildRigid() does (beanScreenBacking()), and leaves it out elsewhere. */
static const struct {
	const char *source;
	uint32_t vboff;
	uint16_t first, last;
} s_vertexDrops[] = {
	{ "new/prop/console2", 0, 118, 133 },
	{ "new/prop/console3", 0, 118, 133 },
	{ "new/prop/modembox", 1264, 0, 3 },
	{ "new/prop/doorpanel", 1160, 0, 7 },
};

/* path names .../new/prop/NAME/default.bin, DAB's source being new/prop/NAME */
static int sourceIs(const char *path, const char *source)
{
	static const char tail[] = "/default.bin";
	size_t n = strlen(source), len = strlen(path), want = n + sizeof(tail) - 1;
	if (len < want)
		return 0;
	const char *at = path + len - want;
	for (size_t i = 0; i < want; i++) {
		char a = at[i] == '\\' ? '/' : at[i];
		if (a != (i < n ? source[i] : tail[i - n]))
			return 0;
	}
	return at == path || at[-1] == '/' || at[-1] == '\\';
}

static int vertexDropped(const char *path, uint32_t vboff, uint32_t vi)
{
	for (unsigned i = 0; i < sizeof(s_vertexDrops) / sizeof(s_vertexDrops[0]); i++)
		if (s_vertexDrops[i].vboff == vboff && vi >= s_vertexDrops[i].first && vi <= s_vertexDrops[i].last &&
		    sourceIs(path, s_vertexDrops[i].source))
			return 1;
	return 0;
}

static void freeScreenSources(struct gevrBeanMesh *mesh)
{
	for (int i = 0; mesh->draws && i < mesh->ndraws; i++) {
		free(mesh->draws[i].pos);
		free(mesh->draws[i].uv);
		free(mesh->draws[i].state);
		free(mesh->draws[i].idx);
	}
	free(mesh->draws);
	free(mesh->triSrc);
	mesh->draws = NULL;
	mesh->ndraws = 0;
	mesh->triSrc = NULL;
}

/* One draw's buffer and triangles, as DAB's beanReadVb()/beanVertex()/
 * beanTriangles() give them to beanFindScreens()'s users. */
static void keepScreenDraw(struct gevrBeanDrawSrc *ds, const char *path, const struct gevrCaff *caff,
                           const int *texfile, int ntex, uint32_t tex, const uint8_t *gpu, const struct beanVb *vb,
                           float uvscale, int skinned, const float *inst, const uint32_t *tris, int ntris)
{
	const char *name = tex < (uint32_t)ntex ? gevrCaffAssetName(caff, caff->files[texfile[tex]].asset) : NULL;
	ds->tex = tex < (uint32_t)ntex ? (int16_t)tex : -1;
	ds->placeholder = name && strncmp(name, "_0x008C4635", 11) == 0;
	ds->vboff = vb->off;
	ds->pos = malloc((size_t)(vb->count ? vb->count : 1) * sizeof(*ds->pos));
	ds->uv = malloc((size_t)(vb->count ? vb->count : 1) * sizeof(*ds->uv));
	ds->state = calloc(vb->count ? vb->count : 1, 1);
	ds->idx = malloc((size_t)(ntris > 0 ? ntris : 1) * 3 * sizeof(*ds->idx));
	if (!ds->pos || !ds->uv || !ds->state || !ds->idx) {
		free(ds->pos);
		free(ds->uv);
		free(ds->state);
		free(ds->idx);
		ds->pos = NULL;
		ds->uv = NULL;
		ds->state = NULL;
		ds->idx = NULL;
		return;
	}
	for (uint32_t vi = 0; vi < vb->count; vi++) {
		struct beanVtx v;
		int ok = readVtx(gpu, vb, vi, uvscale, skinned, &v);
		for (int j = 0; ok && j < 3; j++)
			ok = fabsf(v.pos[j]) <= 1e8f;
		if (ok && inst) {
			applyInst(v.pos, inst);
		}
		if (ok) {
			memcpy(ds->pos[vi], v.pos, sizeof(ds->pos[vi]));
			memcpy(ds->uv[vi], v.uv, sizeof(ds->uv[vi]));
			ds->state[vi] |= GEVR_BEAN_V_READ;
		}
		if (vertexDropped(path, vb->off, vi))
			ds->state[vi] |= GEVR_BEAN_V_DROPPED;
	}
	if (ntris > 0)
		memcpy(ds->idx, tris, (size_t)ntris * 3 * sizeof(*ds->idx));
	ds->ntris = ntris > 0 ? ntris : 0;
	ds->nverts = vb->count;
}

/*
 * DAB gebean.c beanApplyCeFixes() (port/licenses/dabs-mod.txt): the Community
 * Edition's vertex colours, built in, so a retail copy gets them too - the
 * crates' and the ammo crate's shading, the runway gun's greys, the metal
 * chair, the tuning console's trim, Complex's railings. Byte for byte against
 * the release's own file as it is read, before anything is made of it, and
 * only where the file is the size listed and still has the bytes listed: the
 * Community Edition's own copy (gevr_bean_ce.c) is another size, left alone.
 * Colours only; Dab's generator refuses anything else.
 */
#define CEFIX(src, size, off, len, old, new) { src, size, off, len, old, new }
static const struct {
	const char *source;
	uint32_t size;
	uint32_t off;
	uint8_t len;
	const char *old;
	const char *fix;
} s_ceFixes[] = {
#include "gevr_bean_cefixes.h"
};
#undef CEFIX

static void applyCeFixes(const char *path, uint8_t *file, uint32_t size)
{
	const char *last = NULL;
	int applied = 0, matches = 0;
	for (unsigned i = 0; i < sizeof(s_ceFixes) / sizeof(s_ceFixes[0]); i++) {
		if (s_ceFixes[i].size != size || s_ceFixes[i].off + s_ceFixes[i].len > size)
			continue;
		/* one name test per file: the table runs file by file */
		if (s_ceFixes[i].source != last) {
			last = s_ceFixes[i].source;
			matches = sourceIs(path, last);
		}
		if (matches && memcmp(file + s_ceFixes[i].off, s_ceFixes[i].old, s_ceFixes[i].len) == 0) {
			memcpy(file + s_ceFixes[i].off, s_ceFixes[i].fix, s_ceFixes[i].len);
			applied++;
		}
	}
	if (applied)
		GEVR_BEAN_LOG("gevr bean: %s: %d of the Community Edition's vertex colours\n", path, applied);
}

#include "gevr_bean_folderwalk.inc.h"

int gevrBeanLoad(const char *source, int keepparts, struct gevrBeanMesh **out)
{
	FILE *fp;
	long size;
	uint8_t *file = NULL;
	struct gevrCaff caff;
	struct gevrBeanMesh *mesh;
	const uint8_t *data, *gpu, *stream, *pool;
	uint32_t dlen = 0, glen = 0, slen = 0, poollen = 0;
	int idata, igpu, istream, ipool;
	int texfile[MAX_TEX], ntex = 0;
	struct beanDraw *draws;
	struct beanIb *ibs;
	int ndraws = 0, nibs = 0;
	const char *names[MAX_BONES];
	int numnames = 0;
	int boneSk[MAX_BONES];
	int namedSk[MAX_BONES];
	uint8_t muzzle[MAX_BONES], slideb[MAX_BONES];
	int16_t parent[MAX_BONES];
	float bind[MAX_BONES][3];
	int numbones = 0;
	float insts[MAX_INST][16];
	int ninst = 0;
	int original, levelFade, rigidDecals, untested = 0;
	uint8_t texAlpha[MAX_TEX], texSoft[MAX_TEX], *triPass = NULL;
	int passCap = 0;
	int section = -1, afterpieces = 0;
	uint32_t sectionend = 0, repeatvb = ~0u;
	int triggerCuffs;
	uint32_t end, pc, vb = 0, tex = 0, matpc = 0, vs = 0, masktex = ~0u;
	uint8_t maskslot = 0;
    uint32_t reflectSpot=~0u,reflectLand=~0u; int reflectForm=0, glassMat=0;
    uint8_t reflectAmount[4]={0},reflectionAlphaBase=0; uint32_t reflectionColour=0;
	uint8_t pal[GEVR_BEAN_MAXPAL];
	uint16_t remap[GEVR_BEAN_MAXPAL];
	int numremap = 0;
	uint8_t numpal = 1, passblend = 0, blend = 0, alphatest = 0;
	uint8_t alpharef = 0;   /* DAB beandraw.alpharef */
	uint8_t alpha = 0xff;
	uint8_t ownmat = 0;
	uint32_t colour = 0xffffffu;
	int16_t inst = -1;
	uint32_t secend = 0;
	uint8_t secblend = 0;
	int uv20;
	float uvscale;
	uint32_t buffersEnd = 0;
	char key[160];

	*out = NULL;
	if (!source) {
		return 0;
	}
	fp = fopen(source, "rb");
	if (!fp) {
		return 0;
	}
	if (fseek(fp, 0, SEEK_END) != 0 || (size = ftell(fp)) <= 0 || size > 64 * 1024 * 1024) {
		fclose(fp);
		return 0;
	}
	rewind(fp);
	file = malloc((size_t)size);
	if (!file || fread(file, 1, (size_t)size, fp) != (size_t)size) {
		fclose(fp);
		free(file);
		return 0;
	}
	fclose(fp);
	applyCeFixes(source, file, (uint32_t)size);
	memset(&caff, 0, sizeof(caff));
	if (!gevrCaffOpen(&caff, file, (uint32_t)size)) {
		free(file);
		return 0;
	}
	idata = gevrCaffFind(&caff, 1, ".data");
	igpu = gevrCaffFind(&caff, 1, ".gpu");
	istream = gevrCaffFind(&caff, 1, ".stream");
	ipool = gevrCaffFind(&caff, 2, ".data");
	data = idata >= 0 ? gevrCaffBlob(&caff, idata, &dlen) : NULL;
	gpu = igpu >= 0 ? gevrCaffBlob(&caff, igpu, &glen) : NULL;
	stream = istream >= 0 ? gevrCaffBlob(&caff, istream, &slen) : NULL;
	if (!data || !gpu || !stream) {
		gevrCaffClose(&caff);
		free(file);
		return 0;
	}
	pool = ipool >= 0 ? gevrCaffBlob(&caff, ipool, &poollen) : NULL;
	for (uint32_t at = 0; pool && at < poollen && numnames < MAX_BONES; ) {
		const uint8_t *nul = memchr(pool + at, 0, poollen - at);
		uint32_t e = nul ? (uint32_t)(nul - pool) : poollen;
		if (nul && e - at > 5 && (memcmp(pool + at, "SKEL_", 5) == 0 || memcmp(pool + at, "BEAN_", 5) == 0)) {
			names[numnames++] = (const char *)pool + at;
		}
		at = e + 1;
	}
	for (uint32_t i = 0; i < caff.numfiles && ntex < MAX_TEX; i++) {
		uint32_t blen = 0;
		const uint8_t *b = gevrCaffBlob(&caff, (int)i, &blen);
		if (b && blen >= 8 && memcmp(b, "texture", 7) == 0 && b[7] == 0) {
			texfile[ntex++] = (int)i;
		}
	}
	memset(boneSk, 0, sizeof(boneSk));
	memset(muzzle, 0, sizeof(muzzle));
	memset(slideb, 0, sizeof(slideb));
	for (uint32_t at = 0; at + 0x38 <= dlen; at += 4) {
		if (memcmp(data + at, "pose\0\0\0\0", 8) == 0) {
			uint32_t count = be32(data + at + 0x18);
			uint32_t entries = be32(data + at + 0x34);
			if (count > MAX_BONES) {
				GEVR_BEAN_LOG("gevr bean: %s pose has %u bones, keeping %d\n", source, count, MAX_BONES);
				count = MAX_BONES;
			}
			for (uint32_t i = 0; i < count && fits(entries + 52ull * i, 52, dlen); i++) {
				const uint8_t *e = data + entries + 52 * i;
				uint32_t up = be16(e + 40);
				parent[i] = (up == 0xffff || up >= count) ? -1 : (int16_t)up;
				boneSk[i] = -1;
				for (int k = 0; k < 3; k++) {
					bind[i][k] = bef(e + 12 + k * 4);
				}
				if ((int)i < numnames) {
					for (int s = 0; s < GEVR_BEAN_SK_COUNT; s++) {
						if (boneIs(names[i], s_skelName[s])) {
							boneSk[i] = s;
							break;
						}
					}
					muzzle[i] = strncmp(names[i], "SKEL_MUZZLE", 11) == 0 || strstr(names[i], "FLASH") != NULL;
					slideb[i] = strcmp(names[i], "SKEL_SLIDE") == 0;
				}
				numbones = (int)i + 1;
			}
			break;
		}
	}
	for (int i = 0; i < numbones; i++) {
		for (int up = parent[i], steps = 0; up >= 0 && up < numbones && steps < MAX_BONES; up = parent[up], steps++) {
			if (muzzle[up]) {
				muzzle[i] = 1;
			}
			if (slideb[up]) {
				slideb[i] = 1;
			}
		}
	}
	memcpy(namedSk, boneSk, sizeof(namedSk));
	for (int i = 0; i < numbones; i++) {
		if (boneSk[i] >= 0) {
			continue;
		}
		{
			float best = 1e30f;
			int sk = 0;
			for (int j = 0; j < numbones; j++) {
				float d;
				if (namedSk[j] < 0) {
					continue;
				}
				d = (bind[i][0] - bind[j][0]) * (bind[i][0] - bind[j][0])
					+ (bind[i][1] - bind[j][1]) * (bind[i][1] - bind[j][1])
					+ (bind[i][2] - bind[j][2]) * (bind[i][2] - bind[j][2]);
				if (d < best) {
					best = d;
					sk = boneSk[j];
				}
			}
			boneSk[i] = sk;
		}
	}

	draws = calloc(MAX_DRAWS, sizeof(*draws));
	ibs = calloc(MAX_IBS, sizeof(*ibs));
	if (!draws || !ibs) {
		free(draws);
		free(ibs);
		gevrCaffClose(&caff);
		free(file);
		return 0;
	}
	original = strncmp(source, "original/", 9) == 0 || strstr(source, "/original/") != NULL ||
	           strstr(source, "\\original\\") != NULL;
	levelFade = strstr(source, "background/") || strstr(source, "background\\");
	rigidDecals = strstr(source, "/prop/") || strstr(source, "\\prop\\") || strstr(source, "/gun/") ||
	              strstr(source, "\\gun\\");
	triggerCuffs = strstr(source, "/gun/trigger/") != NULL || strstr(source, "\\gun\\trigger\\") != NULL;
	const int fpCards = fpGunFile(source);
	const struct beanMetal *metal = original ? NULL : beanMetalOf(source);
	const int roundLauncher = !original && (strstr(source, "/gun/rocketlauncher/") != NULL ||
	                                        strstr(source, "\\gun\\rocketlauncher\\") != NULL);
	pal[0] = 0;
	end = slen >= 8 ? be32(stream + 4) : 0;
	if (end > slen) {
		end = slen;
	}
	pc = 0x24;
	for (int steps = 0; pc + 4 <= end && steps < 100000; steps++) {
		uint32_t tag = be32(stream + pc);
		uint32_t sz = tag >> 16;
		uint32_t type = (tag >> 8) & 0xff;
		if (sz < 4 || !fits(pc, sz, slen)) {
			break;
		}
		blend = secend && pc < secend ? secblend : passblend;
		if (type == 0x16) {
			if (!fits(pc, 12, slen)) {
				break;
			}
			pc = be32(stream + pc + 8);
			continue;
		}
		if (type == 0x19 && sz >= 8) {
			pc = be32(stream + pc + 4);
			continue;
		}
		if (type == 0x1d) {
			break;
		}
		if (type == 0x17 && sz >= 12 && be32(stream + pc + 4) == 2 && original) {
			pc = be32(stream + pc + 8);
			continue;
		}
		if (sectionend && pc >= sectionend) {
			section = -1;
			sectionend = 0;
		}
		if (type == 0x17 && sz >= 12) {
			section = be32(stream + pc + 4);
			sectionend = be32(stream + pc + 8);
			afterpieces = 1;
		} else if (type == 0x2d || type == 0x2e)
			afterpieces = 0;
		if (type == 0x12 && sz >= 12) {
			numremap = be16(stream + pc + 8);
			if (numremap > GEVR_BEAN_MAXPAL)
				numremap = GEVR_BEAN_MAXPAL;
			for (int k = 0; k < numremap; k++) {
				if (!fits(pc + 12 + 8ull * k, 2, slen) || 12u + 8u * k + 2u > sz) {
					numremap = k;
					break;
				}
				remap[k] = be16(stream + pc + 12 + 8 * k);
			}
		} else if (type == 0x2e && sz >= 12) {
			vb = be32(stream + pc + 8);
		} else if (type == 0x02) {
			ownmat = 0;
			vs = sz >= 8 ? be32(stream + pc + 4) : 0;
		} else if (type == 0x1a && sz >= 8) {
			passblend = (be32(stream + pc + 4) & 0xff) == 2;
			secend = 0;
			blend = passblend;
		} else if (type == 0x15 && sz >= 12) {
			secend = be32(stream + pc + 4);
			secblend = (be32(stream + pc + 8) & 0xff) == 2;
		} else if (type == 0x0c && sz >= 12 && be32(stream + pc + 4) == 0x64) {
			/* the alpha test's reference, 0 to 255 (its function, 0x68, is greater on
			 * every level draw that sets one: DAB gebean.c) */
			alpharef = (uint8_t)(be32(stream + pc + 8) > 255 ? 255 : be32(stream + pc + 8));
		} else if (type == 0x0c && sz >= 12 && be32(stream + pc + 4) == 0x60) {
			alphatest = be32(stream + pc + 8) != 0;
		} else if (type == 0x2d && sz >= 20) {
			ownmat = 1;
			tex = materialTex(&caff, stream, pc, sz, slen, texfile, ntex);
            tex = surfaceTex(&caff, stream, pc, sz, texfile, ntex, source, tex);
			matpc = pc;
            masktex = ~0u;
            maskslot = 0;
            reflectSpot=reflectLand=~0u; reflectForm=0; glassMat=0;
            memset(reflectAmount,0,sizeof(reflectAmount)); reflectionColour=0; reflectionAlphaBase=0;
            int spotSlot=-1,landSlot=-1,pictureSlot=-1,scratchSlot=-1,validInputs=0;uint32_t scratch=~0u;
            for (uint32_t k = 0; 12 + 8*k + 8 <= sz && fits(pc+12+8*k, 8, slen); k++) {
                uint32_t other = be32(stream+pc+12+8*k);
                int slot=be32(stream+pc+16+8*k)>>16;
                validInputs += other<(uint32_t)ntex;
                int sphere=sphereTex(&caff,texfile,ntex,other);
                if(sphere==1){reflectSpot=other;spotSlot=slot;}
                else if(sphere==2){reflectLand=other;landSlot=slot;}
                else if(other==tex)pictureSlot=slot;
                if(scratchTex(&caff,texfile,ntex,other)){scratch=other;scratchSlot=slot;glassMat|=other!=tex;}
                if (other != tex && other < (uint32_t)ntex && masktex == ~0u) {
                    masktex = other;
                    maskslot = be32(stream+pc+16+8*k) >> 16;
                }
            }
            reflectForm=spotSlot==0 && landSlot==1 && pictureSlot==2;
            if(!reflectForm && validInputs==3 && spotSlot==1 && landSlot==2 && pictureSlot==0)
                reflectForm=3; /* CCTV: the diffuse also tints R. */
            if(!reflectForm && validInputs==2 && scratchSlot==1 && pictureSlot==0) {
                reflectForm=4;reflectSpot=~0u;reflectLand=scratch;
            }
            if(!reflectForm && scratchSlot==0 && pictureSlot==1) {
                reflectForm=2;reflectSpot=~0u;reflectLand=scratch;
            }
            alpha = 0xff;
			colour = 0xffffffu;
		} else if (type == 0x06 && sz >= 28 && be32(stream + pc + 4) == 0 &&
		           (be32(stream + pc + 8) >> 16) == 0x0c) {
            int twoConstants=reflectForm>0 && reflectForm<4 && sz>=44 && (be32(stream+pc+8)&0xffff)==2;
            if((reflectForm==2 || reflectForm==3) && twoConstants)
                for(int k=0;k<3;k++)if(fabsf(bef(stream+pc+28+k*4)-1.0f)>1e-6f)twoConstants=0;
            if((reflectForm==2 || reflectForm==3) && !twoConstants)reflectForm=0;
            if(twoConstants) for(int k=0;k<3;k++) {
                float v=bef(stream+pc+12+k*4);
                reflectAmount[k]=v>=1 ? 255 : v<=0 ? 0 : (uint8_t)(v*255+.5f);
            }
            if(reflectForm==4) {
                int helmet=sz>=60 && (be32(stream+pc+8)&0xffff)==3;
                for(int k=0;helmet && k<4;k++)
                    helmet=fabsf(bef(stream+pc+12+k*4)-1.0f)<1e-6f &&
                        fabsf(bef(stream+pc+28+k*4)-bef(stream+pc+28))<1e-6f &&
                        fabsf(bef(stream+pc+44+k*4)-bef(stream+pc+44))<1e-6f;
                if(!helmet)reflectForm=0;
                else {
                    reflectionAlphaBase=255;reflectionColour=0;
                    for(int k=0;k<4;k++) {
                        float r=bef(stream+pc+44+k*4),c=bef(stream+pc+28+k*4);
                        reflectAmount[k]=r<=0 ? 0 : r>=1 ? 255 : (uint8_t)(r*255+.5f);
                        uint32_t byte=c<=0 ? 0 : c>=1 ? 255 : (uint32_t)(c*255+.5f);
                        reflectionColour=(reflectionColour<<8)|byte;
                    }
                }
            }
            /* c12 controls reflection on this shape; c13 tints its diffuse.
             * The alpha stays c12's: a glass pane's grey (the window's 0.56,
             * the glassware's 0.51), which the release multiplies into the
             * picture's (DAB gebean.c, c_constant0). c13's is 1, and the
             * tower window drew at nearly twice its opacity. */
            uint32_t colourOffset=twoConstants ? 28 : 12;
            float a = bef(stream + pc + 24);
			alpha = a >= 1.0f ? 0xff : a <= 0.0f ? 0 : (uint8_t)(a * 255.0f + 0.5f);
			colour = 0;
			for (int k = 0; k < 3; k++) {
				float cv = bef(stream + pc + colourOffset + k * 4);
				uint32_t byte = cv >= 1.0f ? 255 : cv <= 0.0f ? 0 : (uint32_t)(cv * 255.0f + 0.5f);
				colour = (colour << 8) | byte;
			}
		} else if (type == 0x13 && sz >= 12) {
			uint32_t count = be16(stream + pc + 8);
			if (count > GEVR_BEAN_MAXPAL) {
				count = GEVR_BEAN_MAXPAL;
			}
			if (!fits(pc + 12, count, slen)) {
				count = 0;
			}
			memcpy(pal, stream + pc + 12, count);
			numpal = (uint8_t)count;
		} else if (type == 0x21 && sz >= 80) {
			if (ninst < MAX_INST) {
				for (int k = 0; k < 16; k++) {
					insts[ninst][k] = bef(stream + pc + 16 + k * 4);
				}
				inst = (int16_t)ninst++;
			}
		} else if (type == 0x25) {
			inst = -1;
		} else if ((type == 0x01 || type == 0x30) && sz >= 16 && ndraws < MAX_DRAWS) {
			int part = type == 0x30 && sz >= 20 ? (int)be32(stream + pc + 16) : -1;
			if (part <= 1 || keepparts) {
				struct beanDraw *d = &draws[ndraws++];
				d->cuff = -1;
				d->piece = (int8_t)(part < 0 ? -1 : part > 127 ? 127 : part);
				d->headsec = section == 0;
				if (triggerCuffs) {
					static const int pieces[3] = {3, 1, 2}, sections[3] = {4, 0, 5};
					if ((type == 0x01 && section < 0 && afterpieces) ||
					    (repeatvb != ~0u && vb == repeatvb && part < 0 && section < 0)) {
						repeatvb = vb;
						d->cuff = -2;
					} else if (part >= 0 && part < 3)
						d->cuff = pieces[part];
					else if (section >= 3 && section <= 5)
						d->cuff = sections[section - 3];
				}
				d->vs = vs;
				d->ownmat = ownmat;
				d->vb = vb;
				d->tex = tex;
                /* A see-through pane (the scratch form at below full alpha: the tower
                 * window, glassware) draws no reflection, as in Dab's Mod (gebean.c: the
                 * scratch map only marks glass, "the map itself is not drawn"). Its mostly
                 * black map with a few lights, looked up per corner of a two-triangle pane,
                 * slid bright streaks and wedges across the glass as the head moved
                 * (#231, user: "the texture swap thing"). Opaque ones keep theirs. */
                const int paneForm = reflectForm == 2 && alpha < 0xff ? 0 : reflectForm;
                d->reflectionDiffuse=paneForm==4 ? 2 : paneForm==3;
                d->reflectionColour=reflectionColour;d->reflectionAlphaBase=reflectionAlphaBase;
                d->reflectSpot=paneForm ? reflectSpot : ~0u;
                d->reflectLand=paneForm ? reflectLand : ~0u;
                if (paneForm) memcpy(d->reflectAmount,reflectAmount,4);
                else memset(d->reflectAmount,0,4);
                d->masktex = masktex;
                d->scratch = (uint8_t)glassMat;
                d->maskslot = maskslot;
                d->matpc = matpc;
				d->prim = be32(stream + pc + 4);
				d->count = be32(stream + pc + 8);
				d->ib = be32(stream + pc + 12);
				d->inst = inst;
				d->blend = blend;
				d->alpha = alpha;
				d->alphatest = alphatest;
				d->alpharef = alpharef;
				d->numpal = numpal;
				d->colour = colour;
				for (int k = 0; k < numpal; k++) {
					uint16_t bone = pal[k] < numremap ? remap[pal[k]] : pal[k];
					d->pal[k] = bone < MAX_BONES ? bone : 255;
				}
				(void)matpc;
			}
			if (type == 0x30)
				afterpieces = 1;
		} else if ((type == 0x01 || type == 0x30) && ndraws >= MAX_DRAWS) {
			static int told;
			if (!told) {
				GEVR_BEAN_LOG("gevr bean: draw cap %d hit in %s\n", MAX_DRAWS, source);
				told = 1;
			}
		}
		pc += sz;
	}

	for (uint32_t o = 0; o + 16 <= dlen && nibs < MAX_IBS; o += 4) {
		uint32_t obj = be32(data + o);
		uint32_t off = be32(data + o + 4);
		uint32_t sz = be32(data + o + 8);
		uint32_t kind = be32(data + o + 12);
		uint32_t width = kind == 6 ? 4 : 2;
		int known = 0;
		if ((kind != 1 && kind != 6) || sz == 0 || (sz % width) || !fits(off, sz, glen)) {
			continue;
		}
		for (int i = 0; i < nibs; i++) {
			if (ibs[i].obj == obj) {
				known = 1;
				break;
			}
		}
		if (!known) {
			ibs[nibs].obj = obj;
			ibs[nibs].off = off;
			ibs[nibs].size = sz;
			ibs[nibs].width = width;
			nibs++;
		}
	}
	for (int di = 0; di < ndraws; di++) {
		struct beanVb vbrec;
		if (readVb(data, dlen, gpu, glen, draws[di].vb, 0, &vbrec)) {
			uint32_t e = vbrec.off + vbrec.count * vbrec.stride;
			if (e > buffersEnd) {
				buffersEnd = e;
			}
		}
		for (int i = 0; i < nibs; i++) {
			if (ibs[i].obj == draws[di].ib && ibs[i].off + ibs[i].size > buffersEnd) {
				buffersEnd = ibs[i].off + ibs[i].size;
			}
		}
	}
	uv20 = gevrBeanShaderUv20(gpu, glen, buffersEnd);
	if (strstr(source, "background/")) {
		uvscale = levelUv(gpu, glen, source);
	} else if (strstr(source, "skydome/")) {
		uvscale = 16384.0f;
	} else {
		uvscale = gevrBeanShaderUvScale(gpu, glen, buffersEnd);
		if (!(uvscale > 0.0f)) {
			uvscale = measureUv(data, dlen, gpu, glen, draws, ndraws, ibs, nibs, uv20, numbones > 0, &caff, texfile, ntex);
		}
	}

	mesh = calloc(1, sizeof(*mesh));
	if (!mesh) {
		free(draws);
		free(ibs);
		gevrCaffClose(&caff);
		free(file);
		return 0;
	}
	mesh->uvscale = uvscale;
	mesh->triggerCuffs = triggerCuffs;
	mesh->nativeChrome = strstr(source, "/prop/nintendologo/") != NULL ||
                        strstr(source, "\\prop\\nintendologo\\") != NULL;
    mesh->watchArm = !original && ntex == 12 && strstr(source, "suitlfhand") != NULL;
	mesh->nbones = numbones;
	for (int i = 0; i < numbones; i++) {
		memcpy(mesh->boneBind[i], bind[i], sizeof(bind[i]));
		mesh->boneSk[i] = boneSk[i] < 0 ? 0 : boneSk[i];
		mesh->boneMuzzle[i] = (uint8_t)((muzzle[i] ? 1 : 0) |
		                                (i < numnames && !strcmp(names[i], "SKEL_MUZZLE") ? 2 : 0));
		if (i < numnames)
			snprintf(mesh->boneName[i], 64, "%s", names[i]);
	}
	for (int s = 0; s < GEVR_BEAN_SK_COUNT; s++) {
		for (int i = 0; i < numbones; i++) {
			if (namedSk[i] == s) {
				mesh->bind[s][0] = bind[i][0];
				mesh->bind[s][1] = bind[i][1];
				mesh->bind[s][2] = bind[i][2];
				mesh->haveBind[s] = 1;
				break;
			}
		}
	}
	for (int i = 0; i < ntex && mesh->ntex < 256; i++) {
		int w = 0, h = 0, cut = 0;
		snprintf(key, sizeof(key), "%s:%d", source, i);
		mesh->standin[mesh->ntex] = gevrBeanTexDecode(&caff, texfile[i], key, &w, &h, &cut);
		gevrBeanLoadingTick(-1.0f);
		mesh->texW[mesh->ntex] = w;
		mesh->texH[mesh->ntex] = h;
		mesh->texCut[mesh->ntex] = cut;
		/* Material indices address the original table, including failed decodes. */
		mesh->ntex++;
	}
	/* Props also own scrolling pictures (the helicopter at 0.9 repeats/s). */
	readTextureScroll(mesh, data, dlen, stream, slen, &caff, texfile);
	repaintDraws(draws, ndraws, source, &caff, texfile, ntex);
	fixPlaceholders(mesh, draws, ndraws, source);
	/* DAB beanTexBlendedOnly() and beanKeyStencil(): a picture every draw of
	 * which is in the release's blended pass, never a glass pane, drawn with no
	 * alpha of its own, is a stencil the release painted on black: the black
	 * made clear (gevr_bean_tex.c), and cut out where it is not blended */
	for (int t = 0; t < mesh->ntex; t++) {
		int blended = 0, other = 0;
		for (int di = 0; di < ndraws && !other; di++) {
			if (draws[di].tex != (uint32_t)t)
				continue;
			if (!draws[di].blend || draws[di].scratch)
				other = 1;
			else
				blended = 1;
		}
		if (blended && !other && gevrBeanTexKeyStencil(mesh->standin[t])) {
			mesh->texCut[t] = 1;
			GEVR_BEAN_LOG("gevr bean: %s: texture %d is lettering on black, the black made clear\n", source, t);
		}
	}
	textureAlphaFlags(mesh, texAlpha, texSoft);
    if (levelFade) markLevelBlendShaders(mesh, draws, ndraws, ibs, nibs, data, dlen, gpu, glen, uv20);
	if (levelFade) markTreeBuffers(draws, ndraws);
	/* A prop's draws are kept for GoldenEye's monitor screens (DAB gebean.c
	 * beanFindScreens() and its users, in gevr_bean.c), and which of them and
	 * which buffer vertices each triangle came from. */
	int triSrcCap = 0;
	if (!levelFade && ndraws > 0 && (strstr(source, "/prop/") || strstr(source, "\\prop\\"))) {
		mesh->draws = calloc((size_t)ndraws, sizeof(*mesh->draws));
		mesh->ndraws = mesh->draws ? ndraws : 0;
	}
	for (int di = 0; di < ndraws; di++) {
		struct beanDraw *d = &draws[di];
		if (triggerCuffs && d->cuff == -2)
			continue;
		struct beanVb vbrec;
		struct beanIb *ib = NULL;
		struct gevrBeanTriIn in;
		uint32_t *tris = NULL;
		int ntris;
        const void *drawReflection=NULL;
        if(d->tex<(uint32_t)mesh->ntex &&
           (d->reflectSpot<(uint32_t)mesh->ntex || d->reflectSpot==~0u) && d->reflectLand<(uint32_t)mesh->ntex && (d->reflectAmount[0]|d->reflectAmount[1]|d->reflectAmount[2])) {
            snprintf(key,sizeof(key),"%s#reflection-%x",source,d->matpc);
            drawReflection=mesh->reflection[d->tex]=d->reflectionDiffuse==2
                ? gevrBeanTexReflectRgba(NULL,mesh->standin[d->reflectLand],d->reflectAmount,key)
                : gevrBeanTexReflect(d->reflectSpot==~0u ? NULL : mesh->standin[d->reflectSpot],
                    mesh->standin[d->reflectLand],d->reflectAmount,key);
        }
        /* a metal gun's own map, as its reflection in the hand (DAB beanGoldPicture()) */
        const int metalGlove = d->tex < (uint32_t)mesh->ntex && mesh->texW[d->tex] == 512 && mesh->texH[d->tex] == 511;
        if (metal && fpCards && !drawReflection && !metalGlove && d->tex < (uint32_t)mesh->ntex &&
            d->masktex < (uint32_t)mesh->ntex) {
            snprintf(key,sizeof(key),"%s#metal-%x",source,d->matpc);
            drawReflection=mesh->reflection[d->tex]=gevrBeanTexReflectMetal(mesh->standin[d->masktex],metal->hue,key);
        }
        uint32_t cr = d->colour;
		if (!readVb(data, dlen, gpu, glen, d->vb, uv20, &vbrec)) {
			continue;
		}
		int isTree = d->tree && (vbrec.stride == 20 || vbrec.stride == 28);
		int plain = levelFade && ((!d->ownmat && !isTree &&
			(vbrec.stride == 16 || (vbrec.stride == 20 && !vbrec.uv20))) || vbrec.stride == 12);
		struct beantree tree;
		if (isTree) beanTreeMeasure(gpu, &vbrec, &tree);
		for (int i = 0; i < nibs; i++) {
			if (ibs[i].obj == d->ib) {
				ib = &ibs[i];
				break;
			}
		}
		if (!ib) {
			continue;
		}
		memset(&in, 0, sizeof(in));
		in.prim = d->prim;
		in.count = d->count;
		in.idx = gpu + ib->off;
		in.idxBytes = ib->size;
		in.width = ib->width;
		ntris = gevrBeanTriangles(&in, &tris);
        struct beanLayers layers = levelLayers(mesh, d, &vbrec, gpu, tris, ntris, levelFade);
        int baseTex=layers.base, otherTex=layers.other;
        /* DAB beanArmGlass: 10 is a grey shader input, 11 is the black,
         * translucent glass the release draws once over its watch dial. */
        int watchGlass = !original && ntex == 12 && strstr(source, "suitlfhand") &&
            (d->tex == 10 || d->tex == 11) &&
            (d->masktex == 10 || d->masktex == 11 || d->tex == 11);
        if (watchGlass) baseTex = 11;
        int mask=layers.mask, blendpic=layers.blend, decalpic=layers.decal;
		if (mesh->draws) {
			keepScreenDraw(&mesh->draws[di], source, &caff, texfile, ntex, d->tex, gpu, &vbrec, uvscale, numbones > 0,
			               d->inst >= 0 && d->inst < ninst ? insts[d->inst] : NULL, tris, ntris);
			mesh->draws[di].prim = (uint8_t)d->prim;
			mesh->draws[di].alphatest = (uint8_t)(d->alphatest != 0);
		}
		/* a sphere-mapped draw's lookup (sphereFrame()): a prop's own material
		 * on a picture, its vertices without UV */
		/* a gun's mended piece (fpMendOf()); never its flash cards (piece 0, DAB
		 * fpDrawIsCard()), which DAB lays apart and which stand on the bore */
		const int fpMend = !original && fpGunFile(source) && d->piece != 0 ? fpMendOf(source) : -1;
		const int colourFixes = !original && colourFixesFor(source);
		int coloursFixed = 0;
		const int uvFixes = !original && uvFixesFor(source);
		int uvsFixed = 0;
		struct beanSphere sphere;
		int sphered = 0;
		if (!levelFade && d->ownmat && d->tex < (uint32_t)ntex &&
		    (vbrec.stride == 16 || (vbrec.stride == 20 && !vbrec.uv20))) {
			struct beanVtx *all = malloc((size_t)(ntris > 0 ? ntris : 1) * 3 * sizeof(*all));
			int nall = 0;
			for (int c = 0; all && c < ntris * 3; c++)
				nall += readVtx(gpu, &vbrec, tris[c], uvscale, numbones > 0, &all[nall]);
			if (all && nall > 0) {
				sphereFrame(all, nall, &sphere);
				sphered = 1;
				GEVR_BEAN_LOG("gevr bean: %s: draw %d sphere-mapped, its %d corners without UV\n", source, di, nall);
			}
			free(all);
		}

		for (int t = 0; t < ntris; t++) {
			struct beanVtx corner[3];
			uint8_t rawAlpha[3] = { 255, 255, 255 };
			int ok = 1;
			for (int k = 0; k < 3; k++) {
				if (!(isTree ? readTreeVtx(gpu, &vbrec, tris[t * 3 + k], &corner[k])
				             : readVtx(gpu, &vbrec, tris[t * 3 + k], uvscale, numbones > 0, &corner[k]))) {
					ok = 0;
					break;
				}
                const uint8_t *raw = gpu + vbrec.off + tris[t*3+k]*vbrec.stride;
                if (mask || blendpic || decalpic) {
                    corner[k].uv[0] = (int16_t)be16(raw+20)/uvscale;
                    corner[k].uv[1] = (int16_t)be16(raw+22)/uvscale;
                }
                if (colourFixes)
                {
                    const uint32_t was = corner[k].argb;
                    corner[k].argb = fixVertexColour(source, vbrec.off, tris[t * 3 + k], corner[k].argb);
                    coloursFixed += corner[k].argb != was;
                }
                if (uvFixes && fixVertexUv(source, vbrec.off, tris[t * 3 + k], uvscale, corner[k].uv))
                    uvsFixed++;
                if (d->repaint)
                    repaintUv(d->repaint, corner[k].pos, corner[k].nrm, corner[k].uv);
                if (fpMend >= 0 && corner[k].pos[2] > s_fpMends[fpMend].zmin && corner[k].pos[1] > s_fpMends[fpMend].ymin)
                    corner[k].pos[0] += s_fpMends[fpMend].dx;
                if (sphered) sphereUv(&sphere, &corner[k]);
                for (int j=0; j<3; j++) if (fabsf(corner[k].pos[j]) > 1e8f) ok = 0;
				/* DAB ignores the native/fog alpha outside a fading material.
				 * Nintendo's blended shader has no material fade and many zeros.
				 * A first-person gun's material alpha fades nothing (below). */
				rawAlpha[k] = (uint8_t)(corner[k].argb >> 24);
				if (!(d->blend && ((d->alpha < 255 && !fpCards) || levelFade)))
					corner[k].argb |= 0xff000000u;
                if (mask) corner[k].argb = (corner[k].argb & 0xffffff) | (uint32_t)raw[24]<<24;
				/* DAB tints a level vertex by its material only in a draw of
				 * positions alone; the water's constant (0x131313, alpha 0) is
				 * its shader's, not a colour (gebeanLevelTriangles()). */
				if (!levelFade || vbrec.stride == 12)
				corner[k].argb = (
					((corner[k].argb >> 24) << 24)
					| ((((corner[k].argb >> 16) & 255) * ((cr >> 16) & 255) / 255) << 16)
					| ((((corner[k].argb >> 8) & 255) * ((cr >> 8) & 255) / 255) << 8)
					| ((corner[k].argb & 255) * (cr & 255) / 255));
			}
			if (ok) {
				/* DAB gebeanstage.c alphaTested(): the release's alpha test on its opaque
				 * level draws passes alpha greater than the draw's reference (127),
				 * of the picture's alpha times the vertex's. Control's yellow stripes
				 * down its stairs are cut-outs on vertices of alpha 0x7f: never
				 * drawn. Its floor's cross, at 0x80, is drawn whole. Not a blended
				 * draw's, whose vertex alpha blends as well. */
				if (levelFade && d->alphatest && !d->blend && !mask && d->alpharef &&
				    rawAlpha[0] <= d->alpharef && rawAlpha[1] <= d->alpharef && rawAlpha[2] <= d->alpharef) {
					untested++;
					continue;
				}
				if (isTree) beanTreeUvs(gpu, &vbrec, &tree, &tris[t * 3], corner);
				if (d->inst >= 0 && d->inst < ninst)
					for (int k = 0; k < 3; k++) {
						applyInst(corner[k].pos, insts[d->inst]);
						applyInstN(corner[k].nrm, insts[d->inst]);
					}
				int texi = decalpic ? otherTex : baseTex;
				int picAlpha = texi >= 0 && texi < MAX_TEX && texAlpha[texi];
				int picSoft = texi >= 0 && texi < MAX_TEX && texSoft[texi];
				/* Glass is a prop's (DAB gebeanBuildRigid()); DAB's first-person
				 * guns never take the material alpha. The RC-P90's magazine (c12
				 * 0.148 0.124 0.035, alpha 0, in the blended pass) drew as nothing
				 * in the hand, the gun seen through where it is. */
				int fades = 0, glass = !levelFade && !fpCards && d->blend && d->alpha < 255, xlu, cut;
				for (int k = 0; k < 3; k++)
					fades |= (corner[k].argb >> 24) < 0xf0;
				/* A level face is translucent by its picture or its vertices,
				 * never by the material constant, and an alpha-tested opaque
				 * draw is a cut-out (gebeanstage.c texIsXlu(), triFades(),
				 * alphaTested()). A model's is glass - the blended pass under
				 * a material alpha (gebean.c gebeanBuildRigid()) - or a picture
				 * with alpha that fades or is soft (xblamesh.c
				 * xblaMeshDrawSpan()). Anything else in the blended pass is
				 * drawn as the opaque surface it is, writing depth: Nintendo's
				 * logo drew two thirds of itself unsorted, without depth. */
				if (levelFade)
					xlu = !(d->alphatest && !d->blend) && (picSoft || ((picAlpha || d->blend) && fades));
				else
					xlu = glass || (picAlpha && (fades || picSoft));
				/* DAB's opaque leaf cuts a picture with alpha (writeLeaf()) */
				cut = (!watchGlass && d->alphatest) || (!levelFade && texi >= 0 && mesh->texCut[texi]) ||
				      (levelFade && d->blend && picAlpha && !xlu);
				uint8_t a = glass ? d->alpha : xlu ? 254 : 255;
				/* a metal gun's colour (DAB fpGunTint(), beanShadeTint()): in the
				 * hand a quarter down under its reflection, lit from above and in
				 * front of the eye; a pickup in full, lit from above. The glove
				 * keeps its own. */
				if (metal && !metalGlove) {
					static const float fpLight[3] = { 0.0f, 0.75f, -0.66f }, gunLight[3] = { 0.0f, 0.5f, 0.87f };
					uint32_t tint = metal->tint;
					if (fpCards)
						tint = (tint & 0xff000000u) | ((((tint >> 16) & 255) * 3 / 4) << 16) |
						       ((((tint >> 8) & 255) * 3 / 4) << 8) | ((tint & 255) * 3 / 4);
					for (int k = 0; k < 3; k++)
						corner[k].argb = (corner[k].argb & 0xff000000u) |
						                 (beanShadeTint(tint, corner[k].nrm, fpCards ? fpLight : gunLight) & 0xffffffu);
				}
				if (!pushTri(mesh, &corner[0], &corner[1], &corner[2], texi, a, cut,
						d->pal, d->numpal, boneSk, muzzle, slideb)) {
					break;
				}
				if (plain) mesh->tris[mesh->ntris - 1].flags |= GEVR_BEAN_F_PLAIN;
				/* DAB fpDrawIsCard(): piece 0 is the flash; and beanGunExtent()
				 * leaves the HD gun's small pictures (64x64 and under) out with
				 * the hand's, which takes every flash card - the rocket
				 * launcher's in its mouth is on no piece and no muzzle bone */
				/* DAB fpRound: the rocket launcher's round - the rocket (draw 2,
				 * less the launcher's back half it shares, its triangles wholly
				 * behind z 1000), the disc in its mouth (1) and the cap on its
				 * nose (21 and 22) */
				if (roundLauncher && (di == 1 || di == 21 || di == 22 ||
				                      (di == 2 && !(corner[0].pos[2] < 1000.0f && corner[1].pos[2] < 1000.0f &&
				                                    corner[2].pos[2] < 1000.0f))))
					mesh->tris[mesh->ntris - 1].flags |= GEVR_BEAN_F_ROUND;
				if (fpCards && (d->piece == 0 ||
				                (!original && texi >= 0 && mesh->texW[texi] <= 64 && mesh->texH[texi] <= 64)))
					mesh->tris[mesh->ntris - 1].flags |= GEVR_BEAN_F_FLASH;
				mesh->tris[mesh->ntris - 1].reflection=texi==(int)d->tex ? drawReflection : NULL;
                mesh->tris[mesh->ntris - 1].reflectionDiffuse=d->reflectionDiffuse;
                mesh->tris[mesh->ntris - 1].reflectionColour=d->reflectionColour;
                mesh->tris[mesh->ntris - 1].reflectionAlphaBase=d->reflectionAlphaBase;
				mesh->tris[mesh->ntris - 1].cuff = d->cuff;
				mesh->tris[mesh->ntris - 1].headsec = d->headsec;
				if (mesh->draws && mesh->ntris > triSrcCap) {
					int cap = mesh->tricaps > mesh->ntris ? mesh->tricaps : mesh->ntris;
					struct gevrBeanTriSrc *grown = realloc(mesh->triSrc, (size_t)cap * sizeof(*grown));
					if (grown) {
						mesh->triSrc = grown;
						triSrcCap = cap;
					} else
						freeScreenSources(mesh);
				}
				if (mesh->draws) {
					struct gevrBeanTriSrc *src = &mesh->triSrc[mesh->ntris - 1];
					const struct gevrBeanDrawSrc *ds = &mesh->draws[di];
					src->draw = (int16_t)di;
					src->pane = 0;
					for (int k = 0; k < 3; k++) {
						src->vi[k] = tris[t * 3 + k];
						if (ds->state && src->vi[k] < ds->nverts && (ds->state[src->vi[k]] & GEVR_BEAN_V_DROPPED))
							src->pane |= (uint8_t)(1 << k);
					}
				}
				notePass(&triPass, &passCap, mesh->ntris - 1, d->blend ? LDECAL_PASS_BLEND : 0);
                if (blendpic || decalpic) {
                    int seen = decalpic;
                    for (int k=0; k<3; k++) {
                        const uint8_t *raw = gpu+vbrec.off+tris[t*3+k]*32;
                        corner[k].uv[0] = (int16_t)be16(raw+16)/uvscale;
                        corner[k].uv[1] = (int16_t)be16(raw+18)/uvscale;
                        int a = decalpic ? 255 : raw[24];
                        seen |= a != 0;
                        corner[k].argb = (corner[k].argb & 0xffffff) | (uint32_t)a<<24;
                    }
                    /* The twin is drawn blended over its own draw (DAB: blend, twin) */
                    if (seen && pushTri(mesh, corner, corner+1, corner+2, decalpic ? baseTex : otherTex,
                            254, 0, d->pal, d->numpal, boneSk, muzzle, slideb)) {
                        mesh->tris[mesh->ntris-1].flags |= GEVR_BEAN_F_DECAL;
                        notePass(&triPass, &passCap, mesh->ntris - 1, LDECAL_PASS_BLEND | LDECAL_PASS_TWIN);
                    }
                }
			}
		}
		if (coloursFixed)
			GEVR_BEAN_LOG("gevr bean: %s: draw %d: %d corners' colours mended\n", source, di, coloursFixed);
		if (uvsFixed)
			GEVR_BEAN_LOG("gevr bean: %s: draw %d: %d corners' UVs mended\n", source, di, uvsFixed);
		free(tris);
	}
	int levelCached = 0;
	uint64_t levelKey = 0;
	if (levelFade && gevrBeanCacheStamp) {
		/* everything the passes read: the triangles, the clamps so far, the
		 * draws' passes and the pictures' alpha (#269, gevr_bean_cache.inc.h) */
		const int np = passCap < mesh->ntris ? passCap : mesh->ntris;
		levelKey = beanCacheTris(mesh, 1469598103934665603ull);
		levelKey = beanCacheFnv(levelKey, mesh->texClamp, sizeof(mesh->texClamp));
		levelKey = beanCacheFnv(levelKey, mesh->texClampBase, sizeof(mesh->texClampBase));
		if (triPass && np > 0)
			levelKey = beanCacheFnv(levelKey, triPass, (size_t)np);
		levelKey = beanCacheFnv(levelKey, texAlpha, sizeof(texAlpha));
		levelKey = beanCacheFnv(levelKey, texSoft, sizeof(texSoft));
		levelKey = beanCacheFnv(levelKey, source, strlen(source));
		levelCached = beanCacheLevelApply(mesh, source, levelKey);
		if (levelCached)
			GEVR_BEAN_LOG("gevr bean: %s: the level passes from the cache\n", source);
	}
	if (levelFade && !levelCached) {
		if (untested)
			GEVR_BEAN_LOG("gevr bean: %s: %d alpha-tested faces whose vertex alpha never passes left out\n", source, untested);
		const int twins = dropLevelTwins(mesh, triPass, passCap < mesh->ntris ? passCap : mesh->ntris, texAlpha);
		if (twins)
			GEVR_BEAN_LOG("gevr bean: %s: %d opaque twins the release never shows left out\n", source, twins);
		uint8_t fades[MAX_TEX];
		levelFadingTextures(mesh, triPass, passCap < mesh->ntris ? passCap : mesh->ntris, texAlpha, fades);
		const int unlit = paintLevelUnlit(mesh, triPass, passCap < mesh->ntris ? passCap : mesh->ntris, texAlpha,
		                                 levelDecalScale(source), 0);
		if (unlit)
			GEVR_BEAN_LOG("gevr bean: %s: %d black faces given the light of the lit faces beside them\n", source, unlit);
		markLevelDecals(mesh, triPass, passCap < mesh->ntris ? passCap : mesh->ntris, texAlpha,
		                levelDecalScale(source));
		const int unlitPlain = paintLevelUnlit(mesh, triPass, passCap < mesh->ntris ? passCap : mesh->ntris, texAlpha,
		                                      levelDecalScale(source), 1);
		if (unlitPlain)
			GEVR_BEAN_LOG("gevr bean: %s: %d black faces of draws with no UV or picture lit or (decals) flagged\n", source, unlitPlain);
		mesh->shadows = markLevelShadows(mesh, triPass, passCap < mesh->ntris ? passCap : mesh->ntris,
		                                 texAlpha, texSoft);
		const int posters = fixFlatPosters(mesh);
		if (posters)
			GEVR_BEAN_LOG("gevr bean: %s: %d poster faces flat on one point of their picture laid whole\n", source, posters);
		const int stacked = liftStackedDecals(mesh);
		if (stacked)
			GEVR_BEAN_LOG("gevr bean: %s: %d decal faces over another decal lifted off it\n", source, stacked);
		const int painted = fixPlainLevelFaces(mesh);
		if (painted)
			GEVR_BEAN_LOG("gevr bean: %s: %d blended triangles a later blended one paints over left out\n",
			              source, painted);
		clampLevelCutouts(mesh, texAlpha, fades);
		if (gevrBeanCacheStamp)
			beanCacheLevelStore(mesh, source, levelKey);
	} else if (!levelFade && rigidDecals)
		markRigidDecals(mesh, texAlpha);
	if (!levelFade && (strstr(source, "/prop/") || strstr(source, "\\prop\\"))) {
		const int clamped = clampPropCards(mesh, texAlpha, draws, ndraws);
		if (clamped)
			GEVR_BEAN_LOG("gevr bean: %s: %d cut-out cards sampled clamped\n", source, clamped);
	}
	free(triPass);
	free(draws);
	free(ibs);
	gevrCaffClose(&caff);
	free(file);
	if (mesh->ntris <= 0) {
		gevrBeanMeshFree(mesh);
		return 0;
	}
	GEVR_BEAN_LOG("gevr bean: %s %d tris, uv %.0f\n", source, mesh->ntris, uvscale);
	/* the mirrored side of a gun's lettering, once its triangles are built */
	if (!original && fpGunFile(source))
		fixLettering(mesh, source);
	*out = mesh;
	return 1;
}

void gevrBeanMeshFree(struct gevrBeanMesh *m)
{
	if (!m) {
		return;
	}
	freeScreenSources(m);
	free(m->tris);
	free(m);
}
