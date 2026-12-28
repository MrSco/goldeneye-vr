"""Online co-op, played by two hidden copies of the PC game (#377).

tools/gevr_coop_playtest.py hosts and joins a co-op match on this computer,
plays Dam with the test hooks and checks what each player sees: both in the
level, the guard guns in the same places, the radar's disc, the frame rate
on a fast screen, no crash. GEVR_PC_EXE_DIR names the folder with a built
GoldenEyeVR.exe (python tools/build_pc.py prints it); the ROM is GEVR_GE_ROM,
or the main checkout's "007 - GoldenEye.z64". Windows only: the frame rate is
read from the hidden windows' titles. About a minute.
"""
# gevr_run_tests: only on windows (the frame rate is read from the hidden windows' titles (user32))
# gevr_run_tests: hosts on the game's port
# gevr_run_tests: alone (it measures the frame rate)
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
    cmd = [sys.executable, str(ROOT / "tools" / "gevr_coop_playtest.py"), exe_dir]
    if os.environ.get("GEVR_GE_ROM"):
        cmd += ["--rom", os.environ["GEVR_GE_ROM"]]
    return subprocess.call(cmd, cwd=ROOT)


if __name__ == "__main__":
    sys.exit(main())
