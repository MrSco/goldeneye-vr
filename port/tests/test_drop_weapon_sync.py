"""Online co-op: Drop weapon, played (Discussion #409 part 2).

The host rule (default On in Co-op and Horde) lets a player drop the weapon in
hand; the drop carries its loaded magazine (or one clip from the pool), every
screen shows it where the host's lies, and a pickup goes through the host so
exactly one player gets the gun and exactly its rounds (gevr_weapondrop.c).
tools/gevr_coop_playtest.py --scenario playerdrop hosts Dam on two hidden copies:

  1. the host drops a loaded KF7: the pool keeps its rounds, the client's copy
     lies where the host's rests;
  2. the client walks onto it: the gun and exactly the dropped rounds, gone on
     the host, which then finds nothing there;
  3. the client drops it back (its own request, spawned by the host): the dropper
     does not take it straight back, the host takes it with exactly its rounds,
     gone on the client;
  4. the host turns the rule off: neither player may drop; back on, the client can;
  5. each player drops a KF7 against a wall, within its reach: standing by it for
     5 s never takes it back; walking away (the host sees it, then the client
     hears it) and back takes it with exactly its rounds; and a teammate standing
     in the toss's way takes the host's drop at once, before it rests;
  6. each player drops its KF7, takes it back and drops it again, three times, with
     only the game's own weapon switches between (the drop's to the next gun, A back
     to the KF7): the owner (2026-12-20) could not drop a gun taken back on the PC, nor
     anything after a weapon switch in VR (the drop read a flag the game never clears
     after a switch). Every round stays its owner's: none made, none lost.

GEVR_PC_EXE_DIR names the folder with a built GoldenEyeVR.exe; the ROM is
GEVR_GE_ROM, or the main checkout's. Windows only. About four minutes.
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
    cmd = [sys.executable, str(ROOT / "tools" / "gevr_coop_playtest.py"), exe_dir, "--scenario", "playerdrop",
           "--timeout", "600"]
    if os.environ.get("GEVR_GE_ROM"):
        cmd += ["--rom", os.environ["GEVR_GE_ROM"]]
    return subprocess.call(cmd, cwd=ROOT)


if __name__ == "__main__":
    sys.exit(main())
