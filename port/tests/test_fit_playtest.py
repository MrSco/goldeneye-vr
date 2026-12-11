"""Fit window, played: tools/gevr_fit_playtest.py on the PC build.

The hidden PC game on Dam: 16:9 in a 21:9 window keeps its bars, Fit window
fills that window edge to edge, and a 32:9 window stops at 64:27. Needs a PC
build and the ROM, found as test_split_playtest.py finds them; without them it
skips.
"""
import subprocess
import sys
from pathlib import Path

from test_split_playtest import ROOT, find_build, find_rom


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('SKIP: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 0
    return subprocess.run([sys.executable, str(ROOT / 'tools' / 'gevr_fit_playtest.py'), str(build), '--rom', str(rom)]).returncode


if __name__ == '__main__':
    sys.exit(main())
