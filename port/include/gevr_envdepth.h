/*
 * The headset's depth of the real room (Quest 3/3S: XR_META_environment_depth) hiding the
 * game behind real things the scan does not know: people, pets, a chair moved since, the
 * player's own hands (docs/house-mixed-reality.md, step 4).
 *
 * Each world draw's fragment shader (gfx_opengl.cpp envShader, gevr_env_apply) looks along
 * its pixel's ray into the depth map and, where the real surface there stands nearer than
 * the pixel (by a margin), clears the pixel to passthrough: only the game's own pixels pay.
 *
 * The math here is the shader's, in C, for the native test (port/tests/envdepth_native.c)
 * and to build the shader's uniforms. Platform-neutral.
 */
#ifndef GEVR_ENVDEPTH_H
#define GEVR_ENVDEPTH_H

#ifdef __cplusplus
extern "C" {
#endif

/* metres a real surface must stand nearer than the game's to hide it: a guard's boots on
 * the real floor, a guard against the real wall, are not cut */
#define GEVR_ENVDEPTH_MARGIN 0.08f

/*
 * A house slice (gevr_house_slice.c) is the level beyond a hole in a real wall, a real window
 * or a door out: its rooms lie metres past real surfaces by design, so the room depth would
 * cut all of it (owner, 2026-12-08: "the Quest can't see the stage through the windows, but
 * the PC person can"). The slice's own draws skip the test, as the hole's unmarking does; the
 * hole's mark, the opening's own quad on its wall, takes it with this wider margin, so the
 * glass, a frame or blinds at the opening keep the view and what stands well in front of it
 * (a person, a hand) still covers it.
 */
#define GEVR_ENVDEPTH_PORTAL_MARGIN 0.40f

/* portal: the draw's slice stencil mode (gfx_opengl.cpp GEVR_PORTAL_*: 0 none, 1 a hole's mark,
 * 2 a slice's draw, 3 a hole's unmarking). 1: the room depth test applies to it, its margin
 * in *margin (when given); 0: it does not; 2 (the hole's mark): it applies, and what it hides
 * is not drawn at all (the shader's uEnvOn 2: discarded). The mark writes no colour, only the
 * stencil's portal bit, which a pixel faded to passthrough still set: the slice showed over a
 * person in front of the window (review 2026-12-10). */
static inline int gevrEnvDepthPortalRule(int portal, float *margin)
{
    if (margin) *margin = portal == 1 ? GEVR_ENVDEPTH_PORTAL_MARGIN : GEVR_ENVDEPTH_MARGIN;
    return portal == 1 ? 2 : portal != 2 && portal != 3;
}

/* one eye's view into one depth view */
typedef struct GevrEnvDepthView {
    float rot[9];      /* eye axes to the depth view's, column-major (a mat3's layout): d = R e */
    float trans[3];    /* the eye's origin in the depth view (metres) */
    float uv[4];       /* the depth view's tangents to its texture: u = tx uv0 + uv1, v = ty uv2 + uv3 */
} GevrEnvDepthView;

/* What the shaders need each frame: the depth swapchain's image (a 2-layer texture array, one
 * layer per eye), its near and far (far <= 0 or infinite: an infinite far plane) and each
 * eye's view into it. */
typedef struct GevrEnvDepthFrame {
    unsigned texture;
    float nearZ, farZ;
    GevrEnvDepthView view[2];
    int valid;
} GevrEnvDepthFrame;

/* an eye at eyeP with orientation eyeQ (x, y, z, w) and a depth view at depthP / depthQ in the
 * same space, its field of view as tangents left, right, down, up (left and down negative) */
void gevrEnvDepthViewMake(const float eyeQ[4], const float eyeP[3], const float depthQ[4], const float depthP[3],
                          const float depthTan[4], GevrEnvDepthView *out);

/* The shader in C. For the eye ray with tangents (tx, ty) (x right, y up, looking down -z):
 * the texture coordinate it looks up (0..1 each way; 0 when off the depth map), and from the
 * sample there (0..1, the depth view's window depth) how far ahead of the eye the real
 * surface stands (metres down -z); -1 when there is none (off the map, nothing measured,
 * behind the eye). */
int   gevrEnvDepthLookup(const GevrEnvDepthView *v, float tx, float ty, float *u, float *vv);
float gevrEnvDepthMetres(const GevrEnvDepthView *v, float tx, float ty, float sample, float nearZ, float farZ);

/* ... and whether it hides a pixel of the game drawn depth view units ahead (the clip w):
 * the real surface stands more than margin metres nearer */
int   gevrEnvDepthHides(float realMetres, float depth, float unitsPerMetre, float margin);

#ifdef __cplusplus
}
#endif

#endif
