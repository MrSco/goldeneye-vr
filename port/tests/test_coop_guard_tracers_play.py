"""Online co-op: the guards' shots draw their tracers on every screen (owner 2026-12-20).

After a teammate's tracers (test_coop_tracers_play.py) the owner asked about "enemy
tracers" online. The host runs the guards: their fire (chraction.c) makes the guard's
beam there, which weaponRenderTracers draws for every character. A client runs no
guard's fire: its puppet (net_coop.c netCoopPuppetTick) showed the host's fire as the
flash and the sound only, and had no beam, so a client never saw a guard's tracer. The
host now sends, with the guard's state, where each beam the guard's shot made went,
and the client makes it from its puppet's gun to there with the cartridge's own
CapBeamLengthAndDecideIfRendered (its length and its chance to show).

tools/gevr_coop_playtest.py --scenario guardtracers hosts and joins Dam on this
computer. Four guards the host spawns at its start get rifles and the chase and fire
at the player 10 m ahead, the other player watching from 3 m behind it: first at the
host, the client watching, then the other way round. On the watcher: its machine makes
the guards' beams ("tracer: guard N hand H's shot (on the host) ... makes its beam"),
its view draws them ("tracer: player W's view draws guard N ...", with the shot's line
on its screen), and in one of 96 frames shown during the fire a thin orange streak lies
along such a line (12 pixels or more, 12 long, spread across it 1.5 at most), none of
it where three shots before the fire had that colour. The client fails all three on
the tree before the fix; the host passes.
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
    cmd = [sys.executable, str(ROOT / "tools" / "gevr_coop_playtest.py"), exe_dir, "--scenario", "guardtracers"]
    if os.environ.get("GEVR_GE_ROM"):
        cmd += ["--rom", os.environ["GEVR_GE_ROM"]]
    return subprocess.call(cmd, cwd=ROOT)


if __name__ == "__main__":
    sys.exit(main())
