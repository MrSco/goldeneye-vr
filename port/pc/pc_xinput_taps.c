/*
 * An Xbox pad's quick trigger pulls on Windows (port/src/input.c inputPadTap).
 *
 * SDL gets such a pad's buttons as the system's messages, every press of them, but its triggers
 * from XInput, asked once a frame: a pull that began and ended inside a stutter (a slow drive,
 * a busy frame) was never seen, and the gun did not fire (2026-12-27). So a thread of its own
 * asks XInput 250 times a second while such a pad is in use, and tells the game which triggers
 * went down since it last asked. It can say nothing false of a trigger SDL sees too: the game
 * takes both as one press (held, or tapped since the last poll).
 */
#include <SDL.h>
#include <stdio.h>
#include <PR/ultratypes.h>
#include "system.h"

/*
 * What the thread knows of a trigger: down as it last asked, and pulls the game has not taken.
 * value and fire: how far it is pulled and where it fires, of 255. (test_pad_taps.py)
 */
static s32 xinputTapStep(u8 *down, s32 value, s32 fire)
{
	const u8 was = *down;

	*down = value > fire;
	return *down && !was;
}

#if defined(_WIN32) && !defined(GEVR_HEADLESS) && !defined(GEVR_XINPUT_TAPS_TEST)
#include <windows.h>
#include <xinput.h>

#define USERS 4
#define ASK_MS 4

static SDL_atomic_t s_fire[USERS][2];   /* where each trigger fires, of 255, +1; 0: nobody plays this one */
static SDL_atomic_t s_pulls[USERS];     /* a bit a trigger */
static DWORD (WINAPI *s_getState)(DWORD user, XINPUT_STATE *state);

static int SDLCALL xinputTapThread(void *arg)
{
	u8 down[USERS][2] = { 0 };

	(void)arg;
	for (;;) {
		s32 any = 0;
		for (s32 u = 0; u < USERS; u++) {
			XINPUT_STATE state;
			s32 bits = 0;
			if (!SDL_AtomicGet(&s_fire[u][0])) {   /* asking for a pad that is not there is slow */
				down[u][0] = down[u][1] = 0;
				continue;
			}
			any = 1;
			if (s_getState(u, &state) != ERROR_SUCCESS) memset(&state, 0, sizeof(state));
			if (xinputTapStep(&down[u][0], state.Gamepad.bLeftTrigger, SDL_AtomicGet(&s_fire[u][0]) - 1)) bits |= 1;
			if (xinputTapStep(&down[u][1], state.Gamepad.bRightTrigger, SDL_AtomicGet(&s_fire[u][1]) - 1)) bits |= 2;
			while (bits) {
				const int was = SDL_AtomicGet(&s_pulls[u]);
				if (SDL_AtomicCAS(&s_pulls[u], was, was | bits)) break;
			}
		}
		SDL_Delay(any ? ASK_MS : 100);
	}
	return 0;
}

/* The XInput pad SDL's joystick is, 0-3, or -1 */
static s32 xinputUser(SDL_Joystick *js)
{
	extern int gevrRawInputXInputUser(SDL_Joystick *joystick);   /* cmake/sdl2_pad_taps.cmake */
	const char *path = js ? SDL_JoystickPath(js) : NULL;
	int user = -1;

	if (!js) return -1;
	if (path && sscanf(path, "XInput#%d", &user) == 1) return user >= 0 && user < USERS ? user : -1;
	user = gevrRawInputXInputUser(js);
	return user >= 0 && user < USERS ? user : -1;
}

/*
 * Once a poll: pulls gets each pad's triggers that went down since the last one (1 left, 2
 * right). fire: where each fires, of 32767. A pad XInput does not know has none here: SDL
 * tells all of its presses.
 */
void pcXInputPulls(SDL_Joystick *const *js, const s32 (*fire)[2], s32 n, u32 *pulls)
{
	static s32 s_state;   /* 0: not started, 1: running, -1: no XInput */
	static SDL_JoystickID s_whose[USERS] = { -1, -1, -1, -1 };
	/* a window without the focus takes no pad, as SDL has it */
	const s32 ours = SDL_GetKeyboardFocus() != NULL || SDL_GetHintBoolean(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, SDL_FALSE);
	u32 used = 0;

	for (s32 i = 0; i < n; i++) {
		const s32 user = s_state < 0 ? -1 : xinputUser(js[i]);
		u32 bits;
		pulls[i] = 0;
		if (user < 0) continue;
		if (s_state == 0) {
			static const char *const dlls[] = { "xinput1_4.dll", "xinput1_3.dll", "xinput9_1_0.dll" };
			HMODULE dll = NULL;
			SDL_Thread *thread;
			for (s32 k = 0; k < 3 && !dll; k++) dll = LoadLibraryExA(dlls[k], NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
			*(FARPROC *)&s_getState = dll ? GetProcAddress(dll, "XInputGetState") : NULL;
			thread = s_getState ? SDL_CreateThread(xinputTapThread, "pad triggers", NULL) : NULL;
			s_state = thread ? 1 : -1;
			sysLogPrintf(LOG_NOTE, "input: an Xbox pad's quick trigger pulls are %s", thread ? "watched" : "not watched (no XInput)");
			if (!thread) continue;
			SDL_DetachThread(thread);
		}
		used |= 1u << user;
		SDL_AtomicSet(&s_fire[user][1], fire[i][1] * 255 / 32767 + 1);
		SDL_AtomicSet(&s_fire[user][0], fire[i][0] * 255 / 32767 + 1);
		bits = (u32)SDL_AtomicSet(&s_pulls[user], 0);
		/* another pad in this one's place: the pulls were the last one's */
		if (ours && s_whose[user] == SDL_JoystickInstanceID(js[i])) pulls[i] = bits;
		s_whose[user] = SDL_JoystickInstanceID(js[i]);
	}
	/* one that is gone is not watched on */
	for (s32 u = 0; u < USERS; u++) {
		if (used & (1u << u)) continue;
		SDL_AtomicSet(&s_fire[u][0], 0);
		s_whose[u] = -1;
	}
}
#endif
