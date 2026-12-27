"""Screen shape (4:3 or 16:9) holds for all the headset's 2D screen shows (owner, 2026-12-27: the
loading screens stayed 4:3 between 16:9 menus and cutscenes, so the screen grew for every load).

  a. port/vr/gevr_loading.cpp as it is, over a small fake SDL and GL: each loading picture has the
     game's shape (fast3d's own gevr_screen_shape_aspect), from the boot's first, before the
     session has read the settings, and all it draws is inside it. A flat game's stays 16:9.
  b. src/game/lv.c, the view's shape cut from lvlRender: a cutscene's first frame out of stereo
     play has the screen's, though the tick shaped the view for the eyes.
Mutation: a fixed picture height, the settings read after the paint, or lvlRender without its
else, and it fails.
"""
import re
import shutil
import subprocess
import tempfile
from pathlib import Path

root = Path(__file__).resolve().parents[2]
read = lambda path: (root / path).read_text(encoding='utf-8')


def cut(text, start, end):
    at = text.index(start)
    return text[at:text.index(end, at) + len(end)]


loading, fast3d, lv = read('port/vr/gevr_loading.cpp'), read('port/fast3d/gfx_pc.cpp'), read('src/game/lv.c')
SDL = '''#pragma once
#include <stdint.h>
#include <string.h>
typedef uint32_t Uint32; typedef unsigned long SDL_threadID;
struct SDL_RWops; struct SDL_sem; struct SDL_Thread;
extern Uint32 g_ticks;
inline Uint32 SDL_GetTicks() { return g_ticks += 5; }
inline void SDL_Delay(Uint32 ms) { g_ticks += ms; }
inline void SDL_PumpEvents() {}
inline SDL_threadID SDL_ThreadID() { return 1; }
inline const char *SDL_GetError() { return ""; }
inline SDL_RWops *SDL_RWFromFile(const char *, const char *) { return (SDL_RWops *)1; }
inline size_t SDL_RWread(SDL_RWops *, void *, size_t, size_t n) { return n; }
inline void SDL_RWclose(SDL_RWops *) {}
inline SDL_sem *SDL_CreateSemaphore(int) { return (SDL_sem *)1; }
inline void SDL_DestroySemaphore(SDL_sem *) {}
inline void SDL_SemPost(SDL_sem *) {}
inline int SDL_SemWaitTimeout(SDL_sem *, Uint32) { return 0; }
inline SDL_Thread *SDL_CreateThreadWithStackSize(int (*)(void *), const char *, size_t, void *) { return nullptr; }
inline void SDL_WaitThread(SDL_Thread *, int *) {}
'''
own = {'glScissor', 'glClear', 'glBlitFramebuffer', 'glEnable', 'glDisable', 'glCheckFramebufferStatus', 'glGenFramebuffers'}
GL = '''#pragma once
typedef unsigned GLuint; typedef unsigned char GLboolean; typedef int GLint; typedef float GLfloat;
enum { GL_NONE_YET, %s };
void glScissor(int, int, int, int); void glClear(int); void glEnable(int); void glDisable(int);
void glBlitFramebuffer(int, int, int, int, int, int, int, int, int, int);
inline int glCheckFramebufferStatus(int) { return GL_FRAMEBUFFER_COMPLETE; }
inline void glGenFramebuffers(int, GLuint *id) { static GLuint n; *id = ++n; }
''' % ', '.join(sorted(set(re.findall(r'\bGL_[A-Z]\w+', loading)))) + ''.join(
    f'template <class... T> int {c}(T...) {{ return 0; }}\n' for c in sorted(set(re.findall(r'\bgl[A-Z]\w+(?=\()', loading)) - own))
native = (read('port/tests/screen_shape_native.cpp')
          .replace('/* SHAPE */', cut(fast3d, 'extern "C" float gevr_screen_shape_aspect(void)', '\n}\n'))
          .replace('/* VIEW */', cut(lv, 'extern float portNativeAspect(void);\n            if (gevrViewsBySeat())',
                                     'viSetAspect(g_CurrentPlayer->aspect);').replace('#endif', '').replace('extern ', '//')))

with tempfile.TemporaryDirectory(prefix='gevr-screen-shape-') as temp:
    fake = Path(temp) / 'fake'
    (fake / 'GLES3').mkdir(parents=True)
    (fake / 'SDL.h').write_text(SDL, encoding='utf-8')
    (fake / 'GLES3/gl3.h').write_text(GL, encoding='utf-8')
    main = Path(temp) / 'screen_shape.cpp'
    main.write_text(native, encoding='utf-8')
    for name, defines in (('headset', []), ('flat', ['-DGEVR_FLAT'])):
        exe = Path(temp) / f'{name}.exe'
        subprocess.run([shutil.which('g++') or 'g++', '-std=c++17', '-O1', '-DGEVR_GLES', *defines, f'-I{fake}', '-Iport/vr',
                        '-Iport/include', str(main), 'port/vr/gevr_loading.cpp', '-o', str(exe)], cwd=root, check=True)
        subprocess.run([str(exe)], cwd=root, check=True)
