"""The Diorama's glass reflections stay with the world (bondview2.c gevrReflectYawDeg).

Issue #30 keyed a stereo view's glass and chrome reflections (GoldenEye's sphere map, the
LookAt axes) to the body's facing, so they change as the eye moves, not as the head turns.
The Diorama has no body: the camera is the head over the table, and the player's facing
turns with whoever a spectator rides along with (or with Bond's stick in solo's). Owner
2026-12-09, a headset spectator's Diorama of the owner's house in Facility: "the glass on Facility
was doing the same stuff that it was doing on Dam, in the guard towers... and on the truck".

Checked natively, the helper: the body's yaw in play, the world's (0) in the Diorama however
the player turns; and that the stereo LookAt takes it.
"""
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
VIEW = (ROOT / "src/game/bondview2.c").read_text(encoding="utf-8")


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

    helper = function(VIEW, "static f32 gevrReflectYawDeg(void)")
    program = f"""
#include <stdio.h>
#include <math.h>
typedef float f32;
static int s_dio;
int vr_mr_diorama_active(void) {{ return s_dio; }}
static f32 s_gevrBaseYaw;
{helper}
int main(void) {{
    int fails = 0;
#define CHECK(c, m) do {{ if (!(c)) {{ printf("FAIL: %s\\n", m); fails++; }} }} while (0)
    s_gevrBaseYaw = 135.0f;
    CHECK(fabsf(gevrReflectYawDeg() - 135.0f) < 1e-4f, "in play: the body's facing");
    s_dio = 1;
    CHECK(gevrReflectYawDeg() == 0.0f, "in the Diorama: the world's");
    s_gevrBaseYaw = -60.0f;
    CHECK(gevrReflectYawDeg() == 0.0f, "the player turning (the one ridden along with) turns no reflection");
    return fails;
}}
"""
    temp = Path(tempfile.mkdtemp(prefix="gevr-diorama-glass-"))
    try:
        source, exe = temp / "glass.c", temp / "glass.exe"
        source.write_text(program, encoding="utf-8")
        subprocess.run([shutil.which("gcc") or "gcc", "-std=gnu11", "-O2", str(source), "-o", str(exe), "-lm"], check=True)
        run = subprocess.run([str(exe)], capture_output=True, text=True)
        print(run.stdout, end="")
        check("the reflections' yaw: the body's in play, the world's in the Diorama", run.returncode == 0)
    finally:
        shutil.rmtree(temp, ignore_errors=True)

    camera = function(VIEW, "void bondviewUpdateCameraMatrices(coord3d* cam_pos")
    check("the stereo LookAt takes it",
          re.search(r"f32 rad = gevrReflectYawDeg\(\) \* \(M_PI_F / 180\.0f\);", camera) is not None
          and "s_gevrBaseYaw * (M_PI_F" not in camera)
    print("FAIL" if failed else "PASS: the Diorama's glass reflections stay with the world")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
