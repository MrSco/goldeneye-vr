"""A player stays in the house, and Escape pauses on a PC (owner, 2026-12-08, a Horde round in his
scanned house with a PC joiner: "the PC player that joined as a client can go through the windows
and doors out into the level, and we shouldn't let that happen"; and "I didn't see how to quit
being a player and just spectate once I was in the game": he looked with Escape, which only gave
the mouse back). Played on the hidden PC build with the fixture house (port/tests/house_fixture.txt)
in Facility:

  a. Bond stands in room 0 facing its door out (x 1.0..1.9 m on the wall z 0) and walks at it
     for four seconds: he reaches the door and stops on its line, never on the stub past it that
     guards come in by (gevr_house_level.h gevrHouseLevelTileIsStub, bondview2.c); the game says
     "stopped at a door out".
  b. Escape opens the pause: Bond, told to walk back, stays put (a solo mission's pause stops it).
  c. Escape again closes it: the same walk takes him back into the room.

Needs a PC build and the ROM, found as test_split_playtest.py finds them.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from test_boot_straight import logs, prepare
from test_split_playtest import find_build, find_rom

ROOT = Path(__file__).resolve().parents[2]
PLACED = r'house: \d+ tiles on \d+ floors added to the stan at (-?\d+) (-?\d+) (-?\d+) cm'
WHERE = r'cheathook: where: at (-?\d+) (-?\d+) (-?\d+) '


def write_aside(folder, name, text):
    """a control file the game deletes once read, written aside and renamed in"""
    end = time.time() + 10
    while (folder / name).exists() and time.time() < end:
        time.sleep(0.1)
    tmp = folder / (name + '.tmp')
    tmp.write_text(text)
    os.replace(tmp, folder / name)


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('SKIP: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 0
    temp = Path(tempfile.mkdtemp(prefix='gevr-house-door-out-'))
    folder = temp / 'facility'
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    def where():
        """Bond's spot (x, y, z), asked once more"""
        before = len(re.findall(WHERE, logs(folder)))
        write_aside(folder, 'gevr_cheat.txt', 'where\n')
        end = time.time() + 10
        while time.time() < end:
            found = re.findall(WHERE, logs(folder))
            if len(found) > before:
                return tuple(float(v) for v in found[-1])
            time.sleep(0.2)
        return None

    def keys(line, secs):
        write_aside(folder, 'gevr_script.txt', line + '\n')
        time.sleep(secs)

    cmd, env, flags = prepare(build, rom, folder, '5000 pad start 100\n6500 pad start 100\n180000 quit\n')
    cmd += ['--no-launcher', '--boot-stage', '34', '--house', str(ROOT / 'port/tests/house_fixture.txt')]
    with open(folder / 'out.txt', 'wb') as out:
        game = subprocess.Popen(cmd, cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags)
        try:
            start, placed = time.time(), None
            while game.poll() is None and time.time() - start < 90 and not placed:
                placed = re.search(PLACED, logs(folder))
                time.sleep(0.5)
            check('the house goes into Facility', placed is not None)
            if placed:
                x, y, z = (float(v) for v in placed.groups())
                while game.poll() is None and time.time() - start < 120 and 'stage: loading: first frame waited' not in logs(folder):
                    time.sleep(0.5)
                time.sleep(10)   # past the intro the script's STARTs skip
                # house (1.45, 1.0) in room 0, facing -z: the door out at z 0 (ahead is (-sin, cos))
                write_aside(folder, 'gevr_warp.txt', f'at {x + 145:.0f} {y:.0f} {z + 100:.0f} 180\n')
                time.sleep(2)
                p0 = where()
                keys('0 key W 4000', 6)
                p1 = where()
                check('a. Bond is warped into room 0', p0 is not None and abs(p0[2] - (z + 100)) < 15, f'{p0}')
                hz = (p1[2] - z) / 100.0 if p1 else None
                check('a. he walks up to the door out', p0 is not None and p1 is not None and p1[2] < p0[2] - 50,
                      f'{p0} -> {p1}')
                check('a. and stops on its line, never on the stub past it', hz is not None and hz > -0.15,
                      f'house z {hz:.2f} m' if hz is not None else 'no spot')
                check('a. the game says so', 'stopped at a door out of the house' in logs(folder))
                keys('0 key Escape 100', 1.5)
                check('b. Escape is START in play', 'input: Escape is START in play' in logs(folder))
                keys('0 key S 2000', 3)
                p2 = where()
                check('b. the pause holds Bond: told to walk back, he stays',
                      p1 is not None and p2 is not None and abs(p2[2] - p1[2]) < 5, f'{p1} -> {p2}')
                keys('0 key Escape 100', 1.5)
                keys('0 key S 2000', 3)
                p3 = where()
                check('c. Escape again closes it: the walk takes him back in',
                      p2 is not None and p3 is not None and p3[2] > p2[2] + 50, f'{p2} -> {p3}')
        finally:
            game.kill()
            game.wait()
    if failed:
        print(f'run folder kept: {temp}')
    else:
        shutil.rmtree(temp, ignore_errors=True)
    print('FAIL' if failed else 'PASS: a player stops at the house\'s doors out; Escape pauses and goes on')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
