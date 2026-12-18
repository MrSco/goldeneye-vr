/*
 * Issue #440: the watch bezel's pack picture, mapped flat. See gevr_bezel.h.
 */

#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <ultra64.h>
#include <PR/gbi.h>
#include <bondtypes.h>
#include "platform.h"
#include "system.h"
#include "gevr_bezel.h"

#define BEZEL_SLOTS  24    /* rings kept: the watch arm, the gadget watches, the laser and trigger */
#define BEZEL_MAX    192   /* vertices of one ring (the cartridge's have 121 and 56) */
#define TWELVE_MAX   64    /* the hour markers' triangles */
#define LIST_DEPTH   4
#define LIST_LENGTH  4096
#define BORDER       (1.0f / 128.0f)   /* kept in from the picture's edge: filtering stays inside it */
#define BEZEL_PI     3.14159265f

struct bezelRing {
	Vertex *block;     /* the model's vertex block; NULL: a free slot */
	u32 age;
	s16 n;
	s8 shown;          /* the UVs the vertices hold: 0 the cartridge's, 1 the flat ones */
	u16 idx[BEZEL_MAX];
	s16 xyz[BEZEL_MAX][3];
	s16 st[2][BEZEL_MAX][2];
};

static struct bezelRing s_rings[BEZEL_SLOTS];
static u32 s_age;
static s32 s_want = -1;

/* ------------------------------------------------- what a node's lists draw */

#define F_RING  1   /* a corner of a bezel triangle */
#define F_OTHER 2   /* a corner of anything else */

struct bezelScan {
	u8 *file;
	Vertex *verts;
	s32 nv;
	u8 *flags;
	uintptr_t *mtx;    /* the matrix command each vertex was loaded under */
	s32 cache[16];
	uintptr_t curMtx;
	u32 tex;
	s32 twelve[TWELVE_MAX][3];
	s32 numTwelve;
};

/* A converted list's address: tagged segment 5 is the file, 4 the node's vertices */
static u8 *bezelAddr(const struct bezelScan *s, uintptr_t w1)
{
	if ((w1 & 1) == 0 || (w1 >> 28) != 0) {
		return NULL;
	}
	switch ((w1 >> 24) & 0xf) {
	case 5: return s->file + (w1 & 0x00fffffe);
	case 4: return (u8 *)s->verts + (w1 & 0x00fffffe);
	default: return NULL;
	}
}

static void bezelTri(struct bezelScan *s, s32 a, s32 b, s32 c)
{
	const s32 v[3] = { s->cache[a & 15], s->cache[b & 15], s->cache[c & 15] };
	s32 k;

	if (v[0] < 0 || v[1] < 0 || v[2] < 0) {
		return;
	}
	for (k = 0; k < 3; k++) {
		s->flags[v[k]] |= s->tex == GEVR_BEZEL_TEXTURE ? F_RING : F_OTHER;
	}
	if (s->tex == GEVR_BEZEL_TWELVE && s->numTwelve < TWELVE_MAX) {
		memcpy(s->twelve[s->numTwelve++], v, sizeof(v));
	}
}

static void bezelRun(struct bezelScan *s, const Gfx *g, s32 depth)
{
	s32 k, i;

	for (k = 0; k < LIST_LENGTH; k++, g++) {
		const u32 w0 = (u32)g->words.w0;
		const uintptr_t w1 = (uintptr_t)g->words.w1;

		switch ((u8)(w0 >> 24)) {
		case 0xb8:   /* G_ENDDL */
			return;
		case 0x01:   /* G_MTX */
			s->curMtx = w1;
			break;
		case 0xc0:   /* the model's texture marker (texLoadFromGdl expands it later) */
			s->tex = (u32)(w1 & 0xfff);
			break;
		case 0x04: { /* G_VTX */
			const s32 n = (s32)((w0 & 0xffff) / 16), v0 = (s32)((w0 >> 16) & 0xf);
			const u8 *a = bezelAddr(s, w1);
			for (i = 0; i < n; i++) {
				s32 at = -1;
				if (a != NULL) {
					const ptrdiff_t ofs = a + 16 * i - (const u8 *)s->verts;
					if (ofs >= 0 && ofs % 16 == 0 && ofs / 16 < s->nv) {
						at = (s32)(ofs / 16);
						s->mtx[at] = s->curMtx;
					}
				}
				s->cache[(v0 + i) & 15] = at;
			}
			break;
		}
		case 0xbf:   /* G_TRI1 */
			bezelTri(s, (s32)((w1 >> 16) & 0xff) / 10, (s32)((w1 >> 8) & 0xff) / 10, (s32)(w1 & 0xff) / 10);
			break;
		case 0xb1:   /* Rare's G_TRI4 */
			for (i = 0; i < 4; i++) {
				const s32 x = (s32)((w1 >> (8 * i)) & 0xf), y = (s32)((w1 >> (8 * i + 4)) & 0xf);
				const s32 z = (s32)((w0 >> (4 * i)) & 0xf);
				if (x || y || z) {
					bezelTri(s, x, y, z);
				}
			}
			break;
		case 0x06: { /* G_DL: a call or a branch */
			const u8 *a = ((w1 >> 24) & 0xf) == 5 ? bezelAddr(s, w1) : NULL;
			if (a != NULL && depth < LIST_DEPTH) {
				bezelRun(s, (const Gfx *)a, depth + 1);
			}
			if ((w0 >> 16) & 1) {
				return;
			}
			break;
		}
		default:
			break;
		}
	}
}

/* ------------------------------------------------------------- the frame */

static f32 dot3(const f32 *a, const f32 *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

static void cross3(const f32 *a, const f32 *b, f32 *out)
{
	const f32 x = a[1] * b[2] - a[2] * b[1], y = a[2] * b[0] - a[0] * b[2], z = a[0] * b[1] - a[1] * b[0];
	out[0] = x; out[1] = y; out[2] = z;
}

static s32 unit3(f32 *v)
{
	const f32 l = sqrtf(dot3(v, v));
	if (!(l > 1e-6f)) {
		return FALSE;
	}
	v[0] /= l; v[1] /= l; v[2] /= l;
	return TRUE;
}

static void pos3(const Vertex *v, f32 *out)
{
	out[0] = v->coord.x; out[1] = v->coord.y; out[2] = v->coord.z;
}

/* The ring's plane: the least-spread direction of its vertices (power iteration
 * on trace - covariance, whose largest eigenvalue is covariance's smallest). */
static s32 bezelNormal(const f32 (*p)[3], s32 n, const f32 *c, f32 *normal)
{
	f32 cov[3][3] = {{0}}, m[3][3], x[3], best = -1;
	s32 i, j, k;

	for (i = 0; i < n; i++) {
		for (j = 0; j < 3; j++) {
			for (k = 0; k < 3; k++) {
				cov[j][k] += (p[i][j] - c[j]) * (p[i][k] - c[k]) / (f32)n;
			}
		}
	}
	for (j = 0; j < 3; j++) {
		for (k = 0; k < 3; k++) {
			m[j][k] = (j == k ? cov[0][0] + cov[1][1] + cov[2][2] : 0) - cov[j][k];
		}
	}
	/* start from m's longest column: it has a part along the wanted direction */
	for (k = 0; k < 3; k++) {
		const f32 len = m[0][k] * m[0][k] + m[1][k] * m[1][k] + m[2][k] * m[2][k];
		if (len > best) {
			best = len;
			x[0] = m[0][k]; x[1] = m[1][k]; x[2] = m[2][k];
		}
	}
	if (!unit3(x)) {
		return FALSE;
	}
	for (i = 0; i < 200; i++) {
		f32 y[3];
		for (j = 0; j < 3; j++) {
			y[j] = dot3(m[j], x);
		}
		if (!unit3(y)) {
			return FALSE;
		}
		memcpy(x, y, sizeof(x));
	}
	memcpy(normal, x, sizeof(x));
	return TRUE;
}

/* The circle through the ring's vertices in its plane (Kasa's least squares):
 * x^2 + y^2 + D x + E y + F = 0, centre (-D/2, -E/2). */
static s32 bezelCircle(const f32 (*q)[2], s32 n, f32 *cx, f32 *cy)
{
	f64 a[3][4] = {{0}};
	s32 i, j, k, r;

	for (i = 0; i < n; i++) {
		const f64 row[3] = { q[i][0], q[i][1], 1 }, z = -((f64)q[i][0] * q[i][0] + (f64)q[i][1] * q[i][1]);
		for (j = 0; j < 3; j++) {
			for (k = 0; k < 3; k++) {
				a[j][k] += row[j] * row[k];
			}
			a[j][3] += row[j] * z;
		}
	}
	for (j = 0; j < 3; j++) {
		s32 pivot = j;
		for (r = j + 1; r < 3; r++) {
			if (fabs(a[r][j]) > fabs(a[pivot][j])) {
				pivot = r;
			}
		}
		if (fabs(a[pivot][j]) < 1e-9) {
			return FALSE;
		}
		for (k = 0; k < 4; k++) {
			const f64 t = a[j][k]; a[j][k] = a[pivot][k]; a[pivot][k] = t;
		}
		for (r = 0; r < 3; r++) {
			if (r != j) {
				const f64 f = a[r][j] / a[j][j];
				for (k = 0; k < 4; k++) {
					a[r][k] -= f * a[j][k];
				}
			}
		}
	}
	*cx = (f32)(-0.5 * a[0][3] / a[0][0]);
	*cy = (f32)(-0.5 * a[1][3] / a[1][1]);
	return TRUE;
}

/* How far from the picture's centre it can reach along (du, dv) and stay inside */
static f32 bezelReach(f32 du, f32 dv)
{
	f32 t = 1e9f;

	if (du > 0) t = fminf(t, (1 - BORDER - GEVR_BEZEL_ART_U) / du);
	if (du < 0) t = fminf(t, (GEVR_BEZEL_ART_U - BORDER) / -du);
	if (dv > 0) t = fminf(t, (1 - BORDER - GEVR_BEZEL_ART_V) / dv);
	if (dv < 0) t = fminf(t, (GEVR_BEZEL_ART_V - BORDER) / -dv);
	return t;
}

static void bezelKeep(Vertex *block, const u16 *idx, s32 n, const s16 (*flat)[2]);

static s32 bezelRoot(s32 *comp, s32 i)
{
	while (comp[i] != i) {
		i = comp[i];
	}
	return i;
}

static void bezelAnalyse(struct bezelScan *s, const char *name)
{
	static f32 p[BEZEL_MAX][3], q[BEZEL_MAX][2];
	static s16 flat[BEZEL_MAX][2];
	static u16 idx[BEZEL_MAX];
	f32 c[3] = {0}, normal[3], a[3], b[3], centre[3], up[3], right[3], cx, cy, rmin = 1e9f, rmax = 0, middle;
	f32 behind = 0, mark[TWELVE_MAX * 3][3], ang[TWELVE_MAX * 3], gap = 1e9f, next = 1e9f;
	s32 comp[TWELVE_MAX * 3], n = 0, others = 0, corners, comps = 0, i, j, k, pi = -1, pj = -1;
	uintptr_t mtx = 0;

	for (i = 0; i < s->nv; i++) {
		if (!(s->flags[i] & F_RING)) {
			continue;
		}
		if (s->flags[i] & F_OTHER) {
			sysLogPrintf(LOG_WARNING, "bezel %s: a ring vertex is shared with another texture; left as it is", name);
			return;
		}
		if (n == BEZEL_MAX) {
			sysLogPrintf(LOG_WARNING, "bezel %s: more than %d ring vertices; left as it is", name, BEZEL_MAX);
			return;
		}
		if (n > 0 && s->mtx[i] != mtx) {
			sysLogPrintf(LOG_WARNING, "bezel %s: the ring spans two matrices; left as it is", name);
			return;
		}
		mtx = s->mtx[i];
		idx[n] = (u16)i;
		pos3(&s->verts[i], p[n]);
		for (k = 0; k < 3; k++) {
			c[k] += p[n][k];
		}
		n++;
	}
	if (n < 12) {
		return;   /* no bezel here */
	}
	for (k = 0; k < 3; k++) {
		c[k] /= (f32)n;
	}
	if (!bezelNormal((const f32 (*)[3])p, n, c, normal)) {
		sysLogPrintf(LOG_WARNING, "bezel %s: the ring has no plane; left as it is", name);
		return;
	}

	/* the face is seen from the side away from the rest of the watch (case, strap, arm) */
	for (i = 0; i < s->nv; i++) {
		if ((s->flags[i] & (F_RING | F_OTHER)) == F_OTHER && s->mtx[i] == mtx) {
			f32 v[3];
			pos3(&s->verts[i], v);
			for (k = 0; k < 3; k++) {
				v[k] -= c[k];
			}
			behind += dot3(v, normal);
			others++;
		}
	}
	if (others == 0 || behind == 0) {
		sysLogPrintf(LOG_WARNING, "bezel %s: nothing behind the ring to tell its face; left as it is", name);
		return;
	}
	if (behind > 0) {
		normal[0] = -normal[0]; normal[1] = -normal[1]; normal[2] = -normal[2];
	}

	/* the ring's centre and radii in its plane */
	a[0] = fabsf(normal[0]) < 0.9f ? 1.0f : 0.0f;
	a[1] = 1.0f - a[0];
	a[2] = 0;
	cross3(normal, a, a);
	unit3(a);
	cross3(normal, a, b);
	for (i = 0; i < n; i++) {
		f32 v[3] = { p[i][0] - c[0], p[i][1] - c[1], p[i][2] - c[2] };
		q[i][0] = dot3(v, a);
		q[i][1] = dot3(v, b);
	}
	if (!bezelCircle((const f32 (*)[2])q, n, &cx, &cy)) {
		sysLogPrintf(LOG_WARNING, "bezel %s: the ring is not round; left as it is", name);
		return;
	}
	for (k = 0; k < 3; k++) {
		centre[k] = c[k] + cx * a[k] + cy * b[k];
	}
	for (i = 0; i < n; i++) {
		const f32 r = hypotf(q[i][0] - cx, q[i][1] - cy);
		rmin = fminf(rmin, r);
		rmax = fmaxf(rmax, r);
	}
	middle = 0.5f * (rmin + rmax);
	if (!(rmax - rmin > 0.05f * rmax) || !(rmin > 0.25f * rmax)) {
		sysLogPrintf(LOG_WARNING, "bezel %s: the ring is no band (radius %.1f-%.1f); left as it is", name, rmin, rmax);
		return;
	}

	/* 12 o'clock: the dial's hour markers, one each at 3, 6 and 9 and two side by
	 * side at 12; the closest two of them, by angle, are the pair */
	corners = 0;
	for (i = 0; i < s->numTwelve; i++) {
		const s32 *t = s->twelve[i];
		if (s->mtx[t[0]] != mtx || s->mtx[t[1]] != mtx || s->mtx[t[2]] != mtx) {
			continue;
		}
		/* one marker: the corners of one triangle, and of any at the same spots */
		for (k = 0; k < 3; k++, corners++) {
			pos3(&s->verts[t[k]], mark[corners]);
			comp[corners] = k == 0 ? corners : bezelRoot(comp, corners - k);
			for (j = 0; j < corners - k; j++) {
				if (memcmp(mark[j], mark[corners], sizeof(mark[j])) == 0) {
					comp[bezelRoot(comp, j)] = bezelRoot(comp, corners);
				}
			}
		}
	}
	for (i = 0; i < corners; i++) {
		comp[i] = bezelRoot(comp, i);
	}
	for (i = 0; i < corners; i++) {
		if (comp[i] == i) {
			f32 m[3] = {0};
			s32 count = 0;
			for (j = 0; j < corners; j++) {
				if (comp[j] == i) {
					for (k = 0; k < 3; k++) {
						m[k] += mark[j][k];
					}
					count++;
				}
			}
			for (k = 0; k < 3; k++) {
				m[k] = m[k] / (f32)count - centre[k];
			}
			ang[comps++] = atan2f(dot3(m, b), dot3(m, a));
		}
	}
	for (i = 0; i < comps; i++) {
		for (j = i + 1; j < comps; j++) {
			f32 d = fabsf(ang[i] - ang[j]);
			if (d > BEZEL_PI) {
				d = 2 * BEZEL_PI - d;
			}
			if (d < gap) {
				next = gap;
				gap = d;
				pi = i;
				pj = j;
			} else if (d < next) {
				next = d;
			}
		}
	}
	if (pi < 0 || !(gap < 0.5f * next)) {
		sysLogPrintf(LOG_WARNING, "bezel %s: no doubled marker at 12 (%d markers); left as it is", name, comps);
		return;
	}
	for (k = 0; k < 3; k++) {
		up[k] = (cosf(ang[pi]) + cosf(ang[pj])) * a[k] + (sinf(ang[pi]) + sinf(ang[pj])) * b[k];
	}
	unit3(up);
	cross3(up, normal, right);   /* seen from the front, 3 o'clock */

	/*
	 * Each vertex where the picture has it: the angle round the face is kept,
	 * the ring's middle radius goes to the picture's dot circle. Where the
	 * picture's edge is nearer than the band's outer radius needs (left,
	 * right, top and bottom), that direction is scaled down to fit, so nothing
	 * samples past the picture into its clamped border.
	 */
	for (i = 0; i < n; i++) {
		f32 v[3] = { p[i][0] - centre[0], p[i][1] - centre[1], p[i][2] - centre[2] };
		const f32 x = dot3(v, right), y = dot3(v, up), r = hypotf(x, y);
		f32 u = GEVR_BEZEL_ART_U, w = GEVR_BEZEL_ART_V;
		if (r > 1e-3f) {
			const f32 du = x / r, dv = -y / r;
			const f32 scale = fminf(GEVR_BEZEL_ART_R / middle, bezelReach(du, dv) / rmax);
			u += scale * r * du;
			w += scale * r * dv;
		}
		flat[i][0] = (s16)lrintf(u * GEVR_BEZEL_TEX_W * 32);
		flat[i][1] = (s16)lrintf(w * GEVR_BEZEL_TEX_H * 32);
	}
	bezelKeep(s->verts, idx, n, (const s16 (*)[2])flat);
	sysLogPrintf(LOG_NOTE, "bezel %s: %d ring vertices, radius %.1f-%.1f, face (%.2f %.2f %.2f), 12 o'clock (%.2f %.2f %.2f)",
			name, n, rmin, rmax, normal[0], normal[1], normal[2], up[0], up[1], up[2]);
}

/* ---------------------------------------------------------------- rings */

static void bezelKeep(Vertex *block, const u16 *idx, s32 n, const s16 (*flat)[2])
{
	struct bezelRing *r = NULL;
	s32 i;

	for (i = 0; i < BEZEL_SLOTS && r == NULL; i++) {
		if (s_rings[i].block == block) {
			r = &s_rings[i];
		}
	}
	for (i = 0; i < BEZEL_SLOTS && r == NULL; i++) {
		if (s_rings[i].block == NULL) {
			r = &s_rings[i];
		}
	}
	if (r == NULL) {
		r = &s_rings[0];
		for (i = 1; i < BEZEL_SLOTS; i++) {
			if (s_rings[i].age < r->age) {
				r = &s_rings[i];
			}
		}
	}
	r->block = block;
	r->age = ++s_age;
	r->n = (s16)n;
	r->shown = 0;
	for (i = 0; i < n; i++) {
		const Vertex *v = &block[idx[i]];
		r->idx[i] = idx[i];
		r->xyz[i][0] = v->coord.x;
		r->xyz[i][1] = v->coord.y;
		r->xyz[i][2] = v->coord.z;
		r->st[0][i][0] = v->s;
		r->st[0][i][1] = v->t;
		r->st[1][i][0] = flat[i][0];
		r->st[1][i][1] = flat[i][1];
	}
}

void gevrBezelNoteNode(u8 *file, Gfx *primary, Gfx *secondary, Vertex *vertices, s32 numVertices, const char *name)
{
	struct bezelScan s;
	s32 i;

	if (file == NULL || vertices == NULL || numVertices <= 0) {
		return;
	}
	memset(&s, 0, sizeof(s));
	s.file = file;
	s.verts = vertices;
	s.nv = numVertices;
	s.flags = calloc((size_t)numVertices, 1);
	s.mtx = calloc((size_t)numVertices, sizeof(uintptr_t));
	if (s.flags == NULL || s.mtx == NULL) {
		free(s.flags);
		free(s.mtx);
		return;
	}
	for (i = 0; i < 16; i++) {
		s.cache[i] = -1;
	}
	if (primary != NULL) {
		bezelRun(&s, primary, 0);
	}
	if (secondary != NULL) {
		bezelRun(&s, secondary, 0);
	}
	for (i = 0; i < numVertices; i++) {
		if (s.flags[i] & F_RING) {
			bezelAnalyse(&s, name ? name : "?");
			break;
		}
	}
	free(s.flags);
	free(s.mtx);
}

/* A ring still holds what was written to it: its file may have gone since */
static s32 bezelIntact(const struct bezelRing *r)
{
	s32 i;

	for (i = 0; i < r->n; i++) {
		const Vertex *v = &r->block[r->idx[i]];
		if (v->coord.x != r->xyz[i][0] || v->coord.y != r->xyz[i][1] || v->coord.z != r->xyz[i][2]
				|| v->s != r->st[(s32)r->shown][i][0] || v->t != r->st[(s32)r->shown][i][1]) {
			return FALSE;
		}
	}
	return TRUE;
}

void gevrBezelShowPack(s32 packPicture)
{
	const s32 want = packPicture != 0;
	s32 i, k, changed = 0;

	for (i = 0; i < BEZEL_SLOTS; i++) {
		struct bezelRing *r = &s_rings[i];
		if (r->block == NULL || r->shown == want) {
			continue;
		}
		if (!bezelIntact(r)) {
			r->block = NULL;   /* another file's bytes now */
			continue;
		}
		for (k = 0; k < r->n; k++) {
			Vertex *v = &r->block[r->idx[k]];
			v->s = r->st[want][k][0];
			v->t = r->st[want][k][1];
		}
		r->shown = (s8)want;
		changed++;
	}
	if (changed || want != s_want) {
		sysLogPrintf(LOG_NOTE, "bezel: %s (%d ring(s) changed)",
				want ? "the pack's picture, mapped flat" : "the cartridge's mapping", changed);
	}
	s_want = want;
}

s32 gevrBezelCount(s32 *mappedFlat)
{
	s32 i, count = 0, flat = 0;

	for (i = 0; i < BEZEL_SLOTS; i++) {
		if (s_rings[i].block != NULL) {
			count++;
			flat += s_rings[i].shown == 1;
		}
	}
	if (mappedFlat != NULL) {
		*mappedFlat = flat;
	}
	return count;
}
