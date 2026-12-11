"""A figure plucked into the hand keeps its animation (chr.c chrTick, gevrHeldAnim).

Owner, 2026-12-10, the solo Diorama: "when i pluck myself from the game map and hold in hand,
shouldn't the animations play if i shoot my gun?" and "make sure all characters you pluck stay
animated". A held figure used to be still (gevrStill): no AI, no walking, and no animation.
It still neither thinks nor walks in the hand, but its animation frames advance once a frame
(modelTickAnim without chr stuff, so nothing is moved), whoever it is: Bond or a guard.

Checked: the real gevrHeldAnim, built natively; that chrTick's still branch ticks the model's
animation through it before leaving; and that the held state is the plucked-and-not-landed one
for every prop type (Bond's own body too, not only guards).
"""
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
CHR = (ROOT / "src/game/chr.c").read_text(encoding="utf-8", errors="replace")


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

    helper = function(CHR, "static s32 gevrHeldAnim(s32 held, s32 extraPass)")
    program = f"""
#include <stdio.h>
typedef int s32;
{helper}
int main(void) {{
    int fails = 0;
    if (!gevrHeldAnim(1, 0)) {{ printf("FAIL: a held figure doesn't animate\\n"); fails++; }}
    if (gevrHeldAnim(1, 1)) {{ printf("FAIL: an extra view pass ticks it twice\\n"); fails++; }}
    if (gevrHeldAnim(0, 0)) {{ printf("FAIL: a figure not held takes the held tick\\n"); fails++; }}
    return fails;
}}
"""
    temp = Path(tempfile.mkdtemp(prefix="gevr-pluck-anim-"))
    try:
        source, exe = temp / "held.c", temp / "held.exe"
        source.write_text(program, encoding="utf-8")
        subprocess.run([shutil.which("gcc") or "gcc", "-std=gnu11", "-O2", str(source), "-o", str(exe)], check=True)
        run = subprocess.run([str(exe)], capture_output=True, text=True)
        print(run.stdout, end="")
        check("held: animates once a frame, not in an extra pass", run.returncode == 0)
    finally:
        shutil.rmtree(temp, ignore_errors=True)

    tick = function(CHR, "s32 chrTick(PropRecord *prop)")
    held = re.search(r"const s32 gevrHeld = gevrMrPlucked && !vr_mr_room_actor_live\(gevrMrEid\);", tick)
    check("held = plucked and not landed in the room's house, any prop type (Bond too)", held is not None
          and re.search(r"const s32 gevrStill = .*?\|\| gevrHeld;", tick, re.S) is not None)
    branch = re.search(r"if \(gevrStill \|\| gevrPuppet\)\s*\{(.*?)goto after_position_update;", tick, re.S)
    check("the still branch ticks a held figure's animation, nothing moved",
          branch is not None and re.search(
              r"if \(gevrHeldAnim\(gevrHeld, g_gevrExtraPass \|\| g_gevrRepeatView\)\)\s*modelTickAnim\(model, tickamount, 0\);",
              branch.group(1)) is not None)
    print("FAIL" if failed else "PASS: a plucked figure keeps its animation in the hand")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
