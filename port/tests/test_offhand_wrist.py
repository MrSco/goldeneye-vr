"""The off hand's wrist on the controller (bondview2.c gevrOffWristBackCm).

Owner 2026-12-09, Horde in the owner's house over passthrough: "my hand model isn't lined up properly...
the wrist is where my trigger finger is, and it should be where my hand is"; then in solo VR: "my
off hand is off position compared to controller... is the gun fit screwing things up?". The off
hand's watch arm moved with the gun's fit (GunOffZ; the owner's -12.35 cm put the palm 14 cm ahead
of the real hand). Now the empty arm's palm goes on the grip in every mode, as the Diorama's arm
has it. The saved holds stay as set (owner: "I just hope this doesn't screw up any other gun fit
positions I set"): the bat's rifle end (BatOff) and the Gun fit grab's free hand are measured from
the old off palm, which keeps the fit (gevrOffFitWristBackCm); a held arm is drawn onto its hold.

Checked natively, both helpers: the empty hand's palm on the grip (its measured distance from the
wrist, or 8.2 cm before the first draw has measured it), whatever the gun's fit; the fits' base
the old sum, 6 cm plus GunOffZ. And the class: the drawn arm, the Diorama's and the watch face
raised take the first, so the watch raised is the one drawn; the bat's and a two-handed gun's off
palm take the second; no site works the sum out itself.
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
    fit_helper = function(VIEW, "static f32 gevrOffFitWristBackCm(void)")
    defines = "\n".join(re.search(r"^#define " + name + r"\s+[^\n]+", VIEW, re.M).group()
                        for name in ("GEVR_WRIST_BEHIND_CM", "GEVR_PALM_FROM_WRIST_CM"))
    program = f"""
#include <stdio.h>
#include <math.h>
typedef float f32;
typedef int s32;
{defines}
static float VrGunOffZ;
static f32 s_gevrWatchPalmCm[3];
static s32 s_gevrWatchPalmKnown;
{helper}
{fit_helper}
int main(void) {{
    int fails = 0;
#define CHECK(c, m) do {{ if (!(c)) {{ printf("FAIL: %s\\n", m); fails++; }} }} while (0)
    VrGunOffZ = -12.35f;
    CHECK(fabsf(gevrOffWristBackCm() - 8.2f) < 1e-4f, "before a draw measured it: the palm 8.2 cm on, the owner's fit not used");
    s_gevrWatchPalmKnown = 1; s_gevrWatchPalmCm[0] = 9.0f;
    CHECK(fabsf(gevrOffWristBackCm() - 9.0f) < 1e-4f, "the palm on the grip, as measured");
    VrGunOffZ = 4.0f;
    CHECK(fabsf(gevrOffWristBackCm() - 9.0f) < 1e-4f, "another fit moves nothing");
    VrGunOffZ = 0.0f;
    CHECK(fabsf(gevrOffWristBackCm() - 9.0f) < 1e-4f, "nor the default fit");
    VrGunOffZ = -12.35f;
    CHECK(fabsf(gevrOffFitWristBackCm() - (6.0f - 12.35f)) < 1e-4f, "the saved holds' base: 6 cm plus the owner's fit, as set");
    VrGunOffZ = 4.0f;
    CHECK(fabsf(gevrOffFitWristBackCm() - 10.0f) < 1e-4f, "the saved holds' base follows the fit");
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
        check("the helpers: the empty palm on the grip; the holds' base as set", run.returncode == 0)
    finally:
        shutil.rmtree(temp, ignore_errors=True)

    # the class: no off-hand wrist worked out from the fit's own sum, outside the helper
    rest = VIEW.replace(helper, "").replace(fit_helper, "")
    raw = re.findall(r"VrGunOffZ\)?\s*\*\s*(?:back|b|sb)\[i\]|GEVR_WRIST_BEHIND_CM\s*\+", rest)
    check("no off-hand wrist site works the sum out itself", not raw, f"{len(raw)} found")
    for name, pattern in (("the drawn arm", r"want\.m\[3\]\[i\] = pos\[i\] \+ gevrOffWristBackCm\(\) \* back\[i\] \* cm \* gevrGunSizeFactor\(\)"),
                          ("the Diorama's arm", r"want\.m\[3\]\[i\] = pos\[i\] \+ gevrOffWristBackCm\(\) \* back\[i\] \* cm;"),
                          ("the watch face raised", r"o\[i\] = pos\[i\] \+ gevrOffWristBackCm\(\) \* back\[i\] \* unit"),
                          ("the bat's off palm (a saved hold)", r"out\[i\] = pos\[i\] \+ gevrOffFitWristBackCm\(\) \* b\[i\] \* cm"),
                          ("a two-handed gun's off palm (a saved hold)", r"palm\[i\] = spos\[i\] \+ gevrOffFitWristBackCm\(\) \* sb\[i\] \* cm")):
        check(f"{name} takes it", re.search(pattern, VIEW) is not None)
    print("FAIL" if failed else "PASS: the off hand's wrist: the empty palm on the grip in every mode, the saved holds as set")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
