/*
 * Marks on the real house (docs/house-mixed-reality.md, step 4): bullet holes, blood and
 * scorches where a shot, a spray or a blast meets a scanned wall, floor, ceiling or piece of
 * furniture. The house has no level geometry, so GoldenEye's own decals (each one in a level
 * room's space, drawn in a band about the level's walls) have nothing to land on; these lie
 * on the see-through surfaces (gevr_house_occlude.h) instead, in house metres, and last the
 * whole run, the oldest replaced first when the ring is full (owner decision 18).
 *
 * Platform-neutral, so the native tests check them.
 */
#ifndef GEVR_HOUSE_DECAL_H
#define GEVR_HOUSE_DECAL_H

#ifdef __cplusplus
extern "C" {
#endif

#define GEVR_HOUSE_DECALS 200

/* kinds of mark: a bullet hole is GoldenEye's impact picture (explosion.c g_ImpactTypes) */
enum { GEVR_HOUSE_MARK_IMPACT = 0, GEVR_HOUSE_MARK_SCORCH = 1 };

typedef struct GevrHouseDecal {
    float p[3];              /* its centre on the surface (house metres) */
    float n[3];              /* the surface's normal, toward where the mark was made from */
    float w, h;              /* half its width and height (metres) */
    float spin;              /* its turn about the normal (radians) */
    int   kind;              /* GEVR_HOUSE_MARK_* */
    int   type;              /* the impact picture (g_ImpactTypes), for an impact */
    unsigned char rgba[4];   /* its colour (blood is tinted) */
    unsigned serial;         /* made in this order; 0 = free */
} GevrHouseDecal;

typedef struct GevrHouseDecals {
    GevrHouseDecal d[GEVR_HOUSE_DECALS];
    int next;                /* the slot the next mark takes */
    unsigned serial;
} GevrHouseDecals;

/* The nearest of n triangles (nine floats each, as gevrHouseOccluders writes them) along the
 * ray o + t d, 0 < t <= maxT (d need not be unit length: t is in its lengths). Both faces
 * count. 1 with *t and the unit normal turned toward o, else 0. */
int  gevrHouseRayTris(const float *tris, int n, const float o[3], const float d[3], float maxT,
                      float *t, float normal[3]);

void gevrHouseDecalsClear(GevrHouseDecals *ds);
/* a mark at p on the surface with normal n (any length); the oldest goes when the ring is
 * full. Its slot, or -1 for a bad normal or size. */
int  gevrHouseDecalAdd(GevrHouseDecals *ds, const float p[3], const float n[3], float w, float h,
                       float spin, int kind, int type, const unsigned char rgba[4]);
int  gevrHouseDecalCount(const GevrHouseDecals *ds);
/* its four corners, in order round the quad (texture corners (0,1), (0,0), (1,0), (1,1) as
 * explosion.c's bullet holes), lift metres off the surface along the normal */
void gevrHouseDecalCorners(const GevrHouseDecal *d, float lift, float corners[4][3]);

#ifdef __cplusplus
}
#endif

#endif
