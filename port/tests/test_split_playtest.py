"""Couch co-op split screen, played (#391): tools/gevr_split_playtest.py on the PC build.

Two virtual pads in one hidden copy: each player's watch leaves the other's world
drawn, player 2's pad drives player 2's watch, the watch keeps its shape in a half
view, and guards advance once a tick however many views draw them. Needs a PC build
(GEVR_PC_BUILD, tools/build_pc.py's default, or build/pc-*) and the ROM (GEVR_GE_ROM,
or the main checkout's "007 - GoldenEye.z64"); without them it skips.
"""
import glob
import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def find_build():
    dirs = []
    if os.environ.get('GEVR_PC_BUILD'):
        dirs.append(Path(os.environ['GEVR_PC_BUILD']))
    sys.path.insert(0, str(ROOT / 'tools'))
    try:
        import build_pc
        dirs.append(Path(build_pc.default_build_dir()))
    except Exception:
        pass
    dirs += [Path(d) for d in sorted(glob.glob(str(ROOT / 'build' / 'pc-*')), key=os.path.getmtime, reverse=True)]
    for d in dirs:
        if (d / 'GoldenEyeVR.exe').is_file() or (d / 'GoldenEyeVR').is_file():
            return d
    return None


def find_rom():
    for p in (os.environ.get('GEVR_GE_ROM'), ROOT / '007 - GoldenEye.z64',
              Path(os.environ.get('USERPROFILE', '~')) / 'Documents/other_projects/goldeneye-vr/007 - GoldenEye.z64'):
        if p and Path(p).is_file():
            return Path(p)
    return None


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('SKIP: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 0
    r = subprocess.run([sys.executable, str(ROOT / 'tools' / 'gevr_split_playtest.py'), str(build), '--rom', str(rom)])
    return r.returncode


if __name__ == '__main__':
    sys.exit(main())
