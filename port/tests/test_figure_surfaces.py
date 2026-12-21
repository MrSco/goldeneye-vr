#!/usr/bin/env python3
"""What the Diorama's ragdoll figures land on besides the figures' house (owner, 2026-12-21:
"fallback to table, floor and palms only but either way also the map itself should provide a
surface for the ragdoll toy models to fall and be placed onto too").

gevr_house_figures.c's surfaces block, compiled here with the table, the palms and the ragdoll
stubbed:
a. each open palm is a thin box just under it, facing the palm's normal, in the house's rooms;
   a closed or absent palm has none.
b. the level shown on the table is a mesh of its floors in the house's world: the shown floors
   only (inside the table's circle, between the cutaway's bottom and the roof cut), never the
   house's own rooms.
c. the table sliding and turning moves the mesh rigidly (no remake); a change in what is shown
   (scale, Bond far off the middle) remakes it only once settled.
d. no Diorama, or no bodies: the surfaces go.
"""
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

HARNESS = r"""
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
typedef float f32;
typedef int s32;
#define MAXROOMCOUNT 150
typedef struct GevrHouseStanPlace { int firstRoom, rooms; } GevrHouseStanPlace;
f32 g_GlobalTimerDelta = 1.0f;

/* the house's world: 600 cm to the play metre, turned a quarter, moved */
static void figurePlayToWorld(const f32 p[3], f32 w[3]) { w[0] = -p[2] * 600 + 1000; w[1] = p[1] * 600; w[2] = p[0] * 600 - 500; }
static f32 gevrHousePlaceCm(const GevrHouseStanPlace *pl) { (void) pl; return 600.0f; }
static int gevrHouseLevelIsRoom(int room) { return room == 5; }

static int s_palmOk[2]; static float s_palmC[2][3], s_palmN[2][3];
int vr_mr_palm_pose(int h, float c[3], float n[3]) { if (!s_palmOk[h]) return 0; memcpy(c, s_palmC[h], 12); memcpy(n, s_palmN[h], 12); return 1; }

/* the table: the level about focus, 1000 units to the metre / scale, turned by yaw, at pos */
static int s_dio = 1; static float s_focus[3] = { 100, 0, 200 }, s_half = 2000, s_top = 1500, s_scale = 1, s_yaw, s_pos[3] = { 0, 0.8f, 0 };
int vr_mr_diorama_bounds(float lo[3], float hi[3]) {
    if (!s_dio) return 0;
    lo[0] = s_focus[0] - s_half * 1.42f; lo[1] = s_focus[1] - 100; lo[2] = s_focus[2] - s_half * 1.42f;
    hi[0] = s_focus[0] + s_half * 1.42f; hi[1] = s_focus[1] + s_top; hi[2] = s_focus[2] + s_half * 1.42f;
    return 1;
}
int vr_mr_world_to_play(const float w[3], float p[3]) {
    if (!s_dio) return 0;
    const float u = 1000.0f * s_scale, tx = (w[0] - s_focus[0]) / u, ty = (w[1] - s_focus[1]) / u, tz = (w[2] - s_focus[2]) / u;
    p[0] = s_pos[0] + tx * cosf(s_yaw) + tz * sinf(s_yaw); p[1] = s_pos[1] + ty; p[2] = s_pos[2] - tx * sinf(s_yaw) + tz * cosf(s_yaw);
    return 1;
}

static int s_box[2], s_boxRooms[2]; static float s_boxC[2][3], s_boxQ[2][4], s_boxH[2][3];
int gevrRagdollFigureBox(int which, const float c[3], const float q[4], const float h[3], const int *rooms, int n, float dt) {
    (void) rooms; (void) dt;
    s_box[which] = h != NULL;
    if (h) { memcpy(s_boxC[which], c, 12); memcpy(s_boxQ[which], q, 16); memcpy(s_boxH[which], h, 12); s_boxRooms[which] = n; }
    return 1;
}
static int s_mesh, s_meshMade, s_meshTris, s_meshRooms, s_moved; static float s_meshV[64 * 9], s_meshO[3], s_moveO[3], s_moveQ[4];
int gevrRagdollFigureMesh(const float *tris, int n, const float o[3], const int *rooms, int nr) {
    (void) rooms;
    s_mesh = tris != NULL && n > 0;
    if (s_mesh) { s_meshMade++; s_meshTris = n; s_meshRooms = nr; memcpy(s_meshV, tris, (size_t) (n < 64 ? n : 64) * 36); memcpy(s_meshO, o, 12); s_moved = 0; }
    return 1;
}
int gevrRagdollFigureMeshMove(const float o[3], const float q[4], float dt) { (void) dt; memcpy(s_moveO, o, 12); memcpy(s_moveQ, q, 16); s_moved = 1; return 1; }
/* room 1 a floor on the table; 2 far outside it; 3 over the roof cut; 4 under the cutaway; 5 the house's own */
static const float s_slab[2][9] = { { -300, 0, -200, 300, 0, -200, 300, 0, 400 }, { -300, 0, -200, 300, 0, 400, -300, 0, 400 } };
int gevrRagdollStanRoomTriangles(int room, void (*emit)(void *, const float *, const float *, const float *), void *ctx) {
    float t[9]; int i;
    if (room == 1) { for (i = 0; i < 2; i++) emit(ctx, s_slab[i], s_slab[i] + 3, s_slab[i] + 6); return 2; }
    if (room < 2 || room > 5) return 0;
    for (i = 0; i < 9; i++) t[i] = s_slab[0][i];
    for (i = 0; i < 3; i++) {
        if (room == 2) t[i * 3] += 50000;
        if (room == 3) t[i * 3 + 1] += 5000;
        if (room == 4) t[i * 3 + 1] -= 3000;
    }
    emit(ctx, t, t + 3, t + 6);
    return 1;
}

%s

static int fails;
static void check(int ok, const char *what) { printf("%%s %%s\n", ok ? "PASS" : "FAIL", what); fails += !ok; }
static void turn(const float q[4], const float v[3], float o[3]) {   /* v by the quaternion (x, y, z, w) */
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    const float tx = 2 * (y * v[2] - z * v[1]), ty = 2 * (z * v[0] - x * v[2]), tz = 2 * (x * v[1] - y * v[0]);
    o[0] = v[0] + w * tx + (y * tz - z * ty); o[1] = v[1] + w * ty + (z * tx - x * tz); o[2] = v[2] + w * tz + (x * ty - y * tx);
}
static int near3(const float a[3], const float b[3], float e) { return fabsf(a[0] - b[0]) < e && fabsf(a[1] - b[1]) < e && fabsf(a[2] - b[2]) < e; }
static void world(const float level[3], float w[3]) { float p[3]; vr_mr_world_to_play(level, p); figurePlayToWorld(p, w); }
/* each mesh corner, as made, moved by the last move: where the table puts the level now */
static int meshFollows(void) {
    int i, ok = 1;
    for (i = 0; i < 6; i++) {
        float local[3], v[3], want[3];
        const float *level = s_slab[i / 3] + (i %% 3) * 3;
        for (int k = 0; k < 3; k++) local[k] = s_meshV[i * 3 + k] - s_meshO[k];
        turn(s_moveQ, local, v);
        for (int k = 0; k < 3; k++) v[k] += s_moveO[k];
        world(level, want);
        ok &= near3(v, want, 0.5f);
    }
    return ok;
}

int main(void) {
    GevrHouseStanPlace pl = { 100, 3 };
    float c[3], up[3] = { 0, 1, 0 }, n[3], want[3];
    int made;
    /* a. the palms */
    s_palmOk[0] = 1; s_palmC[0][0] = 0.1f; s_palmC[0][1] = 0.8f; s_palmC[0][2] = 0.2f; s_palmN[0][1] = 1;
    figureSurfaces(&pl, 1);
    c[0] = 0.1f; c[1] = 0.8f - 0.005f; c[2] = 0.2f; figurePlayToWorld(c, want);
    turn(s_boxQ[0], up, n);
    check(s_box[0] && near3(s_boxC[0], want, 0.01f) && near3(n, up, 1e-4f), "a. an open palm: a box just under it, facing up");
    check(fabsf(s_boxH[0][0] - 30) < 1e-3f && fabsf(s_boxH[0][1] - 3) < 1e-3f && fabsf(s_boxH[0][2] - 30) < 1e-3f && s_boxRooms[0] == 3,
          "a. ...10 cm square, 1 cm thick (house cm), in the house's rooms");
    check(!s_box[1], "a. a closed palm: none");
    s_palmN[0][0] = 0.5f; s_palmN[0][1] = 0.8660254f;
    figureSurfaces(&pl, 1);
    turn(s_boxQ[0], up, n);
    want[0] = 0; want[1] = 0.8660254f; want[2] = 0.5f;   /* the palm's normal in the house's world */
    check(near3(n, want, 1e-3f), "a. a tilted palm: the box tilts with it");
    /* b. the level on the table */
    check(s_mesh && s_meshTris == 2 && s_meshRooms == 3, "b. the table's floors only: not outside it, over the roof cut, under the cutaway or the house's own");
    world(s_slab[0], want);
    check(near3(s_meshV, want, 0.01f), "b. ...in the house's world, where the table shows them");
    /* c. moved with the table */
    made = s_meshMade;
    s_yaw = 0.5f; s_pos[0] = 0.2f; s_pos[2] = -0.1f; s_focus[0] += 100;
    figureSurfaces(&pl, 1);
    check(s_meshMade == made && s_moved && meshFollows(), "c. the table turned and slid, Bond a step on: the mesh moved, not remade");
    for (int t = 0; t < 30; t++) { s_scale *= 1.02f; figureSurfaces(&pl, 1); }
    check(s_meshMade == made && meshFollows() == 0, "c. resized: not remade while it is still changing");
    for (int t = 0; t < 14; t++) figureSurfaces(&pl, 1);
    check(s_meshMade == made, "c. ...nor before it has settled");
    figureSurfaces(&pl, 1);
    check(s_meshMade == made + 1, "c. ...remade once settled");
    figureSurfaces(&pl, 1);
    check(meshFollows(), "c. ...and follows the table again");
    s_focus[0] += 1500;
    for (int t = 0; t < 1 + 15; t++) figureSurfaces(&pl, 1);   /* the step, then held still */
    check(s_meshMade == made + 2, "c. Bond far off the middle it was made for: remade about him");
    /* d. gone */
    s_dio = 0; figureSurfaces(&pl, 1);
    check(!s_mesh && s_box[0], "d. no Diorama: no level (the palms stay)");
    s_dio = 1; figureSurfaces(&pl, 1);
    check(s_mesh, "d. ...and it comes back with it");
    figureSurfaces(&pl, 0);
    check(!s_mesh && !s_box[0] && !s_box[1], "d. no bodies: no surfaces");
    return fails ? 1 : 0;
}
"""


def block():
    src = (ROOT / "src/game/gevr_house_figures.c").read_text(encoding="utf-8")
    start = src.index("#define FIGURE_PALM_HALF_M")
    end = src.index("/* a stage's load (chr.c gevrMrStageReset)")
    return src[start:end]


def main():
    tmp = Path(tempfile.mkdtemp(prefix="gevr-figure-surfaces-"))
    try:
        src = tmp / "figure_surfaces.c"
        exe = tmp / ("figure_surfaces.exe" if sys.platform == "win32" else "figure_surfaces")
        src.write_text(HARNESS % block(), encoding="utf-8")
        subprocess.run([shutil.which("gcc") or "gcc", "-std=c11", "-O0", "-Wall", "-Wno-unused-function",
                        str(src), "-o", str(exe), "-lm"], check=True)
        run = subprocess.run([str(exe)], capture_output=True, text=True)
        print(run.stdout, end="")
        ok = run.returncode == 0
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    print("all checks passed" if ok else "FAILED")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
