"""The Diorama's hands run on the real clock, not the game's (review, 2026-12-21).

With the game's clock standing still (the controls locked, g_ClockTimer 0) the hands' tick was
given 4 ms for every frame of 14, so a slow hand measured fast and a gentle put-down was a throw.
And a held figure's pull, given each frame with no physics step to spend it, added up.

  a. chr.c gevrMrHandsDt, compiled natively: a frame's real time, clamped;
  b. gevrMrRoomTick gives the hands that time;
  c. a held figure is pulled only while the clock runs (gevr_house_figures.c);
  d. one let go lies out his time before he fades on the game's clock (gevr_house_figures.c).
"""
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
CHR = (ROOT / "src/game/chr.c").read_text(encoding="utf-8")
FIGURES = (ROOT / "src/game/gevr_house_figures.c").read_text(encoding="utf-8")
CODE = r"""
#include <math.h>
#include <stdio.h>
typedef float f32;
typedef unsigned long long u64;
%s
int main(void)
{
    const u64 t = 5000000000ull;   /* over an hour in: no float seconds of the whole */
    const f32 first = gevrMrHandsDt(t), frame = gevrMrHandsDt(t + 13889), again = gevrMrHandsDt(t + 13889),
              gap = gevrMrHandsDt(t + 9000000);
    const int ok = first > 0.0f && first <= 0.1f && fabsf(frame - 0.013889f) < 1e-5f && again > 0.0f && gap == 0.1f;
    printf("%%s a. a 72 Hz frame is %%.4f s to the hands, a long gap %%.2f s\n", ok ? "PASS" : "FAIL", frame, gap);
    return !ok;
}
"""


def function(source, signature):
    start = source.index(signature)
    depth, end = 1, source.index("{", start) + 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]


def main():
    with tempfile.TemporaryDirectory(prefix="gevr-hands-clock-") as t:
        src, exe = Path(t) / "clock.c", Path(t) / ("clock.exe" if sys.platform == "win32" else "clock")
        src.write_text(CODE % function(CHR, "static f32 gevrMrHandsDt(u64 us)"), encoding="utf-8")
        subprocess.run([shutil.which("gcc") or "gcc", "-std=gnu11", str(src), "-o", str(exe), "-lm"], check=True)
        ok = subprocess.run([str(exe)]).returncode == 0
    good = "vr_mr_pluck_input(g_gevrMrRawGrips[0], g_gevrMrRawGrips[1], gevrMrHandsDt(sysGetMicroseconds()));" \
        in function(CHR, "void gevrMrRoomTick(void)")
    print(("PASS" if good else "FAIL") + " b. the hands' tick has the real time (chr.c)")
    pull = [l.strip() for l in function(FIGURES, "void gevrHouseFigureBodies(void)").splitlines() if "gevrRagdollFigureHold(" in l]
    held = len(pull) == 1 and pull[0].startswith("if (g_ClockTimer > 0) ")
    print(("PASS" if held else "FAIL") + " c. a held figure is pulled only while the clock runs (gevr_house_figures.c)")
    fade = "st == VR_MR_FIG_FREE && vr_mr_toy_rested(slot, g_ClockTimer / 60.0f)" in function(FIGURES, "void gevrHouseFigureBodies(void)")
    print(("PASS" if fade else "FAIL") + " d. a let-go figure lying still gets up on the game's clock (gevr_house_figures.c)")
    return int(not (ok and good and held and fade))


if __name__ == "__main__":
    sys.exit(main())
