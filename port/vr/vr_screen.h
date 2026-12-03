#pragma once
/*
 * Virtual screen: the game's frame is rendered off-screen at its own aspect
 * and shown on a world-locked quad in front of the player, like a cinema
 * screen. Head tracking comes from the compositor placing the quad in play
 * space; the game itself keeps its N64 camera and projection.
 *
 * vr_screen_target_*  (vr_screen.cpp)  the off-screen multiview render target
 * vr_screen_present   (vr_openxr.cpp)  hands the finished frame to a quad layer
 * vr_screen_recenter  (vr_openxr.cpp)  puts the screen in front of the head again
 */
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

bool vr_screen_target_begin(int w, int h);
void vr_screen_target_end(void);
unsigned int vr_screen_target_tex(void);

bool vr_screen_present(unsigned int srcArrayTex, int w, int h);
bool vr_screen_present_tex2d(unsigned int srcTex, int w, int h);
void vr_screen_recenter(void);
/* The watch opens (#385): the screen in front of the head, unless it is already within maxDeg of the view. */
void vr_screen_recenter_unless_in_view(float maxDeg);
/* false while the game renders true stereo gameplay: the quad is not submitted. */
void vr_screen_set_visible(int visible);
/* In-game pause: place this quad over the stereo scene, not behind it. */
void vr_screen_set_overlay(int overlay);
/* The launcher's friends sidebar widens its canvas past 4:3: the screen grows by
 * the same factor, so the launcher keeps its size (1 = the size the settings give). */
void vr_screen_set_width_scale(float scale);

/* Both grips held: the screen follows the hands (0 releases it). */
void vr_screen_grab(int active);
/* A new distance (along the line to the screen) and view angle. */
void vr_screen_resize(float dist, float fov);
/* Laser pointer for the front end: 0 off screen, 1 on it, 2 on it and moved. */
int gevrVrScreenPointer(float *u, float *v);
/* This frame's screen draws its own cursor where the laser points: no spot. */
void gevrVrScreenPointerOwnCursor(void);
/* The laser beam and spot, into the bound eye buffers while the screen is up. */
void vr_pointer_draw(void);
/* Whether the runtime offers the cylinder layer a curved screen (VrScreenCurve) needs. */
int vr_screen_curve_supported(void);
/* Whether Meta passthrough is available (Quest). */
int vr_passthrough_supported(void);
int vr_spacewarp_supported(void);   /* vr_openxr.cpp: Application SpaceWarp is available */
int vr_spacewarp_setting_on(void);  /* vr_openxr.cpp: SpaceWarp chosen, or on with Bean by default */
int vr_eye_msaa_supported(void);    /* vr_openxr.cpp: the eye images can be multisampled */
float vr_render_scale(void);        /* vr_openxr.cpp: the eye images' scale this session */
float vr_render_scale_max(void);    /* vr_openxr.cpp: the most Resolution this headset offers */
int vr_headset_class(void);         /* vr_openxr.cpp: gevr_settings.h GEVR_HMD_*, by the runtime's name */

/* Tunables, metres and degrees; saved in goldeneye-vr.ini. */
extern float VrScreenDistance;
extern float VrScreenFov;
/* How curved the virtual screen and the mixed reality Window are: 0 flat, 1 a full
 * curve (the screen an arc around the viewer; the Window half a cylinder). */
extern float VrScreenCurve;
extern int VrScreenPassthrough;
extern float VrScreenHeight;
/* Every flat mode's 2D screen (a phone, a PC window, the headset's virtual
 * screen): 0 = 4:3, 1 = 16:9 (vr_settings.cpp; fast3d gevr_screen_shape_*). */
extern int VrScreenShape;
extern int VrScreenFit;   /* a flat screen's Fit window (vr_settings.cpp) */
#define VR_SCREEN_HEIGHT_MAX 3.0f
#define VR_SCREEN_DISTANCE_MIN 1.0f
#define VR_SCREEN_DISTANCE_MAX 8.0f
#define VR_SCREEN_FOV_MIN 25.0f
#define VR_SCREEN_FOV_MAX 180.0f        /* curved: up to a half-circle wrapped around you */
#define VR_SCREEN_FOV_FLAT_MAX 110.0f   /* a flat screen wider than this only stretches its edges */

#ifdef __cplusplus
}
#endif
