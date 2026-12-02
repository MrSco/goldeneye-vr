"""The staged vertex ring (gfx_opengl.cpp, docs/high-refresh.md), the production
code run natively against a counting GL:

- a replay uploads its segment once a game frame, then only what each refresh
  appends (review of PR #394: the whole segment went up again every refresh,
  1.4-3 times a tick at 144-240 Hz, and once more for a second emulated eye);
- a GL without a mapped ring has no staged ring, and no ring memory, while no
  flat frame wants frames between ticks; only the Vision Pro keeps it always.
"""
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
gxx = shutil.which("g++") or "g++"


def extract(source, signature):
    match = re.search(re.escape(signature) + r"\s*\{", source)
    assert match, signature
    end, depth = match.end(), 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[match.start():end]


gl = (ROOT / "port/fast3d/gfx_opengl.cpp").read_text(encoding="utf-8")

# the init: only the Vision Pro makes the staged ring up front
init = extract(gl, "static void gfx_opengl_init(void)")
block = init[init.index("if (!s_pmPtr) {"):]
block = block[:block.index("\n        }\n") if "\n        }\n" in block else block.index("\r\n        }")]
assert "#ifdef GEVR_VISIONOS" in block and "malloc" in block[block.index("#ifdef GEVR_VISIONOS"):block.index("#else")], \
    "gfx_opengl_init: the staged ring is made up front only for the Vision Pro"
assert "malloc" not in block[block.index("#else"):], "gfx_opengl_init: no ring memory up front without the Vision Pro"

fixture = r'''
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
using GLuint = unsigned; using GLsizeiptr = long; using GLintptr = long; using GLenum = unsigned;
enum { GL_ARRAY_BUFFER = 1, GL_STREAM_DRAW = 2, LOG_NOTE = 0, LOG_WARNING = 1 };
#define GEVR_PM_SEGMENTS 3
static uint8_t *s_pmPtr;
static GLsizeiptr s_pmSegSize, s_pmOff;
static int s_pmSeg = -1;
static uint32_t s_pmFrame;
static bool s_stageRing, s_eyeReady;
static GLsizeiptr s_stageUsed[GEVR_PM_SEGMENTS], s_stageUploaded[GEVR_PM_SEGMENTS];
static GLuint opengl_vbo = 9;
static int s_eyeSeg = -1, s_scopeSeg = -1, s_replaySeg = -1;
static long sent, allocated, buffers, deleted;
static GLuint nextBuffer = 100;
static void glGenBuffers(int, GLuint *b) { *b = nextBuffer++; buffers++; }
static void glDeleteBuffers(int, const GLuint *) { deleted++; }
static void glBindBuffer(GLenum, GLuint) {}
static void glBufferData(GLenum, GLsizeiptr size, const void *data, GLenum) { allocated += size; if (data) sent += size; }
static void glBufferSubData(GLenum, GLintptr, GLsizeiptr size, const void *) { sent += size; }
static void sysLogPrintf(int, const char *, ...) {}
/* STATICS */
/* VBO */
/* WANT */
int main()
{
    const GLsizeiptr MB = 1 << 20;
    /* a GL without a mapped ring: nothing until a flat frame wants frames between ticks */
    s_stageSegment = 16 * MB;
    gfx_opengl_staged_ring_want(false);
    assert(s_pmPtr == nullptr && !s_stageRing);
    gfx_opengl_staged_ring_want(true);
    assert(s_pmPtr != nullptr && s_stageRing && s_pmSegSize == 16 * MB && s_pmSeg == -1);

    /* a game frame recorded 4 MB in segment 0; its refreshes append 100 KB each */
    s_pmSeg = 0;
    long frame = 4 * MB;
    sent = 0;
    gevr_ring_replay_vbo(0, frame);
    assert(sent == frame);
    for (int r = 1; r <= 3; r++) {
        gevr_ring_replay_vbo(0, frame + r * 100 * 1024);
        gevr_ring_replay_vbo(0, frame + r * 100 * 1024);   /* the second eye: nothing more */
    }
    assert(sent == frame + 3 * 100 * 1024);   /* once, then what was appended */
    /* the segment's next turn: up again from its start */
    s_stageUploaded[0] = s_stageUsed[0] = 0;
    sent = 0;
    gevr_ring_replay_vbo(0, 2 * MB);
    assert(sent == 2 * MB);
    /* a frame past the buffer: it grows by half again, the segment sent whole once */
    sent = 0;
    gevr_ring_replay_vbo(0, 9 * MB);
    assert(sent == 9 * MB && s_stageCap[0] >= 9 * MB && s_stageCap[0] <= 16 * MB);

    /* high refresh off again: no ring, no memory, nothing kept */
    s_eyeReady = true;
    gfx_opengl_staged_ring_want(false);
    assert(s_pmPtr == nullptr && !s_stageRing && !s_eyeReady && deleted >= 1 && s_stageCap[0] == 0);
    /* the Vision Pro's is never let go */
    s_stageAlways = true;
    s_stageRing = true;
    s_pmPtr = (uint8_t *)malloc(16);
    gfx_opengl_staged_ring_want(false);
    assert(s_pmPtr != nullptr && s_stageRing);
    std::puts("PASS: staged ring sends a frame once and then only each refresh's rewrite; made only while wanted");
    return 0;
}
'''
statics = gl[gl.index("static bool s_stageAlways;"):]
statics = statics[:statics.index("static GLsizeiptr s_stageCap[GEVR_PM_SEGMENTS];")] + \
    "static GLsizeiptr s_stageCap[GEVR_PM_SEGMENTS];\nstatic GLuint s_stageVbo[GEVR_PM_SEGMENTS];\n"
fixture = fixture.replace("/* STATICS */", statics)
fixture = fixture.replace("/* VBO */", extract(gl, "static GLuint gevr_ring_replay_vbo(int seg, GLsizeiptr need)"))
fixture = fixture.replace("/* WANT */", extract(gl, 'extern "C" void gfx_opengl_staged_ring_want(bool want)'))
with tempfile.TemporaryDirectory(prefix="gevr-staged-ring-") as temp:
    cpp, exe = Path(temp) / "staged.cpp", Path(temp) / "staged.exe"
    cpp.write_text(fixture, encoding="utf-8")
    subprocess.run([gxx, "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror", str(cpp), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
