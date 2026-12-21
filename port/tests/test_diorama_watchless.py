"""The Diorama's mirrored hand draws no watch, in every art set.

Owner, 2026-12-21, of the Diorama's two hands: "The right hand has the watch also. Can we
remove the watch?... it looks stupid with two watches... make sure it doesn't screw up any
N64 mode". The mirrored hand is the watch arm drawn without its watch (bondview2.c
gevrMrRenderWatchArm). The N64 arm's watch is its own lists, put aside for that draw
(gevrWatchArmHideWatch). Bean's arm is one skinned mesh: its bare piece carries the hand AND
the watch, so it kept the strap and case. That piece now also has a skin of its hand alone
(gevr_bean.c, watchTriangleWanted cuff -3), posed in its place while the mirrored hand draws.

  a. watchTriangleWanted, compiled from the source: the bare piece (-1) keeps the watch's
     pictures (0-2, 9-11) and the hand's (3); the watchless one (-3) only the hand's; each
     sleeve (cuffs 0-5) only its own pictures, never the watch's;
  b. the Bean arm's bare piece emits the watchless skin beside its own;
  c. the draw poses that skin only while the flag is up;
  d. the mirrored hand raises the flag round its draw and lowers it after, and still puts
     the N64 watch's lists aside; the off hand (watch = hand 0) keeps both.
"""
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
BEAN = (ROOT / "port/src/gevr_bean.c").read_text(encoding="utf-8")
POSE = (ROOT / "port/src/gevr_bean_pose.inc.h").read_text(encoding="utf-8")
VIEW = (ROOT / "src/game/bondview2.c").read_text(encoding="utf-8")

HARNESS = r"""
#include <stdio.h>
struct gevrBeanTri { int tex; };
%s
int main(void)
{
    int failed = 0, tex, cuff;
    struct gevrBeanTri t;
    for (tex = 0; tex < 12; tex++)
    {
        const int watch = tex <= 2 || tex >= 9;
        t.tex = tex;
        if (watchTriangleWanted(&t, -3) != (tex == 3)) { printf("FAIL -3 tex %%d\n", tex); failed++; }
        if (watchTriangleWanted(&t, -1) != (watch || tex == 3)) { printf("FAIL -1 tex %%d\n", tex); failed++; }
        for (cuff = 0; cuff < 6; cuff++)
            if (watch && watchTriangleWanted(&t, cuff)) { printf("FAIL sleeve %%d tex %%d\n", cuff, tex); failed++; }
    }
    t.tex = -1;
    if (watchTriangleWanted(&t, -3)) { printf("FAIL -3 unknown picture\n"); failed++; }
    return failed != 0;
}
"""


def function(source, signature):
    start = source.index(signature)
    opening = source.index("{", start)
    depth, end = 1, opening + 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]


def main():
    ok = True
    tmp = Path(tempfile.mkdtemp(prefix="gevr-watchless-"))
    try:
        src, exe = tmp / "w.c", tmp / ("w.exe" if sys.platform == "win32" else "w")
        src.write_text(HARNESS % function(BEAN, "static int watchTriangleWanted("), encoding="utf-8")
        subprocess.run([shutil.which("gcc") or "gcc", "-std=gnu11", "-O0", str(src), "-o", str(exe)], check=True)
        run = subprocess.run([str(exe)], capture_output=True, text=True)
        print(run.stdout, end="")
        good = run.returncode == 0
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    print(("PASS" if good else "FAIL") + " a. the watchless piece (-3) is the hand's picture alone; the bare piece keeps"
          " the watch; no sleeve carries it")
    ok &= good

    good = "header, -3, 0, &plainG, &plainV)" in BEAN and "bare->noWatch = s_emittedSkin;" in BEAN
    print(("PASS" if good else "FAIL") + " b. the Bean arm's bare piece emits its watchless skin")
    ok &= good

    render = function(POSE, "void *gevrBeanRenderGdl(")
    good = "s_beanWatchless && swap->noWatch ? swap->noWatch : swap->skin" in render
    print(("PASS" if good else "FAIL") + " c. the draw poses the watchless skin only while the flag is up")
    ok &= good

    arm = function(VIEW, "Gfx *gevrMrRenderWatchArm(")
    up, down = arm.find("gevrBeanSetWatchless(1);"), arm.find("gevrBeanSetWatchless(0);")
    hide = arm.find("hidden = gevrWatchArmHideWatch();")
    draw = arm.find("subdraw(&renderdata, &s_gevrWatchModel);")
    good = (0 <= hide < up < draw < down and "const s32 watch = hand == 0;" in arm
            and arm.rfind("if (!watch)", 0, up) > arm.rfind("}", 0, hide) - 200)
    print(("PASS" if good else "FAIL") + " d. the mirrored hand (not the watch hand) draws watchless in both art sets,"
          " the flag lowered after")
    ok &= good
    print("all checks passed" if ok else "FAILED")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
