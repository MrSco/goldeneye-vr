"""Online co-op: a teammate lives through the host's mid-mission camera switch (report #83).

A player's Quest crashed (SIGSEGV in stanGetPositionYValue) the moment the host's scripted
camera came on in Goldfinger 64's Dam slot: list 0x0450 switches the camera to tagged camera
positions 6 and 12 (AI_CameraSwitch). The teammate's own seat followed the host's eye, but
every slot ticks on every copy, and the host's slot on the teammate's copy took that copy's
own cutscene state, which the host's list never set: pad 0, no floor tile, a NULL tile into
the camera's height.

tools/gevr_coop_playtest.py --scenario camera hosts GF64's Dam on two hidden copies and
switches the host's camera to each tag (the camtag<N> cheat, as the list does), then back:
the client follows each, lives, and none of its players' cameras is left without a floor
tile. GEVR_PC_EXE_DIR names the build folder; the ROMs are GEVR_GE_ROM and GEVR_GF64_ROM.
Windows only. About a minute.
"""
# gevr_run_tests: only on windows (tools/gevr_coop_playtest.py reads the hidden windows' titles (user32))
# gevr_run_tests: hosts on the game's port
import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def main():
    exe_dir = os.environ.get("GEVR_PC_EXE_DIR")
    if not exe_dir or os.name != "nt":
        print("SKIP: set GEVR_PC_EXE_DIR to a PC build folder (Windows) to play online co-op")
        return 0
    if not os.environ.get("GEVR_GF64_ROM"):
        print("FAIL: set GEVR_GF64_ROM to a Goldfinger 64 1.0 .z64 (the player's own)")
        return 1
    cmd = [sys.executable, str(ROOT / "tools" / "gevr_coop_playtest.py"), exe_dir,
           "--campaign", "gf64", "--scenario", "camera", "--tags", "6,12", "--level", "33"]
    if os.environ.get("GEVR_GE_ROM"):
        cmd += ["--rom", os.environ["GEVR_GE_ROM"]]
    return subprocess.call(cmd, cwd=ROOT)


if __name__ == "__main__":
    sys.exit(main())
