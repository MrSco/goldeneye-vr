"""The off hand's wrist on the controller (bondview2.c gevrOffWristBackCm).

Owner 2026-12-09, Horde in the owner's house over passthrough: "my hand model isn't lined up properly...
the wrist is where my trigger finger is, and it should be where my hand is". The off hand's watch
arm moved with the gun's fit (GunOffZ; the owner's -12.35 cm put the wrist 6 cm ahead of the grip), which
in VR, where the real hand is not seen, felt right. Over passthrough the real hand shows, and the
arm's palm goes on the grip, as the Diorama's arm has it.

Checked natively, the helper itself: in VR the fit's offset as before; in a house round over
passthrough the palm on the grip (its measured distance from the wrist, or 8.2 cm before the
first draw has measured it). And the class: every place bondview2.c works out where the off
hand's wrist is (the drawn arm, the Diorama's, the watch face raised, the bat's and a two-handed
gun's off palm) takes the helper, so the watch raised is the one drawn; no site keeps the fit's
own sum.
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

    helper = function(VIEW, "static f32 gevrOffWristBackCm(void)")
    defines = "\n".join(re.search(r"^#define " + name + r"\s+[^\n]+", VIEW, re.M).group()
                        for name in ("GEVR_WRIST_BEHIND_CM", "GEVR_PALM_FROM_WRIST_CM"))
    program = f"""
#include <stdio.h>
#include <math.h>
typedef float f32;
typedef int s32;
{defines}
static int s_house;
int vr_mr_house_round(void) {{ return s_house; }}
static float VrGunOffZ;
static f32 s_gevrWatchPalmCm[3];
static s32 s_gevrWatchPalmKnown;
{helper}
int main(void) {{
    int fails = 0;
#define CHECK(c, m) do {{ if (!(c)) {{ printf("FAIL: %s\\n", m); fails++; }} }} while (0)
    VrGunOffZ = -12.35f;
    CHECK(fabsf(gevrOffWristBackCm() - (6.0f - 12.35f)) < 1e-4f, "in VR the arm moves with the gun's fit");
    s_house = 1;
    CHECK(fabsf(gevrOffWristBackCm() - 8.2f) < 1e-4f, "over passthrough, before a draw measured it: the palm 8.2 cm on");
    s_gevrWatchPalmKnown = 1; s_gevrWatchPalmCm[0] = 9.0f;
    CHECK(fabsf(gevrOffWristBackCm() - 9.0f) < 1e-4f, "over passthrough: the palm on the grip, the fit not used");
    VrGunOffZ = 4.0f;
    CHECK(fabsf(gevrOffWristBackCm() - 9.0f) < 1e-4f, "over passthrough the fit moves nothing");
    s_house = 0;
    CHECK(fabsf(gevrOffWristBackCm() - 10.0f) < 1e-4f, "back in VR, the fit again");
    return fails;
}}
"""
    temp = Path(tempfile.mkdtemp(prefix="gevr-offhand-wrist-"))
    try:
        source, exe = temp / "wrist.c", temp / "wrist.exe"
        source.write_text(program, encoding="utf-8")
        subprocess.run([shutil.which("gcc") or "gcc", "-std=gnu11", "-O2", str(source), "-o", str(exe), "-lm"], check=True)
        run = subprocess.run([str(exe)], capture_output=True, text=True)
        print(run.stdout, end="")
        check("the helper: the fit in VR, the palm on the grip over passthrough", run.returncode == 0)
    finally:
        shutil.rmtree(temp, ignore_errors=True)

    # the class: no off-hand wrist worked out from the fit's own sum, outside the helper
    rest = VIEW.replace(helper, "")
    raw = re.findall(r"GEVR_WRIST_BEHIND_CM\s*\+\s*VrGunOffZ", rest)
    check("every off-hand wrist site takes the helper", not raw, f"{len(raw)} with the fit's own sum")
    for name, pattern in (("the drawn arm", r"want\.m\[3\]\[i\] = pos\[i\] \+ gevrOffWristBackCm\(\) \* back\[i\] \* cm \* gevrGunSizeFactor\(\)"),
                          ("the Diorama's arm", r"want\.m\[3\]\[i\] = pos\[i\] \+ gevrOffWristBackCm\(\) \* back\[i\] \* cm;"),
                          ("the watch face raised", r"o\[i\] = pos\[i\] \+ gevrOffWristBackCm\(\) \* back\[i\] \* unit"),
                          ("the bat's off palm", r"out\[i\] = pos\[i\] \+ gevrOffWristBackCm\(\) \* b\[i\] \* cm"),
                          ("a two-handed gun's off palm", r"palm\[i\] = spos\[i\] \+ gevrOffWristBackCm\(\) \* sb\[i\] \* cm")):
        check(f"{name} takes it", re.search(pattern, VIEW) is not None)
    print("FAIL" if failed else "PASS: the off hand's wrist: the gun's fit in VR, the palm on the grip over passthrough")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
