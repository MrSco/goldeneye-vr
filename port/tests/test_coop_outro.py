"""Online co-op's ending scene fades back in and ends the mission on its own (#404).

A player's report: in online co-op the outros of Dam, Surface 1, Bunker 1 and Depot stayed
black. Every mission's outro hides every body (chr_hide_all) and hands Bond's a list of its
own; on those missions (Streets and Bunker 2 too) that list is what fades the screen back in
and ends the stage. Solo has no body to hide then; co-op keeps one all match, it stayed
hidden, and a hidden chr runs no list, so both screens stayed black until a press.

tools/gevr_coop_playtest.py --scenario outro hosts Dam on two hidden copies, counts the
objectives done and warps the host to the bungee platform's room (pad 330): the host's
fade comes back in, and both copies leave the mission without a press. GEVR_PC_EXE_DIR
names the build folder; the ROM is GEVR_GE_ROM. Windows only. About two minutes.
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
    cmd = [sys.executable, str(ROOT / "tools" / "gevr_coop_playtest.py"), exe_dir,
           "--scenario", "outro", "--level", "33", "--at", "pad 330"]
    if os.environ.get("GEVR_GE_ROM"):
        cmd += ["--rom", os.environ["GEVR_GE_ROM"]]
    return subprocess.call(cmd, cwd=ROOT)


if __name__ == "__main__":
    sys.exit(main())
