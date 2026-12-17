#ifndef GEVR_BEAN_FOLDERMESH_H
#define GEVR_BEAN_FOLDERMESH_H

/*
 * The release's own briefing folder (DAB gefolder.c geFolderBeanBuild,
 * gebean.c gebeanPicturesWalk; DabDavis/perfect-dark-dabs-mod cc90f36, MIT;
 * see port/licenses/dabs-mod.txt). The walk is gevr_bean_folderwalk.inc.h,
 * the build gevr_bean_foldermesh.inc.h.
 */
#include <stdint.h>

struct gevrCaff;

#define GEVR_BEAN_WALK_MAXCONDS 4

struct gevrBeanWalkVtx {
	float pos[3];
	float uv[2];     /* the file's raw UV / its uvscale, v down the picture */
	uint32_t argb;
};

/* One draw of a model's stream, in the order the stream makes them (DAB gebeanmodeldraw) */
struct gevrBeanWalkDraw {
	int node;                           /* the node a 0x30 draw names, or -1 */
	int numconds;
	int conds[GEVR_BEAN_WALK_MAXCONDS]; /* the 0x17 sections it stands in, outermost first */
	int tex;                            /* the model's picture index (its CAFF "texture" files in order) */
	float uvscale;                      /* the file's UV units in one picture */
	int numvtx;                         /* three a triangle */
	struct gevrBeanWalkVtx *vtx;
};

/* Every draw of an opened model file; returns how many there were */
int gevrBeanWalkDraws(const struct gevrCaff *caff, void (*fn)(const struct gevrBeanWalkDraw *d, void *arg), void *arg);

/* front.c: GoldenEye's mission slides' colours, which the release's slides take (DAB geFolderBeanColourSlides) */
void gevrBeanFolderColourSlides(void *node, const void *vertices, int numvertices);

#endif
