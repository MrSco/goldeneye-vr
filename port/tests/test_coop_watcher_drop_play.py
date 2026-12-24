"""A spectator of online co-op has no gun of their own to drop (the review of 0.6.7), on this computer.

tools/gevr_coop_playtest.py --scenario watcherdrop: a host plays Dam with a full rifle and a second
copy joins to watch. A spectator's hands are given the gun of whoever they follow, magazine and all;
their Drop weapon (key, stick click, and the hook's) made a second gun with those rounds, on every
screen. From the Diorama and in the host's eyes it does nothing, and the host may drop as before.
GEVR_PC_EXE_DIR names the folder with a built GoldenEyeVR.exe; the ROM is GEVR_GE_ROM, or the main
checkout's. Windows only. About a minute.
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
    cmd = [sys.executable, str(ROOT / "tools" / "gevr_coop_playtest.py"), exe_dir, "--scenario", "watcherdrop"]
    if os.environ.get("GEVR_GE_ROM"):
        cmd += ["--rom", os.environ["GEVR_GE_ROM"]]
    return subprocess.call(cmd, cwd=ROOT)


if __name__ == "__main__":
    sys.exit(main())
