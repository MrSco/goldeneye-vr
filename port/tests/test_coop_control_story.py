"""Online co-op Control: Natalya sees the whole party, and both story exits clear both screens (#428).

A player's report: in co-op Control, Natalya's door never opened and Boris stayed in the armory.
Natalya's lists wait on AI_IFICouldSeeBond, which asked about her one target, the nearer
player; a player she could see did not count. Story characters' lists now ask the whole party
(gevrStoryCharacter, gevrCoopPartyTestBegin).

tools/gevr_coop_playtest.py --scenario control hosts Control on two hidden copies, plays Boris's
exit to the armory (list 0x0412) and checks he is removed on the host and on the client's
screen, stands the host behind Natalya (out of her sight) and the client ahead of her (in it),
starts her door list (0x0415) and checks she gets past her sight test, then plays her exit
(0x0404). The solo half, Bodies stay keeping a living exit, is test_control_story_exits.py.
GEVR_PC_EXE_DIR names the build folder; the ROM is GEVR_GE_ROM. Windows only. About two minutes.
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
           "--scenario", "control", "--level", "23", "--ini", "BodiesStay=24"]
    if os.environ.get("GEVR_GE_ROM"):
        cmd += ["--rom", os.environ["GEVR_GE_ROM"]]
    return subprocess.call(cmd, cwd=ROOT)


if __name__ == "__main__":
    sys.exit(main())
