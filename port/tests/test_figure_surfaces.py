#!/usr/bin/env python3
"""What the Diorama's ragdoll figures land on besides the figures' house (owner, 2026-12-21:
"fallback to table, floor and palms only but either way also the map itself should provide a
surface for the ragdoll toy models to fall and be placed onto too").

gevr_house_figures.c's surfaces block, compiled here with the table, the palms and the ragdoll
stubbed:
a. each open palm is a thin box just under it, facing the palm's normal, in the house's rooms;
   a closed or absent palm has none.
b. the level shown on the table is the level's own collision placed as the table shows it: any
   level spot lands where the table draws it in the house, turned and scaled with the table,
   solid only inside what the table shows (its circle, the cutaway's bottom to the roof cut),
   in the house's rooms; followed each tick as the table slides, turns and resizes.
c. no Diorama, or no bodies: the surfaces go.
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
static int s_level, s_levelRooms; static float s_at[3], s_to[3], s_rot[4], s_lscale, s_clip[5];
int gevrRagdollFigureLevel(const float at[3], const float to[3], const float q[4], float scale, const int *rooms, int nr, const float clip[5], float dt) {
    (void) rooms; (void) dt;
    s_level = scale > 0;
    if (s_level) { memcpy(s_at, at, 12); memcpy(s_to, to, 12); memcpy(s_rot, q, 16); s_lscale = scale; memcpy(s_clip, clip, 20); s_levelRooms = nr; }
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
/* level spots through the view handed over: where the table draws them in the house */
static int levelFollows(void) {
    static const float spots[4][3] = { { 100, 0, 200 }, { 900, 0, 200 }, { 100, 700, -400 }, { -1500, -50, 1300 } };
    int i, ok = 1;
    for (i = 0; i < 4; i++) {
        float d[3], v[3], want[3];
        for (int k = 0; k < 3; k++) d[k] = (spots[i][k] - s_at[k]) * s_lscale;
        turn(s_rot, d, v);
        for (int k = 0; k < 3; k++) v[k] += s_to[k];
        world(spots[i], want);
        ok &= near3(v, want, 0.05f);
    }
    return ok;
}

int main(void) {
    GevrHouseStanPlace pl = { 100, 3 };
    float c[3], up[3] = { 0, 1, 0 }, n[3], want[3];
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
    check(s_level && levelFollows() && s_levelRooms == 3, "b. the level's collision where the table draws it, in the house's rooms");
    check(fabsf(s_clip[0] - s_focus[0]) < 0.5f && fabsf(s_clip[1] - s_focus[2]) < 0.5f && fabsf(s_clip[2] - s_half) < 0.5f
          && fabsf(s_clip[3] - (s_focus[1] - 100)) < 0.5f && fabsf(s_clip[4] - (s_focus[1] + s_top)) < 0.5f,
          "b. ...solid only where the table shows it: its circle, the cutaway's bottom to the roof cut");
    s_yaw = 0.5f; s_pos[0] = 0.2f; s_pos[2] = -0.1f; s_focus[0] += 100;
    figureSurfaces(&pl, 1);
    check(levelFollows(), "b. the table turned and slid, Bond a step on: it follows");
    s_scale = 1.7f;
    figureSurfaces(&pl, 1);
    check(levelFollows() && fabsf(s_lscale - 0.6f / 1.7f) < 1e-3f, "b. resized: it follows, at the table's scale");
    /* c. gone */
    s_dio = 0; figureSurfaces(&pl, 1);
    check(!s_level && s_box[0], "c. no Diorama: no level (the palms stay)");
    s_dio = 1; figureSurfaces(&pl, 1);
    check(s_level, "c. ...and it comes back with it");
    figureSurfaces(&pl, 0);
    check(!s_level && !s_box[0] && !s_box[1], "c. no bodies: no surfaces");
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
