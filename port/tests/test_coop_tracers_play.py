"""Online co-op: a teammate's shots draw their tracer on the other screen (owner 2026-12-20).

The owner, a Quest and a PC playing co-op: "can't see coop teammates shot tracers...
just their bullet impacts", from both sides. Online each machine fires the other
players' copies in their undrawn view pass (lv.c gevrViewPass), which traces the
shot, so its impact, sparks and sound came; but a player's body gets its tracer
from gunUpdateAndFire's gunCreateBeamForHand, which runs only for a view drawn on
that machine, so no copy ever had one (deathmatch and the other online modes the
same, and the bots, which every machine, the host too, fires in that pass). The pass now makes the body's beam
from its gun to where the shot struck (gunfire.c gevrCopyBeamEnd), as Dab's Mod
draws a remote player's (its netevents.c, from the puppet's muzzle to the hit).

tools/gevr_coop_playtest.py --scenario tracers hosts and joins Dam on this computer.
The client fires a KF7 with the host standing beside it facing the same way, then
the other way round. On the watcher: its copy of the shooter makes the body's beam
("tracer: player N hand 0's shot ... makes its body's beam"), its view draws it
("tracer: player W's view draws player N ...", with the shot's line on its screen),
and the tracer is on the screen: in one of 96 frames shown during the burst, a thin
orange streak lying along that line (12 pixels or more, 12 long, spread across it
1.5 at most), none of it where three shots before the burst had that colour. The
v0.6.4 release fails every one of these: impacts, no tracer.
GEVR_PC_EXE_DIR names the folder with a built GoldenEyeVR.exe; the ROM is
GEVR_GE_ROM, or the main checkout's. Windows only. About a minute.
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
    cmd = [sys.executable, str(ROOT / "tools" / "gevr_coop_playtest.py"), exe_dir, "--scenario", "tracers"]
    if os.environ.get("GEVR_GE_ROM"):
        cmd += ["--rom", os.environ["GEVR_GE_ROM"]]
    return subprocess.call(cmd, cwd=ROOT)


if __name__ == "__main__":
    sys.exit(main())
