"""The flat games' panel with a gamepad (owner, 2026-12-26, on the Apple TV): the left stick moves a
crosshair that points, clicks, drags sliders and scrolls; the d-pad steps the focus as before.

Plays port/flat/window/flat_launcher.cpp as it is, compiled against a small fake SDL and GL.
Then the folder's pages of rows (port/src/input.c inputStickMenuPush and inputStickMenuPointer, as
they are): the stick has GoldenEye's crosshair there, the d-pad the rows.
Mutation: let the stick press the d-pad keys again, or A reach both the crosshair and the focus, and it fails.
"""
import re
import shutil
import subprocess
import tempfile
from pathlib import Path

root = Path(__file__).resolve().parents[2]
source = (root / 'port/flat/window/flat_launcher.cpp').read_text(encoding='utf-8')
buttons = ['A', 'B', 'X', 'Y', 'BACK', 'GUIDE', 'START', 'LEFTSTICK', 'RIGHTSTICK', 'LEFTSHOULDER', 'RIGHTSHOULDER',
           'DPAD_UP', 'DPAD_DOWN', 'DPAD_LEFT', 'DPAD_RIGHT']
SDL = '''#pragma once
#include <stdint.h>
typedef uint8_t Uint8; typedef uint32_t Uint32;
#define SDLCALL
struct SDL_Window; struct SDL_GameController;
enum SDL_GameControllerButton { %s, FAKE_BUTTONS };
enum SDL_GameControllerAxis { SDL_CONTROLLER_AXIS_LEFTX, SDL_CONTROLLER_AXIS_LEFTY, SDL_CONTROLLER_AXIS_RIGHTX, SDL_CONTROLLER_AXIS_RIGHTY };
enum SDL_Scancode { FAKE_NO_KEY, %s, FAKE_KEYS };
struct FakePad { int button[FAKE_BUTTONS]; short axis[6]; };
extern FakePad g_fakePad; extern int g_fakeMouse[3];
extern SDL_Window *wnd;
enum { SDL_QUIT = 1, SDL_MOUSEWHEEL, SDL_KEYDOWN, SDL_MOUSEBUTTONDOWN, SDL_MOUSEBUTTONUP };
enum { SDL_BUTTON_LEFT = 1, SDL_BUTTON_RIGHT = 3, SDL_BUTTON_LMASK = 1, SDL_BUTTON_RMASK = 4 };
struct SDL_Event { int type; struct { int y; } wheel; struct { Uint8 button; int x, y; } button; };
inline int SDL_PollEvent(SDL_Event *) { return 0; }
inline Uint32 SDL_GetMouseState(int *x, int *y) { *x = g_fakeMouse[0]; *y = g_fakeMouse[1]; return g_fakeMouse[2]; }
inline void SDL_GetWindowSize(SDL_Window *, int *w, int *h) { *w = 1280; *h = 960; }
inline void SDL_GL_GetDrawableSize(SDL_Window *, int *w, int *h) { *w = 1280; *h = 960; }
inline SDL_Window *SDL_GetMouseFocus() { return wnd; }
inline SDL_Window *SDL_GetKeyboardFocus() { return wnd; }
inline const Uint8 *SDL_GetKeyboardState(int *) { static Uint8 keys[FAKE_KEYS]; return keys; }
inline int SDL_NumJoysticks() { return 1; }
inline bool SDL_IsGameController(int) { return true; }
inline int SDL_JoystickGetDeviceInstanceID(int i) { return i; }
inline SDL_GameController *SDL_GameControllerFromInstanceID(int) { return (SDL_GameController *)&g_fakePad; }
inline SDL_GameController *SDL_GameControllerOpen(int) { return (SDL_GameController *)&g_fakePad; }
inline void SDL_GameControllerClose(SDL_GameController *) {}
inline Uint8 SDL_GameControllerGetButton(SDL_GameController *, SDL_GameControllerButton b) { return (Uint8)g_fakePad.button[b]; }
inline short SDL_GameControllerGetAxis(SDL_GameController *, SDL_GameControllerAxis a) { return g_fakePad.axis[a]; }
inline void SDL_AddEventWatch(int (*)(void *, SDL_Event *), void *) {}
inline void SDL_DelEventWatch(int (*)(void *, SDL_Event *), void *) {}
''' % (', '.join('SDL_CONTROLLER_BUTTON_' + b for b in buttons), ', '.join(sorted(set(re.findall(r'\bSDL_SCANCODE_\w+', source)))))
calls = sorted(set(re.findall(r'\bgl[A-Z]\w+(?=\()', source)))
GL = '''#pragma once
typedef unsigned GLuint; typedef unsigned char GLboolean; typedef int GLint;
enum { %s };
''' % ', '.join(sorted(set(re.findall(r'\bGL_[A-Z]\w+', source)))) + ''.join(
    f'template <class... T> int {c}(T...) {{ return 0; }}\n' for c in calls)

with tempfile.TemporaryDirectory(prefix='gevr-stick-pointer-') as temp:
    fake = Path(temp) / 'fake'
    (fake / 'GLES3').mkdir(parents=True)
    (fake / 'SDL.h').write_text(SDL, encoding='utf-8')
    (fake / 'GLES3/gl3.h').write_text(GL, encoding='utf-8')
    exe = Path(temp) / 'stick_pointer.exe'
    args = [shutil.which('g++') or 'g++', '-std=c++17', '-O1', '-DGEVR_FLAT', '-DGEVR_GLES', '-DGEVR_MOBILE', '-D_LANGUAGE_C', '-I' + str(fake),
            '-Iport/vr/imgui', '-Iinclude', 'port/tests/stick_pointer_native.cpp', 'port/flat/window/flat_launcher.cpp']
    args += ['port/vr/imgui/' + s for s in ('imgui.cpp', 'imgui_draw.cpp', 'imgui_tables.cpp', 'imgui_widgets.cpp')]
    subprocess.run(args + ['-o', str(exe)], cwd=root, check=True)
    subprocess.run([str(exe)], cwd=root, check=True)

FOLDER = r'''
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
typedef int32_t s32; typedef float f32; typedef uint64_t u64;
typedef struct { int dpad[4]; int rightStick; } SDL_GameController;
enum { SDL_CONTROLLER_AXIS_RIGHTX, SDL_CONTROLLER_BUTTON_DPAD_LEFT = 0, SDL_CONTROLLER_BUTTON_DPAD_RIGHT, SDL_CONTROLLER_BUTTON_DPAD_UP, SDL_CONTROLLER_BUTTON_DPAD_DOWN };
enum { LEVELID_TITLE = 90 };
static s32 stage = LEVELID_TITLE, points = 1, panel, active;
static u64 now = 1000000;
static int SDL_GameControllerHasAxis(SDL_GameController *p, int a) { (void)a; return p->rightStick; }
static int SDL_GameControllerGetButton(SDL_GameController *p, int b) { return p->dpad[b]; }
static u64 sysGetMicroseconds(void) { return now; }
static s32 bossGetStageNum(void) { return stage; }
static s32 gevrNativePauseOpen(void) { return panel; }
static void gevrMenuActivity(void) { active++; }
s32 gevrOnlineFolderPoints(void) { return points; }
void flatPictureRect(f32 *x, f32 *y, f32 *w, f32 *h) { *x = *y = 0.0f; *w = 1600.0f; *h = 900.0f; }
%s
static s32 failures;
static void check(int ok, const char *what) { printf("%%s %%s\n", ok ? "PASS" : "FAIL", what); failures += !ok; }
static void push(SDL_GameController *p, f32 x, f32 y, int frames) { while (frames--) { now += 16667; inputStickMenuPush(p, x, y); } }
int main(void)
{
    SDL_GameController pad = { { 0 }, 1 };
    f32 u = -1.0f, v = -1.0f, was;

    check(inputStickMenuPush(&pad, 0.0f, 0.0f) && !inputStickMenuPointer(0, &u, &v), "folder: a stick at rest points nowhere");
    push(&pad, 1.0f, 0.0f, 12);
    check(inputStickMenuPointer(0, &u, &v) == 2 && u > 0.55f && u < 0.8f && v == 0.5f && active, "folder: pushed right, the crosshair is out and moves right");
    was = u;
    push(&pad, 0.0f, 1.0f, 12);
    check(inputStickMenuPointer(0, &u, &v) == 2 && v < 0.3f && u == was, "folder: pushed up, it moves up, as far on the screen for the push");
    check(inputStickMenuPointer(0, &u, &v) == 1, "folder: let go, it stays where it is, not moving");
    push(&pad, -0.3f, 0.0f, 12);
    inputStickMenuPointer(0, &u, &v);
    check(u < was && was - u < 0.03f, "folder: a light push moves it a little");
    push(&pad, 1.0f, -1.0f, 300);
    inputStickMenuPointer(0, &u, &v);
    check(u == 1.0f && v == 1.0f, "folder: it stops at the picture's edge");
    pad.dpad[SDL_CONTROLLER_BUTTON_DPAD_DOWN] = 1;
    check(inputStickMenuPush(&pad, 0.0f, 0.0f) && !inputStickMenuPointer(0, &u, &v), "folder: the d-pad puts it away and has the rows");
    pad.dpad[SDL_CONTROLLER_BUTTON_DPAD_DOWN] = 0;
    push(&pad, 1.0f, 0.0f, 3);
    u = 0.2f;
    check(inputStickMenuPointer(2, &u, &v) == 2 && u == 0.2f && !inputStickMenuPointer(0, &u, &v), "folder: the mouse or a finger moved takes over");
    push(&pad, 1.0f, 0.0f, 3);
    panel = 1;
    check(!inputStickMenuPush(&pad, 1.0f, 0.0f) && !inputStickMenuPointer(0, &u, &v), "folder: none under the panel, which has its own");
    panel = points = 0;
    check(!inputStickMenuPush(&pad, 1.0f, 0.0f), "folder: elsewhere the stick is the game's");
    points = 1; pad.rightStick = 0;
    check(!inputStickMenuPush(&pad, 1.0f, 0.0f) && !inputStickMenuPointer(0, &u, &v), "folder: the Siri Remote's ring steps the rows");
    return failures != 0;
}
'''
text = (root / 'port/src/input.c').read_bytes().decode('utf-8').replace('\r\n', '\n')
begin = text.index('static struct { s32 on, moved; f32 u, v; u64 at; } s_stickMenu')
own = text[begin:text.index('static void inputFlatPadSticks(', begin)]
with tempfile.TemporaryDirectory(prefix='gevr-stick-folder-') as temp:
    code, exe = Path(temp) / 'folder.c', Path(temp) / 'folder.exe'
    code.write_text(FOLDER % own, encoding='utf-8')
    subprocess.run([shutil.which('gcc') or 'gcc', '-std=gnu11', '-O1', str(code), '-lm', '-o', str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
