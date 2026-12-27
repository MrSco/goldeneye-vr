"""Keys and mission items in online co-op, played by two hidden copies of the PC game (#446).

tools/gevr_coop_playtest.py hosts and joins three missions:
  keys        Bunker II: the host and the client each take one of the safe's two keys; both have
              both, by name, and take the teammate's in the hand from the watch with a pad; the
              client leaves and the host opens the safe
  keysjoin    the host takes both keys, then the client joins: it has them and opens the safe
  launchdata  Aztec: the client takes the launch protocol data (the host has it too), chooses it on
              its watch and uses it on the launch computer, which the mission cannot be finished
              without
Before the fix every such thing on everyone's watch was "-" and could not be chosen, host and
guest alike, and with a key each the safe stayed locked for both. About five minutes.

GEVR_PC_EXE_DIR names the folder with a built GoldenEyeVR.exe (python tools/build_pc.py prints
it); the ROM is GEVR_GE_ROM, or the main checkout's "007 - GoldenEye.z64". bondinv.c alone, with
four players: test_level_names.py.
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
    failed = 0
    for scenario, level in (("keys", "27"), ("keysjoin", "27"), ("launchdata", "28")):
        cmd = [sys.executable, str(ROOT / "tools" / "gevr_coop_playtest.py"), exe_dir, "--scenario", scenario, "--level", level]
        if os.environ.get("GEVR_GE_ROM"):
            cmd += ["--rom", os.environ["GEVR_GE_ROM"]]
        failed |= subprocess.call(cmd, cwd=ROOT)
    return failed


if __name__ == "__main__":
    sys.exit(main())
