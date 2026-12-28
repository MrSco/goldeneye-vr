"""The flat games' panel with a gamepad (owner, 2026-12-26, on the Apple TV): the left stick moves a
crosshair that points, clicks, drags sliders and scrolls; the d-pad steps the focus as before.

Plays port/flat/window/flat_launcher.cpp as it is, compiled against a small fake SDL and GL.
The game's own pages have GoldenEye's crosshair: test_menu_crosshair.py.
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
