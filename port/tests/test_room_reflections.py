"""A room's glass reflects the world, not the head, in stereo (gfx_pc.cpp gevr_reflect_mv).

Issue #30 keyed stereo reflections to the body's axes, handed to fast3d in VIEW space
(bondview2.c gevrReflectionAxisToView) so the camera in the modelview cancels. Props carry
the camera in their modelview; the level's rooms take it in the projection instead (bg.c
field_10E0: camera x projection), so their glass twisted with the head. Owner, 2026-12-10,
Facility's windows in the Diorama: "It moves like it's pinned to my head movement... If I
turn my head it twists or rotates to match... just like the truck and guardhouse on Dam were
before in VR mode".

The real fast3d functions, cut from gfx_pc.cpp, with the real axis conversion
(gevr_surface_math.h): for 400 camera poses, the world axes reach a prop's and a room's model
space the same whatever the camera; a flat screen (no stereo) keeps the plain modelview.
"""
from pathlib import Path
import random
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
GFX = (ROOT / "port/fast3d/gfx_pc.cpp").read_text(encoding="utf-8", errors="replace")
VIEW = (ROOT / "src/game/bondview2.c").read_text(encoding="utf-8", errors="replace")


def function(source, signature):
    start = source.index(signature)
    opening = source.index("{", start)
    depth, end = 1, opening + 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]


def main():
    failed = []

    def check(label, ok, detail=""):
        print(("PASS " if ok else "FAIL ") + label + (f" ({detail})" if detail else ""), flush=True)
        if not ok:
            failed.append(label)

    parts = [
        function(GFX, "static void gfx_normalize_vector(float v[3])"),
        function(GFX, "static void gfx_transposed_matrix_mul(float res[3]"),
        function(GFX, "static void gfx_matrix_mul(float res[4][4], const float a[4][4], const float b[4][4]) {"),
        "static bool s_gevrReflectWorld; static bool s_gevrProjCamera; static bool s_gevrHavePlainProj;\n"
        "static float s_gevrPlainProj[4][4]; static float s_gevrProjCameraMtx[4][4];",
        function(GFX, 'extern "C" void gfx_set_reflect_world(int on)'),
        function(GFX, "static bool gevr_proj_is_plain("),
        function(GFX, "static bool gevr_mat4_invert("),
        function(GFX, "static void gevr_reflect_note_projection("),
        function(GFX, "static const float (*gevr_reflect_mv("),
        function(GFX, "static void calculate_lookat_dir("),
    ]
    rng = random.Random(30)
    poses = [(rng.uniform(-3.1, 3.1), rng.uniform(-1.4, 1.4), rng.uniform(-0.6, 0.6),
              rng.uniform(-900, 900), rng.uniform(-200, 400), rng.uniform(-900, 900)) for _ in range(400)]
    pose_rows = ",\n".join("{%r,%r,%r,%r,%r,%r}" % p for p in poses)
    program = r"""
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <stdint.h>
typedef struct { uint8_t col[3]; char pad1; uint8_t colc[3]; char pad2; int8_t dir[3]; char pad3; } Light_t;
static struct { float modelview_matrix_stack[11][4][4]; int modelview_matrix_stack_size; bool lights_changed; } rsp;
#include "gevr_surface_math.h"
""" + "\n".join(parts) + r"""
static void rot(float yaw, float pitch, float roll, float r[3][3]) {
    /* yaw about y, pitch about x, roll about z: columns are the camera's right, up, back in the world */
    const float cy = cosf(yaw), sy = sinf(yaw), cp = cosf(pitch), sp = sinf(pitch), cr = cosf(roll), sr = sinf(roll);
    const float Y[3][3] = {{cy,0,sy},{0,1,0},{-sy,0,cy}}, X[3][3] = {{1,0,0},{0,cp,-sp},{0,sp,cp}}, Z[3][3] = {{cr,-sr,0},{sr,cr,0},{0,0,1}};
    float t[3][3];
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) t[i][j] = Y[i][0]*X[0][j] + Y[i][1]*X[1][j] + Y[i][2]*X[2][j];
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) r[i][j] = t[i][0]*Z[0][j] + t[i][1]*Z[1][j] + t[i][2]*Z[2][j];
}
static const float POSES[][6] = {
""" + pose_rows + r"""
};
static float dot3(const float a[3], const float b[3]) { return a[0]*b[0] + a[1]*b[1] + a[2]*b[2]; }
int main(void) {
    int fails = 0;
    /* the room's own matrix: GoldenEye's 1/10 scale, a half turn, a shift (as logged on Facility) */
    const float room[4][4] = {{-0.1f,0,0,0},{0,0.1f,0,0},{0,0,-0.1f,0},{12.0f,-3.0f,40.0f,1}};
    /* a prop's model matrix */
    float model[4][4] = {{0}}; { float r[3][3]; rot(0.7f, 0.2f, 0.1f, r);
        for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) model[i][j] = r[j][i] * 0.1f; model[3][0] = 5; model[3][1] = 2; model[3][2] = -7; model[3][3] = 1; }
    /* a plain perspective (an eye's asymmetric frustum), row-vector convention */
    const float Pp[4][4] = {{1.1f,0,0,0},{0,1.3f,0,0},{0.05f,-0.02f,-1.002f,-1},{0,0,-2.0f,0}};
    /* the body's world axes, as guLookAtReflect leaves them (here: a yaw of 40 degrees) */
    const float a = 40.0f * 3.14159265f / 180.0f;
    const float W[2][3] = {{cosf(a), 0, sinf(a)}, {0, 1, 0}};
    float worstRoom = 0, worstProp = 0, worstOld = 0;
    gfx_set_reflect_world(1);
    for (unsigned n = 0; n < sizeof(POSES) / sizeof(POSES[0]); n++) {
        float r[3][3]; rot(POSES[n][0], POSES[n][1], POSES[n][2], r);
        /* the camera (world -> view, row vectors): rotation R^T, then the shift */
        float C[4][4] = {{0}};
        for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) C[i][j] = r[i][j];
        for (int j = 0; j < 3; j++) C[3][j] = -(POSES[n][3]*r[0][j] + POSES[n][4]*r[1][j] + POSES[n][5]*r[2][j]);
        C[3][3] = 1;
        float Pc[4][4]; gfx_matrix_mul(Pc, C, Pp);
        for (int ax = 0; ax < 2; ax++) {
            Light_t l; memset(&l, 0, sizeof(l));
            for (int k = 0; k < 3; k++) l.dir[k] = (int8_t) lrintf(W[ax][k] * 127.0f);
            gevrReflectionAxisToView(l.dir, C);   /* bondview2.c: the body's axes into view space */
            float want[3], got[3];
            /* a room: the camera in the projection, the room's own matrix in the modelview */
            gevr_reflect_note_projection(Pp);
            gevr_reflect_note_projection(Pc);
            memcpy(rsp.modelview_matrix_stack[0], room, sizeof(room)); rsp.modelview_matrix_stack_size = 1;
            calculate_lookat_dir(&l, got);
            gfx_transposed_matrix_mul(want, W[ax], room); gfx_normalize_vector(want);
            float e = 1.0f - dot3(got, want); if (e > worstRoom) worstRoom = e;
            /* what the plain modelview gives the room (the head-tracked glass) */
            { float old[3]; const float ld[3] = { l.dir[0] / 127.f, l.dir[1] / 127.f, l.dir[2] / 127.f };
              gfx_transposed_matrix_mul(old, ld, room); gfx_normalize_vector(old);
              float eo = 1.0f - dot3(old, want); if (eo > worstOld) worstOld = eo; }
            /* a prop: the plain projection, the camera in its modelview */
            gevr_reflect_note_projection(Pp);
            gfx_matrix_mul(rsp.modelview_matrix_stack[0], model, C);
            calculate_lookat_dir(&l, got);
            gfx_transposed_matrix_mul(want, W[ax], model); gfx_normalize_vector(want);
            e = 1.0f - dot3(got, want); if (e > worstProp) worstProp = e;
        }
    }
    printf("worst 1-cos: room %.6f, prop %.6f, plain modelview on a room %.4f\n", worstRoom, worstProp, worstOld);
    if (!(worstRoom < 2e-4f)) { printf("FAIL: a room's glass turns with the camera\n"); fails++; }
    if (!(worstProp < 2e-4f)) { printf("FAIL: a prop's glass turns with the camera\n"); fails++; }
    if (!(worstOld > 0.1f)) { printf("FAIL: the poses never turn the camera (the check proves nothing)\n"); fails++; }
    /* a flat screen keeps GoldenEye's own reflection: the plain modelview */
    gfx_set_reflect_world(0);
    gevr_reflect_note_projection(Pp);
    { float C[4][4] = {{0,0,1,0},{0,1,0,0},{-1,0,0,0},{0,0,0,1}}; float Pc[4][4]; gfx_matrix_mul(Pc, C, Pp); gevr_reflect_note_projection(Pc); }
    memcpy(rsp.modelview_matrix_stack[0], room, sizeof(room));
    { float tmp[4][4]; if (gevr_reflect_mv(tmp) != (const float (*)[4]) rsp.modelview_matrix_stack[0]) { printf("FAIL: a flat screen's reflection changed\n"); fails++; } }
    return fails;
}
"""
    temp = Path(tempfile.mkdtemp(prefix="gevr-room-reflect-"))
    try:
        source, exe = temp / "reflect.cpp", temp / "reflect.exe"
        source.write_text(program, encoding="utf-8")
        compiler = shutil.which("g++") or "g++"
        built = subprocess.run([compiler, "-std=gnu++17", "-O2", "-I", str(ROOT / "port/include"), str(source), "-o", str(exe)],
                               capture_output=True, text=True)
        if built.returncode:
            print(built.stdout + built.stderr)
        check("the native check builds", built.returncode == 0)
        if built.returncode == 0:
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            print(run.stdout, end="")
            check("rooms and props: the stereo reflection stays with the world whatever the camera", run.returncode == 0)
    finally:
        shutil.rmtree(temp, ignore_errors=True)

    # every texgen path takes it: the CPU vertex path and the Bean reflection frame
    check("the lookat coefficients go through the camera-aware modelview",
          GFX.count("calculate_lookat_dir(&rsp.lookat[0], rsp.current_lookat_coeffs[0])") == 1
          and "calculate_normal_dir(&rsp.lookat" not in GFX)
    frame = function(GFX, "static void gevr_reflect_frame(float f[4][3])")
    check("the Bean reflection frame (right, up, back, eye) uses it too", "gevr_reflect_mv(" in frame
          and "rsp.modelview_matrix_stack" not in frame)
    matrix = function(GFX, "static void gfx_sp_matrix(uint8_t parameters")
    check("every projection load is noted", "gevr_reflect_note_projection(rsp.P_matrix)" in matrix)
    camera = function(VIEW, "void bondviewUpdateCameraMatrices(coord3d* cam_pos")
    check("the game says when the stereo reflection is in use",
          re.search(r"gfx_set_reflect_world\(g_gevrStereo != 0\)", camera) is not None)
    print("FAIL" if failed else "PASS: room glass reflects the world, not the head")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
