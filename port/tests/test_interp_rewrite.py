"""A refresh's rewrite of what moved (gfx_opengl.cpp gevr_interp_rewrite,
docs/high-refresh.md), the production code run natively against stand-ins:

- once a refresh: a second eye (the Vision Pro's emulated multiview) or any pass
  drawing the same refresh again reads the rewrite already written, and a new
  recording or a new refresh writes anew;
- nothing at all when nothing moved this refresh;
- all or nothing: a segment that cannot hold every moved draw's copy leaves
  every draw as the game frame placed it (never a prop half moved), and says so.

Review of PR #394: the rewrite ran per eye and per pass, and a full segment
broke off mid-frame, so some props moved and others did not.
Optional argument: another gfx_opengl.cpp to test (the code before the fix).
"""
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
gxx = shutil.which("g++") or "g++"
source = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "port/fast3d/gfx_opengl.cpp"
gl = source.read_text(encoding="utf-8")

start = gl.index("static std::vector<GLint> s_interpFirst;")
end = gl.index("\n}\n", gl.index("static GLsizeiptr gevr_interp_rewrite(void)", start)) + 3
production = gl[start:end]
base = gl[gl.index("static inline GLsizeiptr gevr_pm_base(void)"):]
base = base[:base.index("\n")]

fixture = r'''
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
using GLint = int; using GLsizei = int; using GLsizeiptr = long;
enum { LOG_NOTE = 0, LOG_WARNING = 1 };
#define GEVR_PM_SEGMENTS 3
struct ShaderProgram { int num_floats; };
struct GevrEyeDraw {
    ShaderProgram *prg; GLsizei count; uint32_t mesh, volumetric, interp, interpFloat; uint8_t view;
};
static std::vector<GevrEyeDraw> s_eyeDraws;
static std::vector<uint16_t> s_interpSlots;
static std::vector<float> s_interpFloats;
static uint8_t *s_pmPtr;
static GLsizeiptr s_pmSegSize, s_pmOff, s_eyeNeed;
static int s_pmSeg = -1, s_eyeSeg = -1;
static bool s_stageRing, s_viewMode;
static GLsizeiptr s_stageUsed[GEVR_PM_SEGMENTS];
static uint32_t s_eyeRecGen;
static float s_eyeProj[16], s_viewProj[4][16];
/* the interpolator: slot 1 moves by +0.5 in x while anything moves, slot 0 is none */
static uint32_t serial; static unsigned moving;
static float fix[16];
static uint32_t gevrInterpRedrawSerial(void) { return serial; }
static unsigned gevrInterpRedrawMoving(void) { return moving; }
static const float *gevrInterpRedrawFix(uint16_t slot) { return slot == 1 && moving ? fix : nullptr; }
static int warnings;
static void sysLogPrintf(int level, const char *, ...) { warnings += level == LOG_WARNING; }
/* BASE */
/* PRODUCTION */
int main()
{
    const GLsizeiptr MB = 1 << 20;
    static ShaderProgram prg = { 4 };
    for (int i = 0; i < 16; i++) fix[i] = s_eyeProj[i] = (i % 5 == 0) ? 1.0f : 0.0f;
    fix[12] = 0.5f;
    s_pmSegSize = MB;
    s_pmPtr = (uint8_t *)calloc(3, MB);
    s_pmSeg = s_eyeSeg = 0;
    /* the game frame: two draws of three vertices, x = 1, w = 2 */
    for (int d = 0; d < 2; d++) {
        s_eyeDraws.push_back({ &prg, 3, 0, 0, (uint32_t)s_interpSlots.size() + 1, (uint32_t)s_interpFloats.size(), 0 });
        for (int v = 0; v < 3; v++) {
            s_interpSlots.push_back(d == 0 ? 1 : 0);   /* draw 0 moves, draw 1 stands */
            const float q[4] = { 1.0f, 0.0f, -1.0f, 2.0f };
            s_interpFloats.insert(s_interpFloats.end(), q, q + 4);
        }
    }
    const GLsizeiptr frame = 1000;
    s_pmOff = s_eyeNeed = frame;

    /* refresh 1: draw 0 is written moved after the frame, draw 1 kept */
    serial = 1; moving = 1;
    GLsizeiptr need = gevr_interp_rewrite();
    assert(s_interpFirst.size() == 2 && s_interpFirst[0] >= 0 && s_interpFirst[1] == -1);
    const float *out = (const float *)(s_pmPtr + (GLsizeiptr)s_interpFirst[0] * 16);
    assert(std::fabs(out[0] - 1.5f) < 1e-5f && std::fabs(out[3] - 2.0f) < 1e-5f);
    const GLsizeiptr after1 = s_pmOff;
    assert(after1 > frame && need == after1);

    /* the second eye, the same refresh: nothing written again, the same draws read */
    const GLint first0 = s_interpFirst[0];
    need = gevr_interp_rewrite();
    assert(s_pmOff == after1 && need == after1 && s_interpFirst[0] == first0);

    /* a new refresh writes anew, after the last */
    serial = 2;
    need = gevr_interp_rewrite();
    assert(s_pmOff > after1 && s_interpFirst[0] > first0);
    const GLsizeiptr after2 = s_pmOff;

    /* a new recording at the same serial (a tick drawn in between) writes anew */
    s_eyeRecGen++;
    gevr_interp_rewrite();
    assert(s_pmOff > after2);
    const GLsizeiptr after3 = s_pmOff;

    /* a refresh where nothing moved: nothing written, every draw as kept */
    serial = 3; moving = 0;
    need = gevr_interp_rewrite();
    assert(s_pmOff == after3 && need == s_eyeNeed && s_interpFirst[0] == -1 && s_interpFirst[1] == -1);

    /* both draws move, the segment holds one: neither is moved, and it is logged */
    for (size_t v = 3; v < 6; v++) s_interpSlots[v] = 1;
    serial = 4; moving = 1;
    s_pmOff = s_pmSegSize - 3 * 16 - 8;   /* room for the first's three vertices only */
    const GLsizeiptr full = s_pmOff;
    need = gevr_interp_rewrite();
    assert(s_interpFirst[0] == -1 && s_interpFirst[1] == -1);
    assert(s_pmOff == full && need == s_eyeNeed && warnings == 1);

    /* room again: both move */
    serial = 5; s_pmOff = frame;
    gevr_interp_rewrite();
    assert(s_interpFirst[0] >= 0 && s_interpFirst[1] > s_interpFirst[0]);
    std::puts("PASS: a refresh is rewritten once (both eyes read it), not when nothing moved, all or nothing when the segment is full");
    return 0;
}
'''
fixture = fixture.replace("/* BASE */", base).replace("/* PRODUCTION */", production)
with tempfile.TemporaryDirectory(prefix="gevr-interp-rewrite-") as temp:
    cpp, exe = Path(temp) / "rewrite.cpp", Path(temp) / "rewrite.exe"
    cpp.write_text(fixture, encoding="utf-8")
    subprocess.run([gxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function",
                    str(cpp), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
