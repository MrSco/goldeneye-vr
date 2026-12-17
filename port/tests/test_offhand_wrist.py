"""The off hand's wrist on the controller (bondview2.c gevrOffWristBackCm).

Owner 2026-12-09, Horde in the owner's house over passthrough: "my hand model isn't lined up properly...
the wrist is where my trigger finger is, and it should be where my hand is"; then in solo VR: "my
off hand is off position compared to controller... is the gun fit screwing things up?". The off
hand's watch arm moved with the gun's fit (GunOffZ; the owner's -12.35 cm put the palm 14 cm ahead
of the real hand). Now the empty arm's palm goes on the grip in every mode, as the Diorama's arm
has it. What it holds moves with it (owner 2026-12-14: "all the magazines that you're holding when
you do the hand reload are back where the hand used to be... and also the grip points"): the held
magazine (gevrBeanHeldPalm, by gevrOffHandMovedCm), and so the places it grabs and racks from; the
bat's off palm and the Gun fit grab's free hand are the arm's own palm.

Checked natively, both helpers: the empty hand's palm on the grip (its measured distance from the
wrist, or 8.2 cm before the first draw has measured it), whatever the gun's fit; how far that moved
it from the old base (6 cm plus GunOffZ). And the class: the drawn arm, the Diorama's, the watch
face raised, the bat's and a two-handed gun's off palm take the first; the held magazine the
second; no site works the old sum out itself.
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
    fit_helper = function(VIEW, "static f32 gevrOffHandMovedCm(void)")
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
    s_gevrWatchPalmKnown = 0;
    VrGunOffZ = -12.35f;
    CHECK(fabsf(gevrOffHandMovedCm() - 14.55f) < 1e-4f, "the owner's fit: the arm moved 14.55 cm back, and what it holds with it");
    VrGunOffZ = 0.0f;
    CHECK(fabsf(gevrOffHandMovedCm() - 2.2f) < 1e-4f, "the default fit: 2.2 cm");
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
        check("the helpers: the empty palm on the grip; how far it moved", run.returncode == 0)
    finally:
        shutil.rmtree(temp, ignore_errors=True)

    # the class: no off-hand wrist worked out from the fit's own sum, outside the helper
    rest = VIEW.replace(helper, "").replace(fit_helper, "")
    raw = re.findall(r"VrGunOffZ\)?\s*\*\s*(?:back|b|sb)\[i\]|GEVR_WRIST_BEHIND_CM\s*\+", rest)
    check("no off-hand wrist site works the sum out itself", not raw, f"{len(raw)} found")
    for name, pattern in (("the drawn arm", r"want\.m\[3\]\[i\] = pos\[i\] \+ gevrOffWristBackCm\(\) \* back\[i\] \* cm \* gevrGunSizeFactor\(\)"),
                          ("the Diorama's arm", r"want\.m\[3\]\[i\] = pos\[i\] \+ gevrOffWristBackCm\(\) \* back\[i\] \* cm;"),
                          ("the watch face raised", r"o\[i\] = pos\[i\] \+ gevrOffWristBackCm\(\) \* back\[i\] \* unit"),
                          ("the bat's off palm", r"out\[i\] = pos\[i\] \+ gevrOffWristBackCm\(\) \* b\[i\] \* cm"),
                          ("a two-handed gun's off palm", r"palm\[i\] = spos\[i\] \+ gevrOffWristBackCm\(\) \* sb\[i\] \* cm")):
        check(f"{name} takes it", re.search(pattern, VIEW) is not None)
    held = function(VIEW, "s32 gevrBeanHeldPalm(f32 out[3])\n{")
    check("the held magazine moves with the watch arm, not the primary hand's fist",
          re.search(r"gunHand == GUNRIGHT \? gevrOffHandMovedCm\(\) \* gevrGunSizeFactor\(\) : 0\.0f", held) is not None
          and "(fit[2] + moved) * b[i]" in held)
    check("the grab and rack places come from the held palm", "gevrBeanHeldPalm(out)" in function(VIEW, "static void gevrReloadOffHandAt("))
    print("FAIL" if failed else "PASS: the off hand's wrist: the palm on the grip in every mode, what it holds with it")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
