"""Online co-op: a guest whose game stands still comes back to the same match.

A phone that sleeps, a browser tab in the background, a slow drive: a guest's game
stops for some seconds. After six the host let its link end, and the guest, awake
again, heard nobody, elected itself, was told YOU ARE THE HOST NOW and played on
alone, while the real host's match went on without it (found by the test computers'
own stops, 2026-12-27). tools/gevr_coop_playtest.py --scenario gueststall plays Dam
on two hidden copies and stops the client's for 8 s and then for 40 s: it is in the
host's match again after each, with the same guards on both screens, and never a host.
The rules themselves are net_core_native.c's (test_multiplayer).
GEVR_PC_EXE_DIR names the folder with a built game; the ROM is GEVR_GE_ROM, or the
main checkout's. About two minutes.
"""
# gevr_run_tests: hosts on the game's port
# gevr_run_tests: timeout 900
import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def main():
    exe_dir = os.environ.get("GEVR_PC_EXE_DIR")
    if not exe_dir:
        print("SKIP: set GEVR_PC_EXE_DIR to a PC build folder to play online co-op")
        return 0
    cmd = [sys.executable, str(ROOT / "tools" / "gevr_coop_playtest.py"), exe_dir, "--scenario", "gueststall"]
    if os.environ.get("GEVR_GE_ROM"):
        cmd += ["--rom", os.environ["GEVR_GE_ROM"]]
    return subprocess.call(cmd, cwd=ROOT)


if __name__ == "__main__":
    sys.exit(main())
