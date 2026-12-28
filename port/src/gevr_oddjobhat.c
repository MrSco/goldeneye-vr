/*
 * Mods: Oddjob's hat in place of the throwing knife (docs/oddjob-hat.md).
 *
 * The hat is 007 Nightfire's (GameCube), converted by tools/gevr_oddjob_hat.py
 * into oddjob_hat.bin: two pictures, the hat's triangles (already lit into
 * vertex colours), its brim radius, and where Oddjob's right fist holds the
 * brim. The launcher's Mods page downloads it as the "oddjob-hat" pack
 * (ModManager.java) into texture-packs/oddjob-hat/; files/mods/ takes a
 * hand-made one. It is not in the APK.
 *
 * It replaces the knife at draw time only, as Bean's lists do: the knife's
 * display list nodes draw the hat instead (the first) or nothing (the rest),
 * so gameplay, hits and the network still see a throwing knife. The hand's
 * nodes are left to whoever draws them, so the hat sits in every look's hand:
 *   GthrowknifeZ     the first-person knife. The cartridge's model: the
 *                    blade, guard and handle are three nodes (149, 126, 60
 *                    vertices), the rest Bond's hand, which Bean draws its
 *                    glove on (gevr_bean.c applyMesh). GoldenEye X's: the
 *                    whole file is Perfect Dark's combat knife on the gun's
 *                    matrix (gevr_gexweapon.c KNIFE_DEF), held by its own
 *                    hand model on the gun's matrices; the hat goes on the
 *                    knife's matrix, at that hand's palm, measured once from
 *                    the first frame it is drawn in.
 *   PchrknifeZ       a thrown knife (gevrHatThrown; hunting knives share it)
 *   PchrthrowknifeZ  throwing knives lying in the level
 * A thrown knife spins about its model's Y, so the prop hat's crown is +Y and
 * it flies flat. The lists keep the node's own render mode (types 3 and 4:
 * texel times shade where shade alpha is full), so the hat is fogged and
 * depth-tested with the hand beside it.
 *
 * Oddjob Hats (net_rules.h, GE32's scenario) draws its throwing knives as a hat
 * whatever the Mods say: the pack's when Mods > Oddjob's hat is on and the pack
 * is here (it overrides), else Oddjob's own out of the player's ROM (ownLoad:
 * CoddjobZ's head list, its hat's faces and the commands that load their
 * picture, drawn as they are with the vertices moved into the knife's place).
 *
 * files/gevr_oddjobhat.txt tunes it live (re-read when it changes):
 *   held <brim radius> <dx> <dy> <dz> <yaw> <pitch> <roll>
 *   gex  <brim radius> <dx> <dy> <dz> <yaw> <pitch> <roll>
 *   prop <brim radius> <dx> <dy> <dz> <pitch>
 *   height <times>   (the crown's height, 1 by default)
 * in model units and degrees; held and gex turn about the fist (yaw about
 * the knife's axis, pitch across the hand, roll about the forearm).
 */

#include <ultra64.h>
#include <PR/gbi.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include <bondtypes.h>
#include <bondconstants.h>

#include "gevr_control.h"
#include "system.h"
#include "gevr_oddjobhat.h"
#ifdef __ANDROID__
#include <android/log.h>
#endif
#include "gevr_gexmodel.h"
#include "gevr_gexweapon.h"
#include "gevr_model.h"
#include "boss.h"
#include "chrobjdata.h"
#include "image.h"
#include "objecthandler.h"

extern int netOddjobHatsActive(void);   /* net_core.c: the round plays Oddjob Hats */
extern s32 g_gevrHandPatchSkip;         /* gevr_handpatch.c */

#ifdef __ANDROID__
#define HAT_DIR "/sdcard/Android/data/com.gevr.port/files/"
#else
#define HAT_DIR ""
#endif
static const char *const s_files[] = {
	HAT_DIR "mods/oddjob_hat.bin",                       /* a hand-made one wins, for testing */
	HAT_DIR "texture-packs/oddjob-hat/oddjob_hat.bin",   /* the launcher's download */
};

/* the game's log is private on a release build; logcat (GEVR-Hat) is not */
#define hatLog(...) do { \
	sysLogPrintf(LOG_NOTE, __VA_ARGS__); \
	HAT_LOGCAT(__VA_ARGS__); \
} while (0)
#ifdef __ANDROID__
#define HAT_LOGCAT(...) __android_log_print(ANDROID_LOG_INFO, "GEVR-Hat", __VA_ARGS__)
#else
#define HAT_LOGCAT(...) ((void)0)
#endif
#define HAT_TUNE HAT_DIR "gevr_oddjobhat.txt"

enum { HAT_HELD, HAT_THROWN, HAT_PICKUP, HAT_KINDS };

#define HAT_MAX_TEX    4
#define HAT_MAX_NODES  64
#define HAT_THROWN_MAX 64
/* a model loaded into several headers is several registrations: the held
 * knife goes into each hand's copy (gun.c copy_of_body_obj_header), and
 * GoldenEye X's weapon panel loads its own */
#define HAT_MAX_REGS   16

/* GthrowknifeZ's fist, measured on the cartridge's model (tools/gevr_model_export.py),
 * in its group's space: the centre of the fist on the knife's axis, the
 * forearm's direction into the fist, and the knife's axis towards its handle */
static const float s_fist[3] = { 0.49f, 12.54f, 42.72f };
static const float s_forearm[3] = { 0.016f, 0.205f, 0.979f };
static const float s_knife[3] = { -0.003f, 0.933f, 0.360f };

/* GoldenEye X's hand model: the right wrist's matrix, its palm along it (gun.c) */
extern f32 D_800364CC;                               /* the level scale: view units a centimetre */

/* the flat screen's dual hats: each hand this much further out (viewmodel
 * units; the throwing knife's own place is 14 either side of the middle) */
#define HAT_FLAT_SPREAD 10.0f

#define GEX_WRIST  2
#define GEX_PALM_Z 50.0f

struct hatCorner {
	float p[3], st[2];
	u8 rgba[4];
	u8 tex;
};

/* a hat as triangles and pictures: the pack's file, or Bean's Oddjob's (beanLoad) */
struct hatMesh {
	int ok;
	float stretch;     /* the file's crown height to draw: 1 when the converter fixed it (GEVRHAT2) */
	float radius;
	float fist[3], forearm[3], up[3];
	int ntex;
	u8 *rgba[HAT_MAX_TEX];
	int w[HAT_MAX_TEX], h[HAT_MAX_TEX];
	int ntri;
	struct hatCorner *corners;
	u16 (*standin)[16 * 16];   /* its pictures' addresses in the lists (gevrHatTexture) */
};

static u16 s_standin[2][HAT_MAX_TEX][16 * 16] __attribute__((aligned(8)));
static struct hatMesh s_hat = { .standin = s_standin[0] };
static struct hatMesh s_bean = { .standin = s_standin[1] };

/* where a hat comes from: the pack's file, Oddjob's own model, or Bean's Oddjob (below) */
enum { SRC_NONE, SRC_PACK, SRC_OWN, SRC_BEAN };

/*
 * Oddjob's own hat. CoddjobZ's head list begins with it: 56 faces on texture
 * 0x784, its vertices 0 to 70, the brim ring at y 78-85 and the crown at
 * 173-199 (tools/gevr_model_export.py on the NTSC-U cartridge); the face is
 * other textures. A private copy of the model keeps that texture's faces only
 * (gevr_model.h gevrModelKeepHeader), its own texture pool holding the
 * picture, loaded once and kept. The commands up to the last face are copied
 * whole but the matrices and the geometry mode, each G_VTX's w1 the index of
 * its first vertex here.
 */
#define OWN_TEXTURE   0x784
#define OWN_MODELSIZE 0x80000
#define OWN_BUFSIZE   0xc0000
#define OWN_MAX_VTX   512
#define OWN_MAX_CMDS  512

static struct {
	int tried, ok;
	float radius;
	Gfx cmds[OWN_MAX_CMDS];
	int ncmds;
	Vtx verts[OWN_MAX_VTX];
	float pos[OWN_MAX_VTX][3];   /* hat space: the brim's centre the origin, +Y the crown */
	int nverts;
} s_own;

/* the Nightfire hat's grip (oddjob_hat.bin 1.1), in its brim radii: Oddjob's
 * right fist at the brim's edge and a little under it, the forearm, the hat's up */
static const float s_ownFist[3] = { 0.884f, -0.296f, -0.217f };
static const float s_ownForearm[3] = { -0.112f, -0.052f, -0.992f };
static const float s_ownUp[3] = { 0.156f, 0.985f, -0.070f };

static int hatSource(void);
/* a hat already loaded is drawn: cheap, for what is asked of every node drawn */
static int hatReady(void)
{
	return (VrOddjobHat && s_hat.ok) || ((s_own.ok || s_bean.ok) && netOddjobHatsActive());
}

struct hatModel {
	struct ModelFileHeader *header;
	int kind;
	int drawn;         /* logged its first draw */
	unsigned used;     /* when last drawn, to reuse the oldest */
	ModelNode *nodes[HAT_MAX_NODES];
	u8 knife[HAT_MAX_NODES];
	int nnodes;
	ModelNode *hatNode;
	int matrix;
	int gex;           /* GoldenEye X's knife: the fist is measured at its first draw */
	int placed;        /* the fist below is known */
	float fist[3], forearm[3], handle[3];   /* in the hat node's matrix space */
	float origin[3];   /* the model's origin in that space (props) */
	Vtx *vtx;
	Gfx *gdl;
	int built;
	int src;           /* the source vtx and gdl were made for */
};

static struct hatModel s_models[HAT_MAX_REGS];
static unsigned s_clock;
static struct Model *s_thrown[HAT_THROWN_MAX];
static int s_nthrown;

static struct {
	float held[7];
	float gex[7];
	float prop[5];
	float height;      /* the crown's height, times (on top of the file's own fix) */
	float spread;      /* the flat screen: each hand's move outwards while both hold a hat */
	long long stamp;
	int frames;
} s_tune = { { 133.0f, 0, 0, 0, 0, 0, 0 }, { 133.0f, 0, 0, 0, 0, 0, 0 }, { 200.0f, 0, 0, 0, 0 }, 1.0f, HAT_FLAT_SPREAD, -1, 0 };

static u32 rd32(const u8 *p) { u32 v; memcpy(&v, p, 4); return v; }
static float rdf(const u8 *p) { float v; memcpy(&v, p, 4); return v; }

/* The file as last looked for; NULL: none (the default). Looked for as a stage starts, behind its
 * loading screen, and for the menus' rows, never in play: until 2026-12-28 a knife in the hand or
 * lying about asked the disk every 2 s, and a slow one held the picture (test_game_thread_files.py). */
static const char *s_file;

static void hatLook(void)
{
	struct stat st;
	s_file = NULL;
	for (unsigned i = 0; i < sizeof(s_files) / sizeof(s_files[0]) && !s_file; i++)
		if (stat(s_files[i], &st) == 0 && st.st_size > 64) s_file = s_files[i];
}

static void hatLoad(void)
{
	static const char *s_failed;
	const char *path;
	FILE *f;
	long size;
	u8 *data, *p, *end;
	if (s_hat.ok) return;
	path = s_file;
	if (!path || path == s_failed) return;
	f = fopen(path, "rb");
	if (!f) return;
	s_failed = path;   /* until it loads: a broken file is reported once */
	fseek(f, 0, SEEK_END);
	size = ftell(f);
	fseek(f, 0, SEEK_SET);
	data = size > 64 ? malloc((size_t)size) : NULL;
	if (!data || fread(data, 1, (size_t)size, f) != (size_t)size) {
		free(data);
		fclose(f);
		return;
	}
	fclose(f);
	p = data;
	end = data + size;
	/* GEVRHAT1 (the 1.0 pack) still has the capture's stretched height */
	if (memcmp(p, "GEVRHAT2", 8) == 0) s_hat.stretch = 1.0f;
	else if (memcmp(p, "GEVRHAT1", 8) == 0) s_hat.stretch = 0.55f;
	else goto bad;
	p += 8;
	s_hat.radius = rdf(p);
	for (int k = 0; k < 3; k++) {
		s_hat.fist[k] = rdf(p + 4 + k * 4);
		s_hat.forearm[k] = rdf(p + 16 + k * 4);
		s_hat.up[k] = rdf(p + 28 + k * 4);
	}
	p += 40;
	s_hat.ntex = (int)rd32(p);
	p += 4;
	if (s_hat.ntex < 1 || s_hat.ntex > HAT_MAX_TEX || !(s_hat.radius > 0)) goto bad;
	for (int t = 0; t < s_hat.ntex; t++) {
		int w, h;
		if (p + 4 > end) goto bad;
		w = p[0] | p[1] << 8;
		h = p[2] | p[3] << 8;
		p += 4;
		if (w < 1 || h < 1 || w > 512 || h > 512 || p + w * h * 4 > end) goto bad;
		s_hat.rgba[t] = malloc((size_t)w * h * 4);
		memcpy(s_hat.rgba[t], p, (size_t)w * h * 4);
		s_hat.w[t] = w;
		s_hat.h[t] = h;
		p += w * h * 4;
	}
	if (p + 4 > end) goto bad;
	s_hat.ntri = (int)rd32(p);
	p += 4;
	if (s_hat.ntri < 1 || s_hat.ntri > 20000 || p + (size_t)s_hat.ntri * 3 * 28 > end) goto bad;
	s_hat.corners = malloc((size_t)s_hat.ntri * 3 * sizeof(struct hatCorner));
	for (int i = 0; i < s_hat.ntri * 3; i++, p += 28) {
		struct hatCorner *c = &s_hat.corners[i];
		for (int k = 0; k < 3; k++) c->p[k] = rdf(p + k * 4);
		c->st[0] = rdf(p + 12);
		c->st[1] = rdf(p + 16);
		memcpy(c->rgba, p + 20, 4);
		c->tex = p[24] < s_hat.ntex ? p[24] : 0;
	}
	free(data);
	s_hat.ok = 1;
	hatLog("oddjob hat: %s: %d triangles, %d pictures", path, s_hat.ntri, s_hat.ntex);
	return;
bad:
	for (int t = 0; t < HAT_MAX_TEX; t++) {
		free(s_hat.rgba[t]);
		s_hat.rgba[t] = NULL;
	}
	free(data);
	sysLogPrintf(LOG_WARNING, "oddjob hat: %s is not a hat file from tools/gevr_oddjob_hat.py", path);
}

void gevrHatStageStart(void)
{
	if (s_hat.ok) return;
	hatLook();
	hatLoad();   /* with the row off too: it may be turned on in play */
}

int gevrHatAvailable(void)
{
	static u64 nextLook;
	const u64 now = sysGetMicroseconds();
	if (!s_hat.ok && bossGetStageNum() == LEVELID_TITLE && now >= nextLook) {
		nextLook = now + 2000000;   /* the launcher's download may have come */
		hatLook();
	}
	return s_hat.ok || s_file != NULL;
}

static void tuneCheck(void);

float gevrHatDualSpread(void)
{
	/* only while the held knife really draws as the hat: a hat loaded and
	 * this ROM's knife one it was fitted to */
	if (!hatReady()) return 0.0f;
	for (int r = 0; r < HAT_MAX_REGS; r++)
		if (s_models[r].kind == HAT_HELD && s_models[r].header) {
			tuneCheck();
			return s_tune.spread;
		}
	return 0.0f;
}

static int nodeOp(const ModelNode *n)
{
	return n ? (n->Opcode & 0xff) : 0;
}

/* as gevr_bean.c's nodeMatrix: the matrix of the group a node hangs from */
static int nodeMatrix(ModelNode *n, float origin[3])
{
	for (; n; n = n->Parent) {
		if (!n->Data) continue;
		switch (nodeOp(n)) {
		case MODELNODE_OPCODE_HEADER:
			return n->Data->Header.MatrixIndex;
		case MODELNODE_OPCODE_GROUP:
			for (int k = 0; k < 3; k++) origin[k] = -n->Data->Group.Origin.f[k];
			return n->Data->Group.MatrixIDs[0];
		case MODELNODE_OPCODE_GROUPSIMPLE:
			for (int k = 0; k < 3; k++) origin[k] = -n->Data->GroupSimple.Origin.f[k];
			return n->Data->GroupSimple.Group1;
		}
	}
	return -1;
}

/* every display list node, through the children and what switches, LODs and
 * BSPs point at (as gevr_bean.c applyMesh walks) */
static void collect(struct hatModel *m, ModelNode *n, int depth)
{
	for (; n && depth < 64; n = n->Next) {
		const int op = nodeOp(n);
		if (op == MODELNODE_OPCODE_DL && n->Data) {
			int seen = 0;
			for (int i = 0; i < m->nnodes; i++) seen |= m->nodes[i] == n;
			if (seen) continue;
			if (m->nnodes < HAT_MAX_NODES) m->nodes[m->nnodes++] = n;
		}
		if (n->Data) {
			ModelNode *a = op == MODELNODE_OPCODE_SWITCH ? n->Data->Switch.Controls
			             : op == MODELNODE_OPCODE_LOD    ? n->Data->LOD.Affects
			             : op == MODELNODE_OPCODE_BSP    ? n->Data->BSP.leftChild : NULL;
			ModelNode *b = op == MODELNODE_OPCODE_BSP ? n->Data->BSP.rightChild : NULL;
			if (a && a != n->Child) collect(m, a, depth + 1);
			if (b && b != n->Child) collect(m, b, depth + 1);
		}
		if (n->Child) collect(m, n->Child, depth + 1);
	}
}

/* a list's address: the renderer's rule (gfx_pc.cpp seg_addr): a word under
 * 0x10000000 with a segment byte is a segment offset, else a host pointer */
static void *ownAddr(uintptr_t w1, void *base, void *verts)
{
	if ((w1 >> 28) == 0 && (w1 & 0x0f000000u)) {
		const unsigned seg = (unsigned)(w1 >> 24) & 0xf;
		const uintptr_t ofs = w1 & 0x00fffffeu;
		if (seg == SPSEGMENT_MODEL_COL1 && base) return (u8 *)base + ofs;
		if (seg == SPSEGMENT_MODEL_VTX && verts) return (u8 *)verts + ofs;
		return NULL;
	}
	return (void *)w1;
}

/* one list's commands into s_own (calls followed, a branch ends it); -1 when
 * it cannot be read or does not fit. used[] marks the vertices a face draws. */
static int ownTake(const Gfx *g, void *base, void *verts, int cache[16], u8 *used, int *faces, int *last, int depth)
{
	for (int n = 0; g && n < 4096; n++, g++) {
		const u8 op = (u8)(g->words.w0 >> 24);
		Gfx *out;
		if (op == (u8)G_ENDDL) return 0;
		if (op == (u8)G_DL) {
			if (depth > 4 || ownTake(ownAddr(g->words.w1, base, verts), base, verts, cache, used, faces, last, depth + 1) < 0)
				return -1;
			if ((g->words.w0 >> 16) & 1) return 0;   /* G_DL_NOPUSH: a branch */
			continue;
		}
		/* the opcodes as bytes: F3D's immediate ones are negative here (G_IMMFIRST) */
		if (op == (u8)G_MTX || op == (u8)G_POPMTX || op == (u8)G_SETGEOMETRYMODE || op == (u8)G_CLEARGEOMETRYMODE ||
		    op == (u8)G_MOVEWORD || op == (u8)G_MOVEMEM)
			continue;   /* the knife's matrix, and the hat's own geometry mode (build) */
		if (op == 0xb1 && g->words.w0 == 0xb1000000u && g->words.w1 == 0) continue;   /* a face struck out */
		if (s_own.ncmds >= OWN_MAX_CMDS) return -1;
		out = &s_own.cmds[s_own.ncmds++];
		*out = *g;
		if (op == (u8)G_VTX) {
			const int count = (int)(g->words.w0 & 0xffff) / (int)sizeof(Vtx), v0 = (int)(g->words.w0 >> 16) & 0xf;
			const Vtx *v = ownAddr(g->words.w1, base, verts);
			if (!v || count < 1 || v0 + count > 16 || s_own.nverts + count > OWN_MAX_VTX) return -1;
			memcpy(&s_own.verts[s_own.nverts], v, (size_t)count * sizeof(Vtx));
			for (int i = 0; i < count; i++) cache[v0 + i] = s_own.nverts + i;
			out->words.w1 = (uintptr_t)s_own.nverts;
			s_own.nverts += count;
		} else if (op == (u8)G_TRI1 || op == 0xb1) {
			int idx[12], k = 0;
			if (op == (u8)G_TRI1) {
				for (int c = 0; c < 3; c++) idx[k++] = (int)((g->words.w1 >> (16 - 8 * c)) & 0xff) / 10;
			} else {
				for (int t = 0; t < 4; t++) {
					const int x = (int)(g->words.w1 >> (8 * t)) & 0xf, y = (int)(g->words.w1 >> (8 * t + 4)) & 0xf;
					const int z = (int)(g->words.w0 >> (4 * t)) & 0xf;
					if (x || y || z) { idx[k++] = x; idx[k++] = y; idx[k++] = z; }
				}
			}
			for (int i = 0; i < k; i++) {
				if (idx[i] > 15 || cache[idx[i]] < 0) return -1;
				used[cache[idx[i]]] = 1;
			}
			*faces += k / 3;
			*last = s_own.ncmds;
		}
	}
	return -1;
}

#define OWN_NODES 96
static void ownNodes(ModelNode *n, ModelNode **list, int *count, int depth)
{
	for (; n && depth < 64; n = n->Next) {
		const int op = nodeOp(n);
		if ((op == MODELNODE_OPCODE_DL || op == MODELNODE_OPCODE_DLCOLLISION) && n->Data) {
			int seen = 0;
			for (int i = 0; i < *count; i++) seen |= list[i] == n;
			if (!seen && *count < OWN_NODES) list[(*count)++] = n;
		}
		if (n->Data) {
			ModelNode *a = op == MODELNODE_OPCODE_SWITCH ? n->Data->Switch.Controls
			             : op == MODELNODE_OPCODE_LOD    ? n->Data->LOD.Affects
			             : op == MODELNODE_OPCODE_BSP    ? n->Data->BSP.leftChild : NULL;
			ModelNode *b = op == MODELNODE_OPCODE_BSP ? n->Data->BSP.rightChild : NULL;
			if (a && a != n->Child) ownNodes(a, list, count, depth + 1);
			if (b && b != n->Child) ownNodes(b, list, count, depth + 1);
		}
		if (n->Child) ownNodes(n->Child, list, count, depth + 1);
	}
}

/* Oddjob's own hat, once: his model loaded into a buffer of its own, kept to
 * the hat's texture, the first list with faces left read into s_own */
static void ownLoad(void)
{
	static ModelFileHeader header;
	static struct texpool pool;
	static u8 *buf;
	static u8 used[OWN_MAX_VTX];
	ModelNode *nodes[OWN_NODES];
	ModelFileHeader *keepWas = gevrModelKeepHeader;
	const u32 texWas = gevrModelKeepTexture;
	const s32 patchWas = g_gevrHandPatchSkip;
	const ChrModelFileRecord *rec;
	int nnodes = 0, faces = 0, nused = 0;
	const u64 t0 = sysGetMicroseconds();
	float lo = 1e9f, hi = -1e9f, ring = 0, cx = 0, cz = 0, cy = 0, r = 0;

	if (s_own.tried) return;
	s_own.tried = 1;
	rec = c_item_entries ? &c_item_entries[BODY_Oddjob] : NULL;
	if (!rec || !rec->header || !rec->filename || (!buf && !(buf = malloc(OWN_BUFSIZE)))) {
		hatLog("oddjob hat: no Oddjob model to take his hat from");
		return;
	}
	header = *rec->header;
	texInitPool(&pool, buf + OWN_MODELSIZE, OWN_BUFSIZE - OWN_MODELSIZE);
	gevrModelKeepHeader = &header;
	gevrModelKeepTexture = OWN_TEXTURE;
	g_gevrHandPatchSkip = TRUE;
	load_object_fill_header(&header, (u8 *)rec->filename, buf, OWN_MODELSIZE, &pool);
	g_gevrHandPatchSkip = patchWas;
	gevrModelKeepHeader = keepWas;
	gevrModelKeepTexture = texWas;
	if (!header.RootNode) {
		hatLog("oddjob hat: %s did not load", rec->filename);
		return;
	}
	ownNodes(header.RootNode, nodes, &nnodes, 0);
	/* the texture dresses other parts too (7 faces elsewhere on the cartridge):
	 * the hat is the list with the most of its faces, read again at the end */
	for (int pass = 0, best = -1, most = 0; pass < 2; pass++) {
		for (int i = pass ? best : 0; i < (pass ? best + 1 : nnodes); i++) {
			const int op = nodeOp(nodes[i]);
			void *base = op == MODELNODE_OPCODE_DL ? nodes[i]->Data->DisplayList.BaseAddr
			                                      : nodes[i]->Data->DisplayListCollisions.BaseAddr;
			void *verts = op == MODELNODE_OPCODE_DL ? (void *)nodes[i]->Data->DisplayList.Vertices
			                                       : (void *)nodes[i]->Data->DisplayListCollisions.Vertices;
			const Gfx *gdl = op == MODELNODE_OPCODE_DL ? nodes[i]->Data->DisplayList.Primary
			                                           : nodes[i]->Data->DisplayListCollisions.Primary;
			int cache[16], last = 0, here = 0;
			base = ownAddr((uintptr_t)base, NULL, NULL);
			verts = ownAddr((uintptr_t)verts, base, NULL);
			for (int k = 0; k < 16; k++) cache[k] = -1;
			s_own.ncmds = s_own.nverts = 0;
			memset(used, 0, sizeof(used));
			if (ownTake(ownAddr((uintptr_t)gdl, base, verts), base, verts, cache, used, &here, &last, 0) < 0) {
				hatLog("oddjob hat: %s list %d (op %d) could not be read: list %p base %p vertices %p, %d commands %d vertices",
				       rec->filename, i, op, (void *)gdl, base, verts, s_own.ncmds, s_own.nverts);
				continue;
			}
			if (pass) {
				faces = here;
				s_own.ncmds = last;   /* what follows the last face is the face's pictures */
			} else if (here > most) {
				most = here;
				best = i;
			}
		}
		if (best < 0) break;
	}
	if (!faces) {
		hatLog("oddjob hat: %s has no faces on texture 0x%03x (%d lists): not the hat it was fitted to",
		       rec->filename, OWN_TEXTURE, nnodes);
		return;
	}
	/* hat space: the brim (the lowest sixth of the hat) centred at the origin, +Y the crown */
	for (int i = 0; i < s_own.nverts; i++)
		if (used[i]) {
			const float y = s_own.verts[i].v.ob[1];
			lo = y < lo ? y : lo;
			hi = y > hi ? y : hi;
		}
	for (int i = 0; i < s_own.nverts; i++)
		if (used[i] && s_own.verts[i].v.ob[1] <= lo + (hi - lo) / 6.0f) {
			cx += s_own.verts[i].v.ob[0];
			cy += s_own.verts[i].v.ob[1];
			cz += s_own.verts[i].v.ob[2];
			ring++;
		}
	cx /= ring;
	cy /= ring;
	cz /= ring;
	for (int i = 0; i < s_own.nverts; i++) {
		s_own.pos[i][0] = s_own.verts[i].v.ob[0] - cx;
		s_own.pos[i][1] = s_own.verts[i].v.ob[1] - cy;
		s_own.pos[i][2] = s_own.verts[i].v.ob[2] - cz;
		if (used[i]) {
			const float d = sqrtf(s_own.pos[i][0] * s_own.pos[i][0] + s_own.pos[i][2] * s_own.pos[i][2]);
			r = d > r ? d : r;
			nused++;
		}
	}
	if (!(r > 0)) return;
	s_own.radius = r;
	s_own.ok = 1;
	hatLog("oddjob hat: Oddjob's own from %s: %d faces on %d vertices (of %d loaded), %d commands, brim radius %.0f,"
	       " crown %.0f up, %d ms", rec->filename, faces, nused, s_own.nverts, s_own.ncmds, r, hi - cy,
	       (int)((sysGetMicroseconds() - t0) / 1000));
}

/* Bean's Oddjob's hat, once (gevr_bean.c gevrBeanOddjobHat: copied out, so it
 * outlives Bean's level): as the pack's, its grip Oddjob's own's */
static void beanLoad(void)
{
	extern int gevrBeanOddjobHat(float **xyz, float **st, unsigned char **rgba, int *ntri, unsigned char **picture,
	                             int *w, int *h);
	static int tried;
	float *xyz = NULL, *st = NULL, lo = 1e30f, hi = -1e30f, ring = 0, cx = 0, cy = 0, cz = 0, r = 0;
	unsigned char *rgba = NULL, *picture = NULL;
	int ntri = 0, w = 0, h = 0;
	if (tried) return;
	tried = 1;
	if (!gevrBeanOddjobHat(&xyz, &st, &rgba, &ntri, &picture, &w, &h)) return;
	s_bean.corners = malloc((size_t)ntri * 3 * sizeof(struct hatCorner));
	if (!s_bean.corners) return;
	/* hat space as Oddjob's own (ownLoad): the brim's centre the origin, +Y the crown */
	for (int i = 0; i < ntri * 3; i++) {
		lo = xyz[i * 3 + 1] < lo ? xyz[i * 3 + 1] : lo;
		hi = xyz[i * 3 + 1] > hi ? xyz[i * 3 + 1] : hi;
	}
	for (int i = 0; i < ntri * 3; i++)
		if (xyz[i * 3 + 1] <= lo + (hi - lo) / 6.0f) {
			cx += xyz[i * 3];
			cy += xyz[i * 3 + 1];
			cz += xyz[i * 3 + 2];
			ring++;
		}
	cx /= ring;
	cy /= ring;
	cz /= ring;
	for (int i = 0; i < ntri * 3; i++) {
		struct hatCorner *c = &s_bean.corners[i];
		float d;
		c->p[0] = xyz[i * 3] - cx;
		c->p[1] = xyz[i * 3 + 1] - cy;
		c->p[2] = xyz[i * 3 + 2] - cz;
		c->st[0] = st[i * 2];
		c->st[1] = st[i * 2 + 1];
		memcpy(c->rgba, &rgba[i * 4], 4);
		c->tex = 0;
		d = sqrtf(c->p[0] * c->p[0] + c->p[2] * c->p[2]);
		r = d > r ? d : r;
	}
	free(xyz);
	free(st);
	free(rgba);
	if (!(r > 0)) {
		free(picture);
		return;
	}
	s_bean.radius = r;
	s_bean.stretch = 1.0f;
	for (int k = 0; k < 3; k++) {
		s_bean.fist[k] = s_ownFist[k] * r;
		s_bean.forearm[k] = s_ownForearm[k];
		s_bean.up[k] = s_ownUp[k];
	}
	s_bean.ntex = 1;
	s_bean.rgba[0] = picture;
	s_bean.w[0] = w;
	s_bean.h[0] = h;
	s_bean.ntri = ntri;
	s_bean.ok = 1;
	hatLog("oddjob hat: Bean's Oddjob's: %d triangles, brim radius %.0f, crown %.0f up, picture %dx%d", ntri, r, hi - cy, w, h);
}

/* the hat a knife draws as: the pack's while Mods > Oddjob's hat is on and the
 * file is here (it overrides), else in Oddjob Hats Oddjob's own: Bean's with
 * Bean on, the cartridge's otherwise; else none (the knife) */
static int hatSource(void)
{
	extern int gevrBeanIsEnabled(void);
	if (VrOddjobHat && s_hat.ok) return SRC_PACK;
	if (netOddjobHatsActive()) {
		if (gevrBeanIsEnabled()) {
			beanLoad();
			if (s_bean.ok) return SRC_BEAN;
		}
		ownLoad();
		if (s_own.ok) return SRC_OWN;
	}
	return SRC_NONE;
}

/* a registration for a new model: a free one, else the one drawn longest ago (a free
 * one's "used" is its last model's: never weighed against a live one's) */
static struct hatModel *hatRegPick(void)
{
	struct hatModel *m = NULL;
	for (int r = 0; r < HAT_MAX_REGS; r++)
		if (!s_models[r].header) return &s_models[r];
	for (int r = 0; r < HAT_MAX_REGS; r++)
		if (!m || s_models[r].used < m->used) m = &s_models[r];
	return m;
}

void gevrHatModelLoaded(struct ModelFileHeader *header, const char *name)
{
	int kind, found = 0, want, counts = 0;
	char list[160] = "";
	struct hatModel *m = NULL;
	const GexWeaponDef *gex = NULL;
	if (!header || !name) return;
	for (int r = 0; r < HAT_MAX_REGS; r++)
		if (s_models[r].header == header) {
			m = &s_models[r];
			m->header = NULL;   /* the header holds another load now */
		}
	if (strcmp(name, "GthrowknifeZ") == 0) kind = HAT_HELD;
	else if (strcmp(name, "PchrknifeZ") == 0) kind = HAT_THROWN;
	else if (strcmp(name, "PchrthrowknifeZ") == 0) kind = HAT_PICKUP;
	else return;
	if (!m) m = hatRegPick();
	memset(m->nodes, 0, sizeof(m->nodes));
	memset(m->knife, 0, sizeof(m->knife));
	m->kind = kind;
	m->nnodes = 0;
	m->hatNode = NULL;
	m->drawn = 0;
	m->used = s_clock;
	m->gex = kind == HAT_HELD && gevrGexPendingFile != NULL;
	m->placed = 0;
	if (m->gex) gex = gevrGexWeaponGet(ITEM_THROWKNIFE);
	if (m->gex && !gex) return;
	collect(m, header->RootNode, 0);
	/* the knife's nodes: GoldenEye X's file is the knife alone (one list,
	 * 347 vertices, loading the blade's matrix itself; its hand is another
	 * model); the cartridge's held knife's blade, guard and handle by their
	 * vertex counts; a prop is the knife alone. Another ROM's model is left be. */
	for (int i = 0; i < m->nnodes; i++) {
		int n = m->nodes[i]->Data->DisplayList.numVertices;
		float o[3];
		int mtx = nodeMatrix(m->nodes[i], o);
		if (m->gex) m->knife[i] = 1;
		else if (kind == HAT_HELD) m->knife[i] = n == 149 || n == 126 || n == 60;
		else m->knife[i] = n == 39 && m->nnodes == 1;
		if (m->knife[i] && !m->hatNode) m->hatNode = m->nodes[i];
		found += m->knife[i];
		if (counts < (int)sizeof(list) - 16)
			counts += snprintf(list + counts, sizeof(list) - counts, " %d@%d%s", n, mtx, m->knife[i] ? "*" : "");
	}
	want = m->gex ? found : kind == HAT_HELD ? 3 : 1;
	if (!found || found != want) {
		hatLog("oddjob hat: %s%s is not a model the hat was fitted to (lists:%s)", name, m->gex ? " (GoldenEye X)" : "", list);
		return;
	}
	m->origin[0] = m->origin[1] = m->origin[2] = 0;
	/* GoldenEye X's hat hangs on the blade's matrix, not its list's group's */
	m->matrix = m->gex ? gex->gunMatrix : nodeMatrix(m->hatNode, m->origin);
	if (m->matrix < 0) return;
	if (kind == HAT_HELD && !m->gex) {
		for (int k = 0; k < 3; k++) {
			m->fist[k] = s_fist[k];
			m->forearm[k] = s_forearm[k];
			m->handle[k] = s_knife[k];
		}
	}
	m->placed = !m->gex;   /* GoldenEye X's fist is measured at its first draw */
	m->header = header;
	m->built = 0;
	if (kind == HAT_THROWN) s_nthrown = 0;   /* a new level's instances */
	hatLog("oddjob hat: %s%s in header %p: lists (vertices@matrix, * the knife's):%s; hat on matrix %d", name,
	       m->gex ? " (GoldenEye X)" : "", (void *)header, list, m->matrix);
	(void)hatSource();   /* before the first draw, so Bean stands aside from the start */
}

void gevrHatThrown(struct Model *model)
{
	if (!model) return;
	s_thrown[s_nthrown % HAT_THROWN_MAX] = model;
	s_nthrown++;
	hatLog("oddjob hat: thrown knife %d, model %p, header %p", s_nthrown, (void *)model, (void *)model->obj);
}

static int isThrown(struct Model *model)
{
	int n = s_nthrown < HAT_THROWN_MAX ? s_nthrown : HAT_THROWN_MAX;
	for (int i = 0; i < n; i++)
		if (s_thrown[i] == model) return 1;
	return 0;
}

/* GoldenEye X: the hand's palm and forearm, and the blade (the knife
 * matrix's x, the end above the hand as it is first drawn), in the knife's
 * matrix space. The matrices are camera space, rows as GoldenEye's. */
static int gexMeasure(struct hatModel *m, struct Model *model)
{
	const float (*w)[4], (*k)[4];
	float l[9], inv[9], d, palm[3], rel[3], arm[3];
	if (!model->render_pos || model->obj->numMatrices <= m->matrix || model->obj->numMatrices <= GEX_WRIST) return 0;
	w = model->render_pos[GEX_WRIST].pos.m;
	k = model->render_pos[m->matrix].pos.m;
	for (int i = 0; i < 3; i++)
		for (int j = 0; j < 3; j++) l[i * 3 + j] = k[i][j];
	d = l[0] * (l[4] * l[8] - l[5] * l[7]) - l[1] * (l[3] * l[8] - l[5] * l[6]) + l[2] * (l[3] * l[7] - l[4] * l[6]);
	if (!isfinite(d) || fabsf(d) < 1e-12f) return 0;
	inv[0] = (l[4] * l[8] - l[5] * l[7]) / d;
	inv[1] = (l[2] * l[7] - l[1] * l[8]) / d;
	inv[2] = (l[1] * l[5] - l[2] * l[4]) / d;
	inv[3] = (l[5] * l[6] - l[3] * l[8]) / d;
	inv[4] = (l[0] * l[8] - l[2] * l[6]) / d;
	inv[5] = (l[2] * l[3] - l[0] * l[5]) / d;
	inv[6] = (l[3] * l[7] - l[4] * l[6]) / d;
	inv[7] = (l[1] * l[6] - l[0] * l[7]) / d;
	inv[8] = (l[0] * l[4] - l[1] * l[3]) / d;
	/* a row vector p maps to p * L + t: back is (q - t) * inv(L) */
	for (int j = 0; j < 3; j++) {
		palm[j] = GEX_PALM_Z * w[2][j] + w[3][j];
		rel[j] = palm[j] - k[3][j];
		arm[j] = w[2][j];
	}
	for (int j = 0; j < 3; j++) {
		m->fist[j] = rel[0] * inv[j] + rel[1] * inv[3 + j] + rel[2] * inv[6 + j];
		m->forearm[j] = arm[0] * inv[j] + arm[1] * inv[3 + j] + arm[2] * inv[6 + j];
	}
	m->handle[0] = k[0][1] >= 0 ? 1.0f : -1.0f;   /* camera y is up */
	m->handle[1] = m->handle[2] = 0;
	m->placed = 1;
	hatLog("oddjob hat: GoldenEye X fist %.1f %.1f %.1f, forearm %.2f %.2f %.2f, blade %+.0f x",
	             m->fist[0], m->fist[1], m->fist[2], m->forearm[0], m->forearm[1], m->forearm[2], m->handle[0]);
	return 1;
}

static void rotate(float out[3][3], float yaw, float pitch, float roll)
{
	/* in the fist's frame (x forearm, y knife, z across): roll about x, yaw
	 * about y, pitch about z, applied roll, then pitch, then yaw */
	float cy = cosf(yaw), sy = sinf(yaw), cp = cosf(pitch), sp = sinf(pitch), cr = cosf(roll), sr = sinf(roll);
	float ry[3][3] = { { cy, 0, sy }, { 0, 1, 0 }, { -sy, 0, cy } };
	float rp[3][3] = { { cp, -sp, 0 }, { sp, cp, 0 }, { 0, 0, 1 } };
	float rr[3][3] = { { 1, 0, 0 }, { 0, cr, -sr }, { 0, sr, cr } };
	float t[3][3];
	for (int i = 0; i < 3; i++)
		for (int j = 0; j < 3; j++) {
			t[i][j] = 0;
			for (int k = 0; k < 3; k++) t[i][j] += rp[i][k] * rr[k][j];
		}
	for (int i = 0; i < 3; i++)
		for (int j = 0; j < 3; j++) {
			out[i][j] = 0;
			for (int k = 0; k < 3; k++) out[i][j] += ry[i][k] * t[k][j];
		}
}

static void frame(float rows[3][3], const float along[3], const float up[3])
{
	float d = 0, len = 0;
	for (int k = 0; k < 3; k++) len += along[k] * along[k];
	len = sqrtf(len);
	for (int k = 0; k < 3; k++) rows[0][k] = along[k] / len;
	for (int k = 0; k < 3; k++) d += up[k] * rows[0][k];
	len = 0;
	for (int k = 0; k < 3; k++) {
		rows[1][k] = up[k] - d * rows[0][k];
		len += rows[1][k] * rows[1][k];
	}
	len = sqrtf(len);
	for (int k = 0; k < 3; k++) rows[1][k] /= len;
	rows[2][0] = rows[0][1] * rows[1][2] - rows[0][2] * rows[1][1];
	rows[2][1] = rows[0][2] * rows[1][0] - rows[0][0] * rows[1][2];
	rows[2][2] = rows[0][0] * rows[1][1] - rows[0][1] * rows[1][0];
}

static s16 clampS16(float v)
{
	return v > 32767.0f ? 32767 : v < -32768.0f ? -32768 : (s16)lrintf(v);
}

/* the hat's corners in the hat node's matrix space: the pack's triangles'
 * corners, or Oddjob's own vertices */
static void place(struct hatModel *m, Vtx *vtx)
{
	const int kind = m->kind, own = m->src == SRC_OWN;
	const struct hatMesh *hm = m->src == SRC_BEAN ? &s_bean : &s_hat;
	const float rad = (float)M_PI / 180.0f;
	const float *tune = kind != HAT_HELD ? s_tune.prop : m->gex ? s_tune.gex : s_tune.held;
	const float radius = own ? s_own.radius : hm->radius;
	const int count = own ? s_own.nverts : hm->ntri * 3;
	float ge[3][3], nf[3][3], turn[3][3], grip[3];
	/* brim radii in the hat node's matrix units. GoldenEye X's knife matrix
	 * measured 0.0170 view units a unit in the hand on the Dam: 133, about
	 * 11 cm, matched the cartridge hat in the headset. In model units the hat
	 * also fits GE-X's weapon panel, drawn at about 1 view unit a unit. */
	const float scale = tune[0] / radius;
	for (int k = 0; k < 3; k++) grip[k] = own ? s_ownFist[k] * radius : hm->fist[k];
	if (kind == HAT_HELD) {
		frame(ge, m->forearm, m->handle);
		frame(nf, own ? s_ownForearm : hm->forearm, own ? s_ownUp : hm->up);
		rotate(turn, tune[4] * rad, tune[5] * rad, tune[6] * rad);
	} else {
		rotate(turn, 0, 0, tune[4] * rad);
	}
	for (int i = 0; i < count; i++) {
		const float *c = own ? s_own.pos[i] : hm->corners[i].p;
		/* the crown's height: hat-local y, the fist's too */
		const float h = s_tune.height * (own ? 1.0f : hm->stretch);
		const float p[3] = { c[0], c[1] * h, c[2] };
		const float fist[3] = { grip[0], grip[1] * h, grip[2] };
		float q[3], r[3], out[3];
		if (kind == HAT_HELD) {
			/* Oddjob's fist frame -> turn -> the knife hand's fist frame */
			for (int a = 0; a < 3; a++) {
				q[a] = 0;
				for (int k = 0; k < 3; k++) q[a] += nf[a][k] * (p[k] - fist[k]) * scale;
			}
			for (int a = 0; a < 3; a++) r[a] = turn[a][0] * q[0] + turn[a][1] * q[1] + turn[a][2] * q[2];
			for (int k = 0; k < 3; k++)
				out[k] = m->fist[k] + tune[1 + k] + ge[0][k] * r[0] + ge[1][k] * r[1] + ge[2][k] * r[2];
		} else {
			for (int k = 0; k < 3; k++) q[k] = p[k] * scale;
			for (int k = 0; k < 3; k++)
				out[k] = m->origin[k] + tune[1 + k] + turn[k][0] * q[0] + turn[k][1] * q[1] + turn[k][2] * q[2];
		}
		for (int k = 0; k < 3; k++) vtx[i].v.ob[k] = clampS16(out[k]);
	}
}

static int texMask(int n)
{
	int m = 0;
	while ((1 << m) < n) m++;
	return m;
}

/* Oddjob's own: his list's commands, its vertices placed in the knife's */
static void buildOwn(struct hatModel *m)
{
	Gfx *g;
	if (!m->vtx) {
		m->vtx = calloc((size_t)s_own.nverts, sizeof(Vtx));
		m->gdl = calloc((size_t)s_own.ncmds + 8, sizeof(Gfx));
		if (!m->vtx || !m->gdl) return;
		memcpy(m->vtx, s_own.verts, (size_t)s_own.nverts * sizeof(Vtx));
	}
	place(m, m->vtx);
	g = m->gdl;
	gSPMatrix(g++, (void *)(uintptr_t)(0x03000000u + m->matrix * sizeof(Mtx)), G_MTX_MODELVIEW | G_MTX_LOAD | G_MTX_NOPUSH);
	gDPPipeSync(g++);
	gSPClearGeometryMode(g++, G_TEXTURE_GEN | G_TEXTURE_GEN_LINEAR | G_LIGHTING | G_CULL_BOTH);
	gSPSetGeometryMode(g++, G_SHADE | G_SHADING_SMOOTH);
	for (int i = 0; i < s_own.ncmds; i++) {
		*g = s_own.cmds[i];
		if ((u8)(g->words.w0 >> 24) == (u8)G_VTX) g->words.w1 = osVirtualToPhysical(&m->vtx[s_own.cmds[i].words.w1]);
		g++;
	}
	gSPEndDisplayList(g++);
	m->built = 1;
}

static void build(struct hatModel *m)
{
	const struct hatMesh *hm = m->src == SRC_BEAN ? &s_bean : &s_hat;
	const int nv = hm->ntri * 3;
	Gfx *g;
	if (m->src == SRC_OWN) {
		buildOwn(m);
		return;
	}
	if (!m->vtx) {
		m->vtx = calloc((size_t)nv, sizeof(Vtx));
		/* per picture ~14 commands; a triangle at most two (a batch split by another picture's) */
		m->gdl = calloc((size_t)(hm->ntex * 16 + hm->ntri * 2 + 16), sizeof(Gfx));
		if (!m->vtx || !m->gdl) return;
	}
	place(m, m->vtx);
	g = m->gdl;
	gSPMatrix(g++, (void *)(uintptr_t)(0x03000000u + m->matrix * sizeof(Mtx)), G_MTX_MODELVIEW | G_MTX_LOAD | G_MTX_NOPUSH);
	gDPPipeSync(g++);
	gDPSetTexturePersp(g++, G_TP_PERSP);
	gDPSetTextureLUT(g++, G_TT_NONE);
	gSPClearGeometryMode(g++, G_TEXTURE_GEN | G_TEXTURE_GEN_LINEAR | G_LIGHTING | G_CULL_BOTH);
	gSPSetGeometryMode(g++, G_SHADE | G_SHADING_SMOOTH);
	for (int t = 0; t < hm->ntex; t++) {
		const int w = hm->w[t], h = hm->h[t], ms = texMask(w), mt = texMask(h);
		int batch[5], nb = 0;
		gSPTexture(g++, 0xffff, 0xffff, 0, G_TX_RENDERTILE, G_ON);
		gDPLoadTextureBlock(g++, hm->standin[t], G_IM_FMT_RGBA, G_IM_SIZ_16b, 16, 16, 0,
		                    G_TX_WRAP, G_TX_WRAP, 4, 4, G_TX_NOLOD, G_TX_NOLOD);
		for (int tile = G_TX_RENDERTILE; tile <= G_TX_RENDERTILE + 1; tile++) {
			gDPSetTile(g++, G_IM_FMT_RGBA, G_IM_SIZ_16b, ((w * 2) + 7) >> 3, 0, tile, 0,
			           G_TX_WRAP, mt, G_TX_NOLOD, G_TX_WRAP, ms, G_TX_NOLOD);
			gDPSetTileSize(g++, tile, 0, 0, (w - 1) << G_TEXTURE_IMAGE_FRAC, (h - 1) << G_TEXTURE_IMAGE_FRAC);
		}
		for (int tri = 0; tri <= hm->ntri; tri++) {
			/* five triangles a load when they are consecutive in the vertex
			 * array; a run broken by another picture's goes one by one */
			int flush = tri == hm->ntri;
			if (!flush) {
				const struct hatCorner *c = &hm->corners[tri * 3];
				/* rebase the whole triangle together, as Bean's lists do */
				const float bs = floorf(c[0].st[0]), bt = floorf(c[0].st[1]);
				if (c->tex != t) continue;
				for (int k = 0; k < 3; k++) {
					Vtx *v = &m->vtx[tri * 3 + k];
					v->v.flag = 0;
					v->v.tc[0] = clampS16((c[k].st[0] - bs) * w * 32.0f);
					v->v.tc[1] = clampS16((c[k].st[1] - bt) * h * 32.0f);
					memcpy(v->v.cn, c[k].rgba, 4);
				}
				if (nb && batch[nb - 1] != tri - 1) flush = 2;
			}
			if (flush && nb) {
				for (int b = 0; b < nb;) {
					int run = 1;
					while (b + run < nb && batch[b + run] == batch[b] + run) run++;
					gSPVertex(g++, osVirtualToPhysical(&m->vtx[batch[b] * 3]), run * 3, 0);
					for (int r = 0; r < run; r++) gSP1Triangle(g++, r * 3, r * 3 + 1, r * 3 + 2, 0);
					b += run;
				}
				nb = 0;
			}
			if (tri < hm->ntri && hm->corners[tri * 3].tex == t) {
				batch[nb++] = tri;
				if (nb == 5) {
					gSPVertex(g++, osVirtualToPhysical(&m->vtx[batch[0] * 3]), 15, 0);
					for (int r = 0; r < 5; r++) gSP1Triangle(g++, r * 3, r * 3 + 1, r * 3 + 2, 0);
					nb = 0;
				}
			}
		}
	}
	gSPEndDisplayList(g++);
	m->built = 1;
}

static void tuneCheck(void)
{
	long long stamp;
	FILE *f;
	char line[160];
	{
		static u64 nextLook;   /* once a second by the clock: it is asked per draw */
		const u64 now = sysGetMicroseconds();
		if (now < nextLook) return;
		nextLook = now + 1000000;
	}
	stamp = gevrControlStamp(HAT_TUNE);
	if (stamp == s_tune.stamp) return;
	s_tune.stamp = stamp;
	f = stamp ? fopen(HAT_TUNE, "r") : NULL;
	while (f && fgets(line, sizeof(line), f)) {
		float *h = s_tune.held, *x = s_tune.gex, *p = s_tune.prop;
		if (sscanf(line, "held %f %f %f %f %f %f %f", &h[0], &h[1], &h[2], &h[3], &h[4], &h[5], &h[6]) >= 1) continue;
		if (sscanf(line, "gex %f %f %f %f %f %f %f", &x[0], &x[1], &x[2], &x[3], &x[4], &x[5], &x[6]) >= 1) continue;
		if (sscanf(line, "height %f", &s_tune.height) == 1) continue;
		if (sscanf(line, "flat %f", &s_tune.spread) == 1) continue;
		sscanf(line, "prop %f %f %f %f %f", &p[0], &p[1], &p[2], &p[3], &p[4]);
	}
	if (f) fclose(f);
	hatLog("oddjob hat: flat %.1f height %.2f held %.1f %.1f %.1f %.1f %.1f %.1f %.1f gex %.1f %.1f %.1f %.1f %.1f %.1f %.1f"
	             " prop %.1f %.1f %.1f %.1f %.1f",
	             s_tune.spread, s_tune.height, s_tune.held[0], s_tune.held[1], s_tune.held[2], s_tune.held[3], s_tune.held[4], s_tune.held[5], s_tune.held[6],
	             s_tune.gex[0], s_tune.gex[1], s_tune.gex[2], s_tune.gex[3], s_tune.gex[4], s_tune.gex[5], s_tune.gex[6],
	             s_tune.prop[0], s_tune.prop[1], s_tune.prop[2], s_tune.prop[3], s_tune.prop[4]);
	for (int r = 0; r < HAT_MAX_REGS; r++)
		if (s_models[r].built) place(&s_models[r], s_models[r].vtx);
}

static struct hatModel *ownerOf(struct Model *model)
{
	/* asked for every list drawn: nothing to look for without a hat wanted */
	if (!model || !model->obj || (!VrOddjobHat && !netOddjobHatsActive())) return NULL;
	for (int r = 0; r < HAT_MAX_REGS; r++)
		if (s_models[r].header && s_models[r].header == model->obj)
			return s_models[r].kind == HAT_THROWN && !isThrown(model) ? NULL : &s_models[r];
	return NULL;
}

int gevrHatNodeGdl(struct ModelNode *node, struct Model *model, void **gdl)
{
	struct hatModel *m = ownerOf(model);
	int i;
	if (!m) return 0;
	for (i = 0; i < m->nnodes && m->nodes[i] != node; i++) {}
	/* the hand's lists are whoever draws them: the cartridge, Bean's glove */
	if (i == m->nnodes || !m->knife[i]) return 0;
	{
		const int src = hatSource();
		if (src == SRC_NONE) return 0;
		if (m->src != src) {   /* another hat's sizes: made again */
			free(m->vtx);
			free(m->gdl);
			m->vtx = NULL;
			m->gdl = NULL;
			m->built = 0;
			m->src = src;
		}
	}
	tuneCheck();
	if (!m->placed && !(m->gex && gexMeasure(m, model))) return 0;
	if (!m->built) build(m);
	if (!m->built) return 0;
	m->used = ++s_clock;
	if (!m->drawn) {
		float view = 0;
		m->drawn = 1;
		if (model->render_pos && model->obj->numMatrices > m->matrix) {
			const float (*r)[4] = model->render_pos[m->matrix].pos.m;
			view = sqrtf(r[0][0] * r[0][0] + r[0][1] * r[0][1] + r[0][2] * r[0][2]);
		}
		hatLog("oddjob hat: drawn for model %p (header %p, kind %d%s), %s hat, %.4f view units a unit, %.3f a cm",
		       (void *)model, (void *)model->obj, m->kind, m->gex ? ", GoldenEye X" : "",
		       m->src == SRC_OWN ? "the cartridge Oddjob's" : m->src == SRC_BEAN ? "Bean's Oddjob's" : "the pack's",
		       view, D_800364CC);
	}
	*gdl = node == m->hatNode ? (void *)m->gdl : NULL;
	return 1;
}

int gevrHatOwnsNode(const void *node)
{
	if (!node || !hatReady()) return 0;
	/* not the thrown kind: a hunting knife shares its lists and keeps Bean's */
	for (int r = 0; r < HAT_MAX_REGS; r++) {
		const struct hatModel *m = &s_models[r];
		if (m->kind == HAT_THROWN || !m->header) continue;
		for (int i = 0; i < m->nnodes; i++)
			if (m->nodes[i] == node && m->knife[i]) return 1;
	}
	return 0;
}

int gevrHatTexture(const void *addr, const u8 **rgba, int *w, int *h)
{
	if ((const u8 *)addr < (const u8 *)s_standin || (const u8 *)addr >= (const u8 *)(s_standin + 2))
		return 0;
	for (int k = 0; k < 2; k++) {
		const struct hatMesh *hm = k ? &s_bean : &s_hat;
		for (int t = 0; hm->ok && t < hm->ntex; t++)
			if (addr == hm->standin[t]) {
				*rgba = hm->rgba[t];
				*w = hm->w[t];
				*h = hm->h[t];
				return 1;
			}
	}
	return 0;
}
