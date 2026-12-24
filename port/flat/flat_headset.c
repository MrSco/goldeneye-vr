/*
 * A headset that isn't there: the VR layer's answers for the builds without
 * one (docs/pc-platforms.md). The dedicated server (port/server) and the flat
 * PC game (port/pc) both leave port/vr out, and the game still asks it for
 * poses, buttons and haptics; this file answers each call the way a headset
 * with no tracked hands would.
 *
 * It also paces the game: the frame pump (gevr_engine_shim.c
 * gevrSchedBlockedRecv) waits in "xrWaitFrame" for the next display frame,
 * and here that wait is a 60 Hz clock, the N64's retrace.
 */

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#endif
#include <PR/ultratypes.h>
#include <PR/gbi.h>
#include <openxr/openxr.h>

#include "gevr_locomotion.h"
#include "gevr_static_mesh.h"
#include "gevr_interp.h"

/* --- Settings and state the VR layer defines (vr_openxr.cpp, vr_input.cpp,
 * vr_screen.cpp, vr_menus.cpp), at their defaults ------------------- */

float RENDER_SCALE = 1.0f;
int VrAimSteady = 2;
unsigned long long VrCheatMask = 0;
int VrGunFitArmed = 0;
int VrGunSizeCheat = 0;
float VrHudDistance = 0.8f;
int VrLeftHandedMode = 0;
#ifdef GEVR_HEADLESS   /* the PC build has fast3d, which defines it */
int VrPauseHub = false;
#endif
uint32_t VrRecommendedH = 0;
uint32_t VrRecommendedW = 0;
float VrScreenCurve = 0.0f;
float VrScreenDistance = 2.5f;
float VrScreenFov = 60.0f;
float VrScreenHeight = 0.0f;
int VrScreenPassthrough = 0;
int VrShowStats = 0;
float VrStereoCrosshair = 0.70f;
int VrSwapJoysticks = 0;
int VrUnlockAll = 0;
bool VrWeaponRecoil = true;
float XrAspect = 1.0f;
float gCtrlPos[2][3] = { {0,0,0}, {0,0,0} };
float gCtrlQuat[2][4] = { {0,0,0,1}, {0,0,0,1} };
int32_t g_internalRenderHeight = 0;
int32_t g_internalRenderWidth = 0;
float vr_ctrl_quat_play[2][4] = { {1,0,0,0}, {1,0,0,0} };
float vr_ctrl_velocity_play[2][3];
float vr_head_velocity_play[3];
#ifdef GEVR_HEADLESS
int gevrVrScreenMode = 1;   /* no stereo view: the game draws (nothing) as on the virtual screen */
#endif   /* the PC build has fast3d, which defines it (gfx_pc.cpp) */
#ifdef GEVR_HEADLESS   /* the PC build has fast3d, which defines it */
int gevrZDebugMode = 0;
#endif

/* --- The headset: a session that is always up, with nothing tracked ------ */

long long gevrFlatNowNs(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (long long)ts.tv_sec * 1000000000ll + ts.tv_nsec;
}

/* Sleep until gevrFlatNowNs() reaches t. Windows' Sleep, and the winpthreads
 * clock_nanosleep built on it, wake on the 15.6 ms system tick, a whole frame
 * late; a high-resolution waitable timer wakes within a fraction of 1 ms. */
static void flatSleepUntil(long long t)
{
#ifdef GEVR_WEB
	/* Browser main thread is paced by requestAnimationFrame; never block-sleep. */
	(void)t;
	return;
#elif defined(_WIN32)
	static HANDLE timer;
	const long long now = gevrFlatNowNs();
	if (t <= now) return;
	if (!timer) timer = CreateWaitableTimerExW(NULL, NULL, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
	if (timer) {
		LARGE_INTEGER due;
		due.QuadPart = -(t - now) / 100;   /* relative, in 100 ns units */
		if (SetWaitableTimer(timer, &due, 0, NULL, NULL, FALSE)) {
			WaitForSingleObject(timer, INFINITE);
			return;
		}
	}
	Sleep((DWORD)((t - now) / 1000000));
#elif defined(__APPLE__)
	/* no clock_nanosleep on Apple: the time left, relative */
	const long long left = t - gevrFlatNowNs();
	if (left > 0) {
		struct timespec ts = { (time_t)(left / 1000000000ll), (long)(left % 1000000000ll) };
		nanosleep(&ts, NULL);
	}
#else
	struct timespec ts = { (time_t)(t / 1000000000ll), (long)(t % 1000000000ll) };
	clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &ts, NULL);
#endif
}

#define FLAT_FRAME_NS 16666667ll   /* the game's 60 Hz retrace */
#define FLAT_IDLE_FRAME_NS 200000000ll   /* 5 a second on an empty dedicated server (server_host.c) */
int gevrServerIdle(void);   /* the PC build answers it in port/pc: never idle */

void vr_initialize(void) { }
bool vr_is_initialized(void) { return true; }
void vr_poll_events(void) { }

/*
 * xrWaitFrame: sleep to the next 1/60 s. No frame is begun, so the pump never
 * ends or redraws one; it hands the game its retrace when one is due.
 */
/*
 * A monitor faster than the game (#274: "i have a 180hz monitor ... the game wont uncap
 * the fps"). GoldenEye ticks in whole sixtieths, so the game stays at 60; the screen's
 * refreshes between its frames draw the last frame again with the camera turned on by the
 * look since, as the headset's frames between game frames are drawn from the head's newer
 * pose (issue #53). Looking around then moves at the screen's rate; what moves on its own
 * still moves at 60. The frame pump (gevr_engine_shim.c) asks for such a frame whenever
 * the wait below says one is open: here that is "draw one", and the swap's wait for the
 * screen paces it. A frame that can't be drawn that way (a menu, a cutscene, aiming, two
 * players' views) falls back on the 60 Hz clock until the next tick.
 */
#ifndef GEVR_HEADLESS
struct GevrFlatLook { s32 ok; f32 pitchDeg; f32 yawPerDeg, pitchPerDeg; f32 yawRate, pitchRate; u64 stampUs; f32 tanX, tanY; };
extern struct GevrFlatLook g_gevrFlatLook;                   /* bondview2.c: the last tick's */
extern int flatHighRefreshWanted(void);                      /* flat_window.cpp */
extern int flatScreenHz(void);                               /* flat_window.cpp */
extern int gfx_flat_redraw_frame(const float *delta);        /* gfx_pc.cpp */
extern int gfx_flat_redraw_views(const float *moves, unsigned mask);   /* gfx_pc.cpp */
extern int gfx_flat_views_kept(void);                        /* gfx_pc.cpp */
extern void inputMousePeekLookDeg(f32 *dxdeg, f32 *dydeg);   /* input.c */
extern u64 sysGetMicroseconds(void);
void flatLookDelta(float yaw, float pitch, float out[16]);
static int s_flatRedrawFailed;
static unsigned s_flatStatRedraw;
static unsigned s_flatTitleRedraw;
static long long s_flatStatLastPresent;
static double s_flatStatWorstPresentMs;
static GevrLocomotionHistory s_flatLoco;
static GevrPresentationCamera s_flatSourceCam;
static float s_flatWorldScale;
static int s_flatHaveCam;
static int64_t s_flatFrameTimeNs;

void flatCameraWorld(const float position[3], const float look[3], const float up[3],
                     float worldScale, int ok, int stage, int tank, u32 teleportEpoch,
                     u32 sequence)
{
	static int s_lastStage = -1, s_lastTank = -1;
	static u32 s_lastTeleport = 0;

	if (!ok || !flatHighRefreshWanted() || worldScale <= 1e-6f) {
		gevrLocomotionReset(&s_flatLoco);
		s_flatHaveCam = 0;
		return;
	}
	if (stage != s_lastStage || tank != s_lastTank || teleportEpoch != s_lastTeleport) {
		gevrLocomotionReset(&s_flatLoco);
		s_flatHaveCam = 0;
		s_lastStage = stage;
		s_lastTank = tank;
		s_lastTeleport = teleportEpoch;
	}
	if (s_flatHaveCam) {
		const float dx = position[0] - s_flatSourceCam.position[0];
		const float dy = position[1] - s_flatSourceCam.position[1];
		const float dz = position[2] - s_flatSourceCam.position[2];
		if (dx * dx + dy * dy + dz * dz > 150.0f * 150.0f) {
			gevrLocomotionReset(&s_flatLoco);
		}
	}

	float back[3], right[3], correctedUp[3];
	float len = sqrtf(look[0] * look[0] + look[1] * look[1] + look[2] * look[2]);
	if (!isfinite(len) || len < 1e-6f) {
		gevrLocomotionReset(&s_flatLoco);
		s_flatHaveCam = 0;
		return;
	}
	for (int i = 0; i < 3; i++) back[i] = -look[i] / len;
	right[0] = up[1] * back[2] - up[2] * back[1];
	right[1] = up[2] * back[0] - up[0] * back[2];
	right[2] = up[0] * back[1] - up[1] * back[0];
	len = sqrtf(right[0] * right[0] + right[1] * right[1] + right[2] * right[2]);
	if (!isfinite(len) || len < 1e-6f) {
		gevrLocomotionReset(&s_flatLoco);
		s_flatHaveCam = 0;
		return;
	}
	for (int i = 0; i < 3; i++) right[i] /= len;
	correctedUp[0] = back[1] * right[2] - back[2] * right[1];
	correctedUp[1] = back[2] * right[0] - back[0] * right[2];
	correctedUp[2] = back[0] * right[1] - back[1] * right[0];
	for (int i = 0; i < 3; i++) {
		s_flatSourceCam.position[i] = position[i];
		s_flatSourceCam.rotation[i * 3 + 0] = right[i];
		s_flatSourceCam.rotation[i * 3 + 1] = correctedUp[i];
		s_flatSourceCam.rotation[i * 3 + 2] = back[i];
	}
	s_flatWorldScale = worldScale;
	s_flatHaveCam = 1;

	const int hz = flatScreenHz();
	const int64_t period = (hz > 61) ? (1000000000LL / hz) : FLAT_FRAME_NS;
	const int64_t nowNs = s_flatFrameTimeNs ? s_flatFrameTimeNs : (int64_t)gevrFlatNowNs();
	const float zero[3] = { 0.0f, 0.0f, 0.0f };
	gevrLocomotionSnapshot(&s_flatLoco, position, zero, 0.0f, (uint64_t)sequence, nowNs, period);
}

static void flatApplyLocomotion(float out[16])
{
	GevrLocomotionPose presented;
	if (!s_flatHaveCam || s_flatLoco.count < 2) return;
	const int64_t nowNs = s_flatFrameTimeNs ? s_flatFrameTimeNs : (int64_t)gevrFlatNowNs();
	if (!gevrLocomotionQuery(&s_flatLoco, nowNs, &presented)) return;

	const float dw[3] = {
		(s_flatSourceCam.position[0] - presented.position[0]) * s_flatWorldScale,
		(s_flatSourceCam.position[1] - presented.position[1]) * s_flatWorldScale,
		(s_flatSourceCam.position[2] - presented.position[2]) * s_flatWorldScale
	};
	float dc[3];
	for (int c = 0; c < 3; c++) {
		dc[c] = s_flatSourceCam.rotation[0 * 3 + c] * dw[0]
		      + s_flatSourceCam.rotation[1 * 3 + c] * dw[1]
		      + s_flatSourceCam.rotation[2 * 3 + c] * dw[2];
	}
	for (int r = 0; r < 3; r++) {
		out[12 + r] = out[0 * 4 + r] * dc[0]
		            + out[1 * 4 + r] * dc[1]
		            + out[2 * 4 + r] * dc[2];
	}
}

int flatPresentationDelta(float out[16])
{
	if (!g_gevrFlatLook.ok || !flatHighRefreshWanted() || !s_flatHaveCam || s_flatLoco.count < 2) {
		return 0;
	}
	flatLookDelta(0.0f, 0.0f, out);
	flatApplyLocomotion(out);
	return 1;
}

unsigned flatTakeTitleRedraws(void)
{
	const unsigned n = s_flatTitleRedraw;
	s_flatTitleRedraw = 0;
	return n;
}

int flatLookRedrawable(void)
{
	return g_gevrFlatLook.ok != 0;
}

static void flatStatsNotePresent(long long now)
{
	if (s_flatStatLastPresent) {
		const double gap = (now - s_flatStatLastPresent) / 1e6;
		if (gap > s_flatStatWorstPresentMs && gap < 1000.0) s_flatStatWorstPresentMs = gap;
	}
	s_flatStatLastPresent = now;
}

/* The camera's move, in the game frame's camera space (x right, y up, z towards the
 * viewer; a GL matrix), for a turn of yaw degrees to the right about the world's upright
 * and pitch degrees up: Rx(-(p + pitch)) Ry(yaw) Rx(p), p the frame's own pitch. */
void flatLookDelta(float yaw, float pitch, float out[16])
{
	const float k = 3.14159265f / 180.0f;
	const float p = g_gevrFlatLook.pitchDeg * k;
	const float c1 = cosf(p), s1 = sinf(p);
	const float c2 = cosf(yaw * k), s2 = sinf(yaw * k);
	const float c3 = cosf(-(p + pitch * k)), s3 = sinf(-(p + pitch * k));
	/* rows of Ry Rx(p) */
	const float a[3][3] = { { c2, s2 * s1, s2 * c1 }, { 0.0f, c1, -s1 }, { -s2, c2 * s1, c2 * c1 } };
	float m[3][3];
	for (int c = 0; c < 3; c++) {
		m[0][c] = a[0][c];
		m[1][c] = c3 * a[1][c] - s3 * a[2][c];
		m[2][c] = s3 * a[1][c] + c3 * a[2][c];
	}
	for (int c = 0; c < 4; c++) {
		for (int r = 0; r < 4; r++) {
			out[c * 4 + r] = r < 3 && c < 3 ? m[r][c] : (r == c ? 1.0f : 0.0f);
		}
	}
}

/* A game frame's picture begins (gfx_pc.cpp, the flat pass): what moves on its own is
 * shown where the delayed timeline has it (gevr_interp.h), when frames between game
 * frames are drawn at all. */
void flatInterpFrameBegin(int keep)
{
	const int hz = flatScreenHz();
	const int64_t period = (hz > 61) ? (1000000000LL / hz) : FLAT_FRAME_NS;
	const int64_t now = s_flatFrameTimeNs ? s_flatFrameTimeNs : (int64_t)gevrFlatNowNs();
	static int off = -1;   /* a test's control run: GEVR_INTERP_OFF, only the camera moves between ticks */
	if (off < 0) off = getenv("GEVR_INTERP_OFF") != NULL;
	/* the walk's clock, when the walk took this tick's camera (one view: flatCameraWorld);
	 * split screen leaves its history as the last single view had it */
	if (s_flatLoco.count > 0) {
		gevrInterpAlignFresh(s_flatLoco.anchorTime, (uint32_t)s_flatLoco.anchorSequence,
		                     (uint32_t)s_flatLoco.poses[s_flatLoco.count - 1].sequence);
	}
	gevrInterpFrameBegin(now, period, keep && !off && flatHighRefreshWanted());
}

/* A views frame (docs/high-refresh.md): no one view the mouse turns, so split screen's
 * views, a spectator's, third person's and a cutscene's: each view's camera as the
 * interpolator has it on the delayed timeline, as what it sees. redraw 0: the game
 * frame about to be drawn, 1: a refresh (after gevrInterpRedrawPrepare). Returns the
 * views whose camera moves (a bit each), or -1 when it is not a views frame. */
int flatInterpViewMoves(int redraw, float out[GEVR_INTERP_VIEWS * 16])
{
	unsigned mask = 0;
	if (g_gevrFlatLook.ok || !gevrInterpEnabled()) return -1;
	for (int v = 0; v < GEVR_INTERP_VIEWS; v++) {
		if (gevrInterpViewDelta(v, redraw, out + v * 16)) mask |= 1u << v;
	}
	return (int)mask;
}

/* #401: whether a turned view (delta, flatLookDelta's) shows only what the game frame
 * drew: each screen corner's ray, turned back into the frame's camera, lands inside the
 * frame's view widened by what the game draws past its edges for these frames (an eighth
 * of the view each way: the portal test, bg.c; the sky, sky.c; fast3d's clip margin is
 * more). A yaw while looking up or down turns the picture about its middle as well, which
 * carries the corners further than the 7 degree clamp allows for. tx, ty: the frame's
 * half view a unit ahead. */
#define FLAT_REDRAW_REACH 1.2f   /* of the half view; drawn to 1.25 */
static int flatTurnCovered(const float delta[16], float tx, float ty)
{
	for (int i = 0; i < 4; i++) {
		const float d[3] = { (i & 1) ? tx : -tx, (i & 2) ? ty : -ty, -1.0f };
		float s[3];
		/* delta takes the frame's camera space to the turned one (a GL matrix); its
		 * rotation's transpose takes the turned view's ray back */
		for (int r = 0; r < 3; r++) {
			s[r] = delta[r * 4 + 0] * d[0] + delta[r * 4 + 1] * d[1] + delta[r * 4 + 2] * d[2];
		}
		if (s[2] > -1e-4f) return 0;
		if (fabsf(s[0] / (-s[2] * tx)) > FLAT_REDRAW_REACH) return 0;
		if (fabsf(s[1] / (-s[2] * ty)) > FLAT_REDRAW_REACH) return 0;
	}
	return 1;
}

/* the share of a look turn a frame between ticks can show (flatTurnCovered), 0 to 1 */
float flatTurnShare(float yaw, float pitch, float tx, float ty)
{
	float delta[16], lo = 0.0f, hi = 1.0f;
	if (!(tx > 0.0f) || !(ty > 0.0f)) return 1.0f;
	flatLookDelta(yaw, pitch, delta);
	if (flatTurnCovered(delta, tx, ty)) return 1.0f;
	for (int i = 0; i < 10; i++) {
		const float mid = 0.5f * (lo + hi);
		flatLookDelta(yaw * mid, pitch * mid, delta);
		if (flatTurnCovered(delta, tx, ty)) lo = mid; else hi = mid;
	}
	return lo;
}

/* whether the frame pump can ask for frames between ticks */
static int flatRedrawable(void)
{
	return g_gevrFlatLook.ok || (gfx_flat_views_kept() && gevrInterpViewsPaired() != 0);
}

/* the frame pump's frame between game frames (gfx_pc.cpp gfx_vr_redraw_frame) */
int flatRedrawFrame(void)
{
	const struct GevrFlatLook *l = &g_gevrFlatLook;
	float mx = 0.0f, my = 0.0f, delta[16];

	if (!l->ok && flatHighRefreshWanted() && gfx_flat_views_kept()) {
		static float moves[GEVR_INTERP_VIEWS * 16];
		gevrInterpRedrawPrepare(s_flatFrameTimeNs ? s_flatFrameTimeNs : (int64_t)gevrFlatNowNs());
		const int mask = flatInterpViewMoves(1, moves);
		if (mask > 0 && gfx_flat_redraw_views(moves, (unsigned)mask)) {
			s_flatStatRedraw++;
			s_flatTitleRedraw++;
			flatStatsNotePresent(gevrFlatNowNs());
			return 1;
		}
	} else if (l->ok && flatHighRefreshWanted()) {
		gevrInterpRedrawPrepare(s_flatFrameTimeNs ? s_flatFrameTimeNs : (int64_t)gevrFlatNowNs());
		float t = (float)(sysGetMicroseconds() - l->stampUs) / 16667.0f;   /* sixtieths since the tick */
		if (t < 0.0f) t = 0.0f;
		if (t > 2.0f) t = 2.0f;
		inputMousePeekLookDeg(&mx, &my);
		/* No further than the game drew past the screen's edges for it (bg.c, an eighth of
		 * the view: 7 degrees of a 60 degree one, more across): a faster flick's frames
		 * between game frames stop there, and the tick takes the camera the rest. */
		float yaw = mx * l->yawPerDeg + l->yawRate * t;
		float pitch = my * l->pitchPerDeg + l->pitchRate * t;
		const float most = 7.0f * (l->yawPerDeg > 0.0f ? l->yawPerDeg : 1.0f);   /* the zoom's ratio: of the view as it is */
		if (yaw > most) yaw = most;
		if (yaw < -most) yaw = -most;
		if (pitch > most) pitch = most;
		if (pitch < -most) pitch = -most;
		if (l->pitchDeg + pitch > 90.0f) pitch = 90.0f - l->pitchDeg;
		if (l->pitchDeg + pitch < -90.0f) pitch = -90.0f - l->pitchDeg;
		{
			/* and no corner past what the frame drew (#401) */
			const float share = flatTurnShare(yaw, pitch, l->tanX, l->tanY);
			yaw *= share;
			pitch *= share;
		}
		flatLookDelta(yaw, pitch, delta);
		flatApplyLocomotion(delta);
		if (gfx_flat_redraw_frame(delta)) {
			s_flatStatRedraw++;
			s_flatTitleRedraw++;
			flatStatsNotePresent(gevrFlatNowNs());
			return 1;
		}
	}
	s_flatRedrawFailed = 1;   /* the 60 Hz clock until the next tick */
	return 0;
}
#endif

bool vr_begin_frame_and_update_poses(void)
{
	static long long next;
	const long long now = gevrFlatNowNs();

#ifndef GEVR_HEADLESS
	s_flatFrameTimeNs = (int64_t)now;
	if (!s_flatRedrawFailed && flatRedrawable() && flatHighRefreshWanted() && !gevrServerIdle()) {
		return true;   /* a frame to draw: a game frame if one is due, else flatRedrawFrame */
	}
	s_flatRedrawFailed = 0;
#endif
	if (next == 0 || now - next > 100000000ll) {
		next = now;   /* the first wait, or the game stalled: start the clock again */
	}
	if (gevrServerIdle()) {
		next = now + FLAT_IDLE_FRAME_NS;   /* one game frame each wait, so the world barely moves */
	} else {
		next += FLAT_FRAME_NS;
	}
	if (next > now) {
		flatSleepUntil(next);
	}
#ifndef GEVR_HEADLESS
	s_flatFrameTimeNs = (int64_t)gevrFlatNowNs();
#endif
	return false;
}

bool vr_end_frame_and_submit(void) { return false; }
bool vr_apply_pending_scale(void) { return false; }
int vr_prepare_next_frame(void) { return 0; }
void vr_cancel_next_frame(void) { }
long long vr_display_period_ns(void) { return FLAT_FRAME_NS; }
int vr_eyes_hold_stereo(void) { return 0; }
unsigned vr_early_poses_missed(void) { return 0; }
void vr_request_scale(float scale) { (void)scale; }
void vr_apply_refresh_rate(void) { }
int vr_get_supported_refresh_rates(int *rates, int capacity) { (void)rates; (void)capacity; return 0; }
int vr_get_internal_render_width(void) { return g_internalRenderWidth; }
int vr_get_internal_render_height(void) { return g_internalRenderHeight; }
void vr_align_with_game_angle(float target_game_angle) { (void)target_game_angle; }
int vr_passthrough_supported(void) { return 0; }
int vr_fb_passthrough_live(void) { return 0; }   /* vr_mr_backend's question (vr_openxr.cpp) */
/* Mixed reality: port/vr/vr_mr.cpp itself, without its GL (a flat screen's spectator
 * watches the Diorama too, docs/spectator.md) */
int vr_eye_msaa_supported(void) { return 0; }   /* the settings table's anti-aliasing row (gevr_settings.c) */
float vr_render_scale(void) { return RENDER_SCALE; }   /* its Resolution row, a headset's only */
float vr_render_scale_max(void) { return 2.0f; }
int vr_headset_class(void) { return 0; }   /* gevr_settings.h GEVR_HMD_OTHER: no headset */
int vr_screen_curve_supported(void) { return 0; }
void vr_screen_grab(int active) { (void)active; }
void vr_screen_recenter(void) { }
void vr_screen_recenter_unless_in_view(float maxDeg) { (void)maxDeg; }
int gevrVrPlayDirToCamera(const float in[3], float out[3]) { (void)in; (void)out; return 0; }
void vr_screen_resize(float dist, float fov) { (void)dist; (void)fov; }
int vr_spacewarp_setting_on(void) { return 0; }
int vr_spacewarp_supported(void) { return 0; }

int gevrVrReady(void) { return 0; }
int gevrVrPointerHand(void) { return 1; }
int gevrVrSessionFocused(void) { return 1; }
#ifdef GEVR_HEADLESS
const char *gevrHmdName(void) { return "server"; }
#elif defined(GEVR_WEB)
const char *gevrHmdName(void) { return "web"; }
#else
const char *gevrHmdName(void) { return "desktop"; }
#endif
float gevrVrAspect(void) { return XrAspect; }
float gevrVrFov(void) { return 90.0f; }
void gevrVrHeadPosCm(float out[3]) { out[0] = out[1] = out[2] = 0.0f; }
float gevrVrYawOffset(void) { return 0.0f; }
void gevrVrHeadQuat(float out[4]) { out[0] = 1.0f; out[1] = out[2] = out[3] = 0.0f; }
void gevrVrSetWorldScale(float unitsPerMetre) { (void)unitsPerMetre; }
void gevrVrSnapshotCameraPose(void) { }
unsigned gevrVrGripSnapshotId(void) { return 0; }
#ifdef GEVR_PC
/*
 * #423 tests, PC only: GEVR_TEST_STEREO_HANDS=N gives this flat copy tracked
 * controllers held still in its view (metres; the grip's quaternion x y z w as
 * the headset's: +X right, +Y back, -Z up; 1 the gun hand), which its fake
 * avatar sends (gevr_remote_arms.c gevrRemoteArmsTestPose, GEVR_TEST_FAKE_AVATAR=3)
 * and its own first person draws in stereo (bondview2.c maybe_mp_interface):
 * test_remote_hands_match_play.py compares the two. Pose 1 both hands ahead,
 * barrels forward; 2 the same rolled outward 50 degrees, wrists turned up.
 */
static int flatTestHands(void)
{
    static int s_on = -1;
    if (s_on < 0) {
        const char *env = getenv("GEVR_TEST_STEREO_HANDS");
        s_on = env != NULL && env[0] >= '1' && env[0] <= '2' ? env[0] - '0' : 0;
    }
    return s_on;
}
int gevrVrGripTracked(int hand) { return flatTestHands() && (hand == 0 || hand == 1); }
int gevrVrGripUsable(int hand) { return flatTestHands() && (hand == 0 || hand == 1); }
int gevrVrGripPoseCamera(int hand, float pos[3], float q[4])
{
    static const float at[2][3] = { { -0.18f, -0.24f, -0.34f }, { 0.16f, -0.22f, -0.38f } };
    const int pose = flatTestHands();
    /* barrel forward: the grip turned 90 degrees about the view's X */
    float x = 0.70710678f, y = 0.0f, z = 0.0f, w = 0.70710678f;

    if (!pose || hand < 0 || hand > 1)
        return 0;
    if (pose == 2) {
        /* rolled about the view's Z, outward for each hand: (0,0,s,c) times the grip */
        const float half = (hand == 1 ? -25.0f : 25.0f) * 3.14159265f / 180.0f, s = sinf(half), c = cosf(half);
        const float nx = c * x - s * y, ny = c * y + s * x, nz = c * z + s * w, nw = c * w - s * z;
        x = nx; y = ny; z = nz; w = nw;
    }
    pos[0] = at[hand][0];
    pos[1] = at[hand][1];
    pos[2] = at[hand][2];
    q[0] = x; q[1] = y; q[2] = z; q[3] = w;
    return 1;
}
#else
int gevrVrGripTracked(int hand) { (void)hand; return 0; }
int gevrVrGripUsable(int hand) { (void)hand; return 0; }
int gevrVrGripPoseCamera(int hand, float pos[3], float q[4]) { (void)hand; (void)pos; (void)q; return 0; }
#endif
int gevrVrGripPosePlay(int hand, float pos[3], float quat[4]) { (void)hand; (void)pos; (void)quat; return 0; }
int gevrVrWatchGesture(void) { return 0; }
int gevrVrTalkGesture(int which) { (void)which; return 0; }
#ifdef GEVR_PC_FLAT
/* the mouse over the window's picture, where the headset has its laser:
 * front.c's folder cursor follows it (port/src/input.c) */
extern s32 inputMenuPointer(f32 *u, f32 *v);
int gevrVrScreenPointer(float *u, float *v) { return inputMenuPointer(u, v); }
#elif defined(GEVR_FLAT)
/* Android phones: no mouse, a finger on a menu (flat_touch.cpp) */
extern s32 inputTouchMenuPointer(f32 *u, f32 *v);
int gevrVrScreenPointer(float *u, float *v) { return inputTouchMenuPointer(u, v); }
#else
int gevrVrScreenPointer(float *u, float *v) { (void)u; (void)v; return 0; }
#endif
void gevrVrScreenPointerOwnCursor(void) {}
void gevrVrCameraWorld(const float position[3], const float look[3], const float up[3]) { (void)position; (void)look; (void)up; }
void gevrVrLocomotionSnapshot(const float position[3], const float tracking[3], float yaw, uint64_t sequence)
{
	(void)position; (void)tracking; (void)yaw; (void)sequence;
}
void gevrVrLocomotionCollision(const float step[3], const float requested[3], const float actual[3])
{
	(void)step; (void)requested; (void)actual;
}
void gevrVrLocomotionResetReason(GevrLocomotionResetReason reason) { (void)reason; }
/*
 * Show stats in a flat game (PC, phone, tablet): the headset's readout
 * (vr_openxr.cpp) without the XR lines - the build, the game's tick and frame
 * rates, the worst gap between frames and the CPU time per frame
 * (gevr_engine_shim.c). Called once a drawn frame while the readout is on;
 * the numbers change once a second. It was empty here, so a phone showed an
 * empty box (user, 2026-11-09).
 */
static unsigned s_flatStatSim;
void gevrVrStatsSimulation(unsigned ticks) { s_flatStatSim += ticks; }
extern const char gevrBuildId[];   /* generated, port/cmake/buildid.cmake */
extern const char *gevrPerfText(void);   /* gevr_engine_shim.c: CPU time per frame */
const char *gevrVrStatsText(void)
{
	static char text[512];
	static long long since, last;
	static unsigned frames;
	static double worstMs;
	const long long now = gevrFlatNowNs();
	if (last) {
		const double gap = (now - last) / 1e6;
		if (gap > worstMs && gap < 1000.0) worstMs = gap;   /* not a pause or the background */
	}
	last = now;
#ifndef GEVR_HEADLESS
	flatStatsNotePresent(now);
#endif
	frames++;
	if (!since) since = now;
	if (now - since >= 1000000000ll || !text[0]) {
		const double el = (now - since) / 1e9;
		char build[16];
		snprintf(build, sizeof(build), "%s", gevrBuildId);
		for (char *c = build; *c; c++) {
			if (*c == ' ') { *c = 0; break; }
		}
		const char *perf = gevrPerfText();
#ifndef GEVR_HEADLESS
		if (s_flatStatRedraw > 0) {
			const double presentFps = el > 0.0 ? (frames + s_flatStatRedraw) / el : 0.0;
			snprintf(text, sizeof(text),
			         "BUILD %s\nSIM %.0f HZ  RENDER %.0f FPS\nGAME %.0f  REDRAW %.0f/S  DISPLAY %d HZ\nWORST GAP %.1f MS%s%s",
			         build, el > 0.0 ? s_flatStatSim / el : 0.0, presentFps,
			         el > 0.0 ? frames / el : 0.0, el > 0.0 ? s_flatStatRedraw / el : 0.0,
			         flatScreenHz(), s_flatStatWorstPresentMs,
			         perf && perf[0] ? "\n" : "", perf ? perf : "");
			s_flatStatRedraw = 0;
			s_flatStatWorstPresentMs = 0.0;
		} else
#endif
		snprintf(text, sizeof(text), "BUILD %s\nSIM %.0f HZ  RENDER %.0f FPS\nWORST RENDER GAP %.1f MS%s%s",
		         build, el > 0.0 ? s_flatStatSim / el : 0.0, el > 0.0 ? frames / el : 0.0, worstMs,
		         perf && perf[0] ? "\n" : "", perf ? perf : "");
		since = now;
		frames = 0;
		s_flatStatSim = 0;
		worstMs = 0.0;
	}
	return text;
}

/* --- Controllers: none ---------------------------------------------------- */

bool get_button_state(int hand_index, const char *button_name) { (void)hand_index; (void)button_name; return false; }
float get_analog_value(int hand_index, const char *input_name) { (void)hand_index; (void)input_name; return 0.0f; }
bool get_2d_input(int hand_index, const char *input_name, XrVector2f *value)
{
	(void)hand_index; (void)input_name;
	if (value) value->x = value->y = 0.0f;
	return false;
}
const char *gevrTouchProfileName(void) { return ""; }
int gevrTouchPadState(int phys, float *trigger, float *grip, float *stickx, float *sticky, int *buttons)
{
	(void)phys; (void)trigger; (void)grip; (void)stickx; (void)sticky; (void)buttons;
	return 0;
}
#ifndef GEVR_FLAT   /* the flat game has the panel (port/src/input.c); the server has none */
int gevrNativePauseOpen(void) { return 0; }
#endif

/* --- Haptics: none -------------------------------------------------------- */

XrResult trigger_haptic_vibration_c(int hand_index, float amplitude, float duration)
{
	(void)hand_index; (void)amplitude; (void)duration;
	return XR_SUCCESS;
}
XrResult trigger_haptic_vibration_freq_c(int hand_index, float amplitude, float duration, float frequency)
{
	(void)hand_index; (void)amplitude; (void)duration; (void)frequency;
	return XR_SUCCESS;
}
XrResult stop_haptic_vibration_c(int hand_index) { (void)hand_index; return XR_SUCCESS; }
int vr_haptics_ready(void) { return 0; }
#ifdef GEVR_HEADLESS
/* The server has no pads. The flat games link port/vr/vr_haptics.cpp: a pad's
 * rumble takes its strength and length from that per-gun table
 * (input.c gevrRumbleGunfire, gevrRumbleDamage), and these zeros stopped
 * every pulse before it reached the pad on iOS, Apple TV, the phone and the
 * PC flat game (#268). */
void vrHapticsInit(void) { }
void vrHapticsDumpCTable(void) { }
int vrHapticsLoadLine(const char *key, const char *val) { (void)key; (void)val; return 0; }
void vrHapticsSaveIni(void *file_handle) { (void)file_handle; }
void vrHapticsGetRumble(int id, float *out_amplitude, float *out_duration, float *out_frequency)
{
	(void)id;
	if (out_amplitude) *out_amplitude = 0.0f;
	if (out_duration) *out_duration = 0.0f;
	if (out_frequency) *out_frequency = 0.0f;
}
#endif
void vrRecoilKick(int gunhand, int recoilClass, float strength) { (void)gunhand; (void)recoilClass; (void)strength; }

