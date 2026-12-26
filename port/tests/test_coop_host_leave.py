"""Online co-op: the host's game ends mid-mission and the guest plays on as host.

Reports #62 and #63 (one Windows player, v0.5.27 and v0.5.34): each time the
host's game went away mid-match (the host sent nothing for 30 s, or its peer
timed out), this player's copy took the match over and then ended with no
record 5 to 50 s later. tools/gevr_coop_playtest.py --scenario hostleave hosts
Dam on two hidden copies, kills the host's process (a crash, not a clean
quit), and has the client take the match over and fight three waves of armed
guards for 45 s as the new host. Then --scenario hostleavemenu: the host goes
at the briefing, and the client takes over, starts Dam itself and plays 20 s
(#63's order). Then --scenario hoststops (owner 2026-12-26): the host stops hosting
from its Hosting page, and the client, hosting now, gets that page with B and stops
too, back in the folder (it read no input and only quitting the game got out). Each
must take over, keep running, and log no crash or unexpected error.
GEVR_PC_EXE_DIR names the folder with a built GoldenEyeVR.exe; the ROM is
GEVR_GE_ROM, or the main checkout's. Windows only. About five minutes.
"""
# gevr_run_tests: only on windows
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
    for scenario in ("hostleave", "hostleavemenu", "hoststops"):
        cmd = [sys.executable, str(ROOT / "tools" / "gevr_coop_playtest.py"), exe_dir, "--scenario", scenario]
        if os.environ.get("GEVR_GE_ROM"):
            cmd += ["--rom", os.environ["GEVR_GE_ROM"]]
        print(f"--- {scenario}", flush=True)
        failed |= subprocess.call(cmd, cwd=ROOT) != 0
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
