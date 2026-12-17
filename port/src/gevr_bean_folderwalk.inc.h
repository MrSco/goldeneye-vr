/*
 * DAB gebean.c gebeanPicturesWalk() (cc90f36, MIT; see port/licenses/dabs-mod.txt):
 * a model's own draws in the order its stream makes them, for a caller that
 * draws the release's geometry in place of GoldenEye's - the briefing folder's
 * walletbond (gevr_bean_foldermesh.inc.h). Unlike gevrBeanLoad every draw is
 * taken, with what decides whether the release shows it: the node a 0x30 draw
 * names (-1 for a plain 0x01 draw) and the 0x17 sections it stands in. The
 * first alternative is taken at every switch. Triangles come expanded, three
 * vertices each. Included in gevr_bean_load.c for its readers.
 */
#include "gevr_bean_foldermesh.h"

int gevrBeanWalkDraws(const struct gevrCaff *caff, void (*fn)(const struct gevrBeanWalkDraw *d, void *arg), void *arg)
{
	const uint8_t *data, *gpu, *stream;
	uint32_t dlen = 0, glen = 0, slen = 0;
	int texfile[MAX_TEX], ntex = 0, nibs = 0, ndraws = 0, numbones = 0, walked = 0;
	struct beanIb *ibs;
	struct beanDraw *draws;
	uint32_t condend[GEVR_BEAN_WALK_MAXCONDS];
	int condid[GEVR_BEAN_WALK_MAXCONDS], numconds = 0;
	int *node;                                       /* each draw's node */
	int (*conds)[GEVR_BEAN_WALK_MAXCONDS + 1];       /* and its sections, their count first */
	uint32_t end, pc = 0x24, vb = 0, tex = 0, buffersEnd = 0;
	float uvscale;
	int uv20;

	if (!caff || !fn)
		return 0;
	{
		const int idata = gevrCaffFind(caff, 1, ".data"), igpu = gevrCaffFind(caff, 1, ".gpu");
		const int istream = gevrCaffFind(caff, 1, ".stream");
		data = idata >= 0 ? gevrCaffBlob(caff, idata, &dlen) : NULL;
		gpu = igpu >= 0 ? gevrCaffBlob(caff, igpu, &glen) : NULL;
		stream = istream >= 0 ? gevrCaffBlob(caff, istream, &slen) : NULL;
	}
	if (!data || !gpu || !stream || slen < 0x28)
		return 0;
	for (uint32_t i = 0; i < caff->numfiles && ntex < MAX_TEX; i++) {
		uint32_t blen = 0;
		const uint8_t *b = gevrCaffBlob(caff, (int)i, &blen);
		if (b && blen >= 8 && memcmp(b, "texture", 7) == 0 && b[7] == 0)
			texfile[ntex++] = (int)i;
	}
	/* a posed file's vertices are laid out as a skinned one's (gevrBeanLoad) */
	for (uint32_t at = 0; at + 0x38 <= dlen; at += 4)
		if (memcmp(data + at, "pose\0\0\0\0", 8) == 0) {
			numbones = be32(data + at + 0x18) > 0;
			break;
		}
	draws = calloc(MAX_DRAWS, sizeof(*draws));
	ibs = calloc(MAX_IBS, sizeof(*ibs));
	node = calloc(MAX_DRAWS, sizeof(*node));
	conds = calloc(MAX_DRAWS, sizeof(*conds));
	if (!draws || !ibs || !node || !conds) {
		free(draws);
		free(ibs);
		free(node);
		free(conds);
		return 0;
	}
	end = be32(stream + 4);
	if (end > slen)
		end = slen;
	for (int steps = 0; pc + 4 <= end && steps < 100000; steps++) {
		const uint32_t tag = be32(stream + pc), size = tag >> 16, type = (tag >> 8) & 0xff;
		if (size < 4 || !fits(pc, size, slen))
			break;
		while (numconds > 0 && condend[numconds - 1] <= pc)
			numconds--;
		if (type == 0x16) {
			if (!fits(pc, 12, slen))
				break;
			pc = be32(stream + pc + 8);
			continue;
		}
		if (type == 0x19) {
			const uint32_t to = be32(stream + pc + 4);
			if (to <= pc)   /* only ever forwards, round the alternatives not taken */
				break;
			pc = to;
			continue;
		}
		if (type == 0x1d)
			break;
		if (type == 0x17 && size >= 12) {
			if (numconds < GEVR_BEAN_WALK_MAXCONDS) {
				condid[numconds] = (int)be32(stream + pc + 4);
				condend[numconds] = be32(stream + pc + 8);
				numconds++;
			}
		} else if (type == 0x2e && size >= 12) {
			vb = be32(stream + pc + 8);
		} else if (type == 0x2d && size >= 20) {
			tex = materialTex(caff, stream, pc, size, slen, texfile, ntex);
		} else if ((type == 0x01 || type == 0x30) && size >= 16 && ndraws < MAX_DRAWS) {
			struct beanDraw *d = &draws[ndraws];
			d->vb = vb;
			d->tex = tex;
			d->prim = be32(stream + pc + 4);
			d->count = be32(stream + pc + 8);
			d->ib = be32(stream + pc + 12);
			node[ndraws] = type == 0x30 && size >= 20 ? (int)be32(stream + pc + 16) : -1;
			conds[ndraws][0] = numconds;
			memcpy(&conds[ndraws][1], condid, sizeof(int) * numconds);
			ndraws++;
		}
		pc += size;
	}
	/* the index buffers and the UV scale, as gevrBeanLoad finds them */
	for (uint32_t o = 0; o + 16 <= dlen && nibs < MAX_IBS; o += 4) {
		const uint32_t obj = be32(data + o), off = be32(data + o + 4), sz = be32(data + o + 8);
		const uint32_t kind = be32(data + o + 12), width = kind == 6 ? 4 : 2;
		int known = 0;
		if ((kind != 1 && kind != 6) || sz == 0 || (sz % width) || !fits(off, sz, glen))
			continue;
		for (int i = 0; i < nibs && !known; i++)
			known = ibs[i].obj == obj;
		if (!known) {
			ibs[nibs].obj = obj;
			ibs[nibs].off = off;
			ibs[nibs].size = sz;
			ibs[nibs].width = width;
			nibs++;
		}
	}
	for (int di = 0; di < ndraws; di++) {
		struct beanVb rec;
		if (readVb(data, dlen, gpu, glen, draws[di].vb, 0, &rec) && rec.off + rec.count * rec.stride > buffersEnd)
			buffersEnd = rec.off + rec.count * rec.stride;
		for (int i = 0; i < nibs; i++)
			if (ibs[i].obj == draws[di].ib && ibs[i].off + ibs[i].size > buffersEnd)
				buffersEnd = ibs[i].off + ibs[i].size;
	}
	uv20 = gevrBeanShaderUv20(gpu, glen, buffersEnd);
	uvscale = gevrBeanShaderUvScale(gpu, glen, buffersEnd);
	if (!(uvscale > 0.0f))
		uvscale = measureUv(data, dlen, gpu, glen, draws, ndraws, ibs, nibs, uv20, numbones > 0, caff, texfile, ntex);
	for (int di = 0; di < ndraws; di++) {
		const struct beanDraw *d = &draws[di];
		const struct beanIb *ib = NULL;
		struct beanVb rec;
		struct gevrBeanWalkDraw out;
		uint32_t *tris = NULL;
		int n = 0;
		for (int i = 0; i < nibs && !ib; i++)
			if (ibs[i].obj == d->ib)
				ib = &ibs[i];
		if (ib && readVb(data, dlen, gpu, glen, d->vb, uv20, &rec)) {
			struct gevrBeanTriIn in = {.prim = d->prim, .count = d->count, .idx = gpu + ib->off,
			                           .idxBytes = ib->size, .width = ib->width};
			n = gevrBeanTriangles(&in, &tris);
		}
		memset(&out, 0, sizeof(out));
		out.node = node[di];
		out.numconds = conds[di][0];
		memcpy(out.conds, &conds[di][1], sizeof(int) * out.numconds);
		out.tex = (int)d->tex;
		out.uvscale = uvscale;
		out.vtx = n > 0 ? malloc(sizeof(*out.vtx) * 3 * (size_t)n) : NULL;
		if (out.vtx) {
			for (int i = 0; i < n * 3; i++) {
				struct beanVtx v;
				if (readVtx(gpu, &rec, tris[i], uvscale, numbones > 0, &v)) {
					struct gevrBeanWalkVtx *o = &out.vtx[out.numvtx++];
					memcpy(o->pos, v.pos, sizeof(o->pos));
					o->uv[0] = v.hasuv ? v.uv[0] : 0.0f;
					o->uv[1] = v.hasuv ? v.uv[1] : 0.0f;
					o->argb = v.argb;
				}
			}
			out.numvtx -= out.numvtx % 3;
			fn(&out, arg);
			walked++;
		}
		free(out.vtx);
		free(tris);
	}
	free(draws);
	free(ibs);
	free(node);
	free(conds);
	return walked;
}
