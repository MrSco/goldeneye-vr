/* A level picture the release fades by its vertices is sampled clamped where
 * DAB's clampCutouts() clamps it (#441, test_bean_fade_clamp.py).
 *
 *   fade_clamp               the loader's own cases, no game data
 *   fade_clamp FILE...       each level file loaded, DAB's rule checked against it
 */
#include "../src/gevr_bean_load.c"
#include "../src/gevr_bean_tex.c"
#include <assert.h>
void videoFreeCachedTexture(const void *addr) { (void)addr; }

static int failures;
#define CHECK(ok, ...) do { if (!(ok)) { failures++; printf("FAIL "); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* A 32x32 picture whose alpha runs from top to bottom by row, as Dam's lamp cone's */
static const void *rampPicture(const char *key, int top, int bottom)
{
	uint8_t *rgba = malloc(32 * 32 * 4);
	for (int y = 0; y < 32; y++)
		for (int x = 0; x < 32; x++) {
			uint8_t *p = rgba + (y * 32 + x) * 4;
			p[0] = p[1] = p[2] = 230;
			p[3] = (uint8_t)(top + (bottom - top) * y / 31);
		}
	return gevrBeanTexBindRgba(key, rgba, 32, 32);
}

/* one picture's triangle, v from v0 (its first corner) to v1 (the other two),
 * every corner at vertex alpha a */
static void cone(struct gevrBeanTri *t, int tex, float v0, float v1, uint8_t a)
{
	memset(t, 0, sizeof(*t));
	t->tex = (int16_t)tex;
	t->alpha = a < 0xf0 ? 254 : 255;
	t->uv[1] = v0;
	t->uv[3] = t->uv[5] = v1;
	t->uv[2] = 1.0f;
	for (int k = 0; k < 3; k++) {
		memset(t->rgba + k * 4, 255, 3);
		t->rgba[k * 4 + 3] = a;
	}
}

struct fadeCase {
	const char *name;
	int top, bottom;    /* the picture's first and last rows' alpha */
	float v0, v1;
	uint8_t vertexAlpha;
	int blended;        /* drawn in the release's blended pass */
	int clamped;        /* DAB clamps it */
};

static void ownCases(void)
{
	static const struct fadeCase cases[] = {
		/* Dam's server room lamp (#441): v 0 at the lamp to 1.32 at the floor,
		 * vertex alpha 0x82, its picture 6 at one edge and 234 at the other */
		{ "Dam's lamp cone", 6, 234, 0.0f, 1.32f, 0x82, 1, 1 },
		{ "the cone the other way up", 234, 6, 0.0f, 1.32f, 0x82, 1, 1 },
		{ "a cone a repeat on", 6, 234, 2.0f, 3.4f, 0x82, 1, 1 },
		/* the first clause: within one repeat, whatever the vertices */
		{ "a cut-out within its repeat", 0, 255, 0.0f, 1.0f, 0xff, 0, 1 },
		/* not a fade of the vertices: wrapped as before */
		{ "opaque vertices", 6, 234, 0.0f, 1.32f, 0xff, 1, 0 },
		/* a picture that is no fade: its edges alike */
		{ "edges alike", 120, 120, 0.0f, 1.32f, 0x82, 1, 0 },
		{ "edges apart under 0x80", 60, 180, 0.0f, 1.32f, 0x82, 1, 0 },
		/* half a repeat or more past its end: it means to repeat */
		{ "run past by half", 6, 234, 0.0f, 1.5f, 0x82, 1, 0 },
		/* starting off a repeat */
		{ "starting off a repeat", 6, 234, 0.25f, 1.32f, 0x82, 1, 0 },
	};
	for (unsigned c = 0; c < sizeof(cases) / sizeof(cases[0]); c++) {
		const struct fadeCase *f = &cases[c];
		struct gevrBeanTri tris[1];
		struct gevrBeanMesh m = { .tris = tris, .ntris = 1, .ntex = 1 };
		uint8_t texAlpha[MAX_TEX] = { 0 }, texSoft[MAX_TEX], fades[MAX_TEX];
		uint8_t pass[1] = { (uint8_t)(f->blended ? LDECAL_PASS_BLEND : 0) };
		char key[64];
		snprintf(key, sizeof(key), "fade-clamp:%u", c);
		m.standin[0] = rampPicture(key, f->top, f->bottom);
		m.texW[0] = m.texH[0] = 32;
		cone(&tris[0], 0, f->v0, f->v1, f->vertexAlpha);
		textureAlphaFlags(&m, texAlpha, texSoft);
		levelFadingTextures(&m, pass, 1, texAlpha, fades);
		clampLevelCutouts(&m, texAlpha, fades);
		CHECK(((m.texClamp[0] & 2) != 0) == f->clamped, "%s: t %s, DAB has it %s", f->name,
		      (m.texClamp[0] & 2) ? "clamped" : "wrapped", f->clamped ? "clamped" : "wrapped");
		if (f->clamped)
			CHECK(m.texClampBase[0][1] == floorf(f->v0), "%s: clamped from repeat %g, not %g", f->name,
			      m.texClampBase[0][1], floorf(f->v0));
	}
	printf("Fade clamp: %u cases of DAB's clampCutouts() rule\n", (unsigned)(sizeof(cases) / sizeof(cases[0])));
}

/* DAB's rule, from the loaded level's own triangles and pictures: a picture
 * with alpha whose v starts at a repeat and runs on past it by less than half,
 * on triangles the release fades by their vertices (translucent, a corner
 * under 0xf0; decals left out: the shadow pass turns those black), its first
 * and last rows' alpha 0x80 or more apart, is sampled clamped. */
static int levelFile(const char *path)
{
	struct gevrBeanMesh *m = NULL;
	int seen = 0;
	if (!gevrBeanLoad(path, 1, &m) || !m) {
		CHECK(0, "%s: not loaded", path);
		return 0;
	}
	for (int x = 0; x < m->ntex && x < MAX_TEX; x++) {
		float lo = 1e30f, hi = -1e30f;
		int fade = 0, first, last;
		const uint8_t *rgba;
		int w, h, alpha = 0;
		for (int i = 0; i < m->ntris; i++) {
			const struct gevrBeanTri *t = &m->tris[i];
			if (t->tex != x)
				continue;
			for (int k = 0; k < 3; k++) {
				lo = fminf(lo, t->uv[k * 2 + 1]);
				hi = fmaxf(hi, t->uv[k * 2 + 1]);
				fade |= t->alpha == 254 && !(t->flags & GEVR_BEAN_F_DECAL) && t->rgba[k * 4 + 3] < 0xf0;
			}
		}
		if (!fade || !gevrBeanTexture(m->standin[x], &rgba, &w, &h))
			continue;
		for (int i = 0; i < w * h && !alpha; i++)
			alpha = rgba[i * 4 + 3] < 0xf0;
		const float base = floorf(lo + 1.0f / 32.0f);
		if (!alpha || hi <= base + 1.0f + 1.0f / 32.0f || lo > base + 1.0f / 2048.0f || hi >= base + 1.5f ||
		    !levelTexEdgeAlpha(m, x, &first, &last) || abs(first - last) < 0x80)
			continue;
		seen++;
		CHECK(m->texClamp[x] & 2, "%s: picture %d (v %.3f to %.3f, edges %d and %d) wrapped: its foot samples its other edge",
		      path, x, lo, hi, first, last);
	}
	printf("%s: %d fading pictures past their repeat\n", path, seen);
	gevrBeanMeshFree(m);
	return seen;
}

int main(int argc, char **argv)
{
	ownCases();
	int seen = 0;
	for (int i = 1; i < argc; i++)
		seen += levelFile(argv[i]);
	if (argc > 1)
		CHECK(seen > 0, "no fading picture past its repeat in %d level files (Dam's lamp cone is one)", argc - 1);
	gevrBeanTexReset();
	if (failures) {
		printf("%d failure(s)\n", failures);
		return 1;
	}
	puts("PASS");
	return 0;
}
