"""Online co-op: a guard firing at the guest turns his torso smoothly (#410).

The reporter's video (Dam, online co-op): a kneeling guard firing swung his
torso from the player to the side and back several times a second ("a strange
'no' gesture"). The host runs the guards' AI as the player each one acts on, and
the torso aim (chraction.c chrlvUpdateAimendsideback) took the rifle's last
matrices to the world with that player's camera, while another view had
placed them (on the host the guest's undrawn view pass: floats, read as fixed
point). tools/gevr_coop_playtest.py --scenario guardaim hosts and joins
a match on this computer, has four armed guards fire at the client and then
at the host, and samples their torso twist on the host for 180 frames each
time: while they aim, no turn of 20 degrees or more a game tick between two
frames in a row (the game's sway turns under one; the bug's swing was 80 in
a frame). A slow frame holds more ticks, so a busy computer does not fail it;
the twist's reset outside the firing animation's aim frames, and its return,
are the game's own and not counted. And no guard stands in the body of the
player he fires at: every player's body blocks a guard, a guest's on the host
too (stan.c gevrNetInsidePlayerProp). It once did not; a guard walked into
the guest and his aim at a target in his own body swung 40 degrees a tick
(1 run in 4 or 5 failed, 2026-12-20).
GEVR_PC_EXE_DIR names the folder with a built GoldenEyeVR.exe; the ROM is
GEVR_GE_ROM, or the main checkout's. Windows only. About a minute and a half.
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
    cmd = [sys.executable, str(ROOT / "tools" / "gevr_coop_playtest.py"), exe_dir, "--scenario", "guardaim"]
    if os.environ.get("GEVR_GE_ROM"):
        cmd += ["--rom", os.environ["GEVR_GE_ROM"]]
    return subprocess.call(cmd, cwd=ROOT)


if __name__ == "__main__":
    sys.exit(main())
