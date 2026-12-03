"""Frames between game ticks (docs/high-refresh.md): every pass that runs the
game's display list first begins the interpolator for it (on, or off), so no
pass records into, or takes corrections from, the frame a pass before it left
on. The VR screen pass once ran the display list with the last stereo frame's
interpolator still on (review of PR #394)."""
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[2]
lines = (ROOT / "port/fast3d/gfx_pc.cpp").read_text(encoding="utf-8").splitlines()
BEGIN = re.compile(r"gevr_vr_interp_begin\(\)|flatInterpFrameBegin\(|gevrInterpFrameBegin\(")
RUN = re.compile(r"^\s*(run_display_list\(\);|gfx_run_dl\(commands\);)")

lambda_at = next(i for i, l in enumerate(lines) if "auto run_display_list = [&]()" in l)
runs = [i for i, l in enumerate(lines) if RUN.search(l)]
checked = 0
for i in runs:
    if lambda_at < i < lambda_at + 15:
        continue   # the lambda's own body: each caller begins
    window = lines[max(0, i - 25):i]
    assert any(BEGIN.search(l) for l in window), \
        f"gfx_pc.cpp:{i + 1}: the display list runs without beginning the interpolator"
    checked += 1
assert checked >= 4, checked   # the screen pass, two eye passes, the flat pass
print(f"PASS: {checked} display list passes each begin the interpolator")
