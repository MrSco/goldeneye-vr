"""A guard walks up the house's stair (docs/house-mixed-reality.md, guards on stairs), played on
the hidden PC build.

The test house (house_fixture.inc.h) with its scanned mesh (house_stair_mesh.inc.h: a stair of
13 treads from the living room up a stairwell to the bedroom) goes into Facility with --house.
The house file has no stair lines: the game finds the stair in the mesh as the Quest does
(gevr_house_stairs.c), cuts both floors on its grid and joins them (gevr_house_tiles.c), and
links the pads up it (gevr_house_pads.c). GEVR_HOUSE_WALK=floors (src/game/gevr_house_setup.c)
spawns a guard on a ground floor pad and sends him with the game's own chrGoToPad to a bedroom
pad the fewest links up. He must take the order, climb the treads on GoldenEye's own stan walk
(the ground under him rising with them), and reach the bedroom pad at its floor's height, never
off the house's tiles.
Needs a PC build and the ROM, found as test_split_playtest.py finds them.
"""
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


def stairs_house(folder):
    """the test house and its mesh, as a --house file (the stair left for the game to find)"""
    cc = shutil.which('gcc') or 'gcc'
    maker = folder / 'house_stairs_save.c'
    maker.write_text('#include "gevr_house.h"\n#include <stdio.h>\n#include "house_fixture.inc.h"\n'
                     '#include "house_stair_mesh.inc.h"\n'
                     'int main(int c, char **v) { GevrHouse h; (void)c; build(&h, 1);\n'
                     '    if (addStairMesh(&h) != 0) return 1; return gevrHouseSave(&h, v[1]); }\n', encoding='utf-8')
    exe = folder / 'house_stairs_save'
    subprocess.run([cc, '-std=c11', '-I' + str(ROOT / 'port/include'), '-I' + str(ROOT / 'port/tests'), str(maker),
                    str(ROOT / 'port/src/gevr_house.c'), '-lm', '-o', str(exe)], check=True)
    path = folder / 'house_stairs.txt'
    subprocess.run([str(exe), str(path)], check=True)
    return path


def walk(build, rom, folder, house, stage):
    # START twice skips the intro (the guard waits for Bond's own view)
    cmd, env, flags = prepare(build, rom, folder, '5000 pad start 100\n6500 pad start 100\n90000 quit\n')
    cmd += ['--no-launcher', '--boot-stage', str(stage), '--house', str(house)]
    env['GEVR_HOUSE_WALK'] = 'floors'
    warp = Path(folder) / 'gevr_warp.txt'
    with open(Path(folder) / 'out.txt', 'wb') as out:
        game = subprocess.Popen(cmd, cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags)
        start, warped = time.time(), False
        try:
            while game.poll() is None and time.time() - start < 100:
                text = logs(folder)
                watch = re.search(r'house walk: watch (at -?\d+ -?\d+ -?\d+ -?\d+)', text)
                if watch and not warped:
                    warp.write_bytes(watch.group(1).encode() + b'\n')
                    warped = True
                if re.search(r'house walk: (arrived|not there|the guard is gone|no guard|chrGoToPad\(\d+\) refused)', text):
                    break
                time.sleep(0.5)
        finally:
            game.kill()
            game.wait()
    return logs(folder)


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('SKIP: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 0
    temp = Path(tempfile.mkdtemp(prefix='gevr-house-stairs-'))
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    house = stairs_house(temp)
    (temp / 'facility').mkdir()
    log = walk(build, rom, temp / 'facility', house, 34)
    stair = re.search(r'house: stair 0 from (-?[\d.]+) m up to (-?[\d.]+) m', log)
    check('the game finds the stair in the mesh', stair is not None and abs(float(stair.group(1))) < 0.05
          and abs(float(stair.group(2)) - 2.8) < 0.05, stair.group(0) if stair else 'no stair line')
    joins = re.search(r'house: 1 stairs, (\d+) joins between floors', log)
    check('the two floors join at the stair', joins is not None and int(joins.group(1)) > 0,
          joins.group(0) if joins else 'no joins line')
    placed = re.search(r'house: \d+ tiles on 2 floors added to the stan at .*rooms (\d+)\.\.(\d+)', log)
    check('the house goes into Facility', placed is not None)
    pick = re.search(r'house walk: auto picks house pad (\d+) \(room (\d+)\) to (\d+) \(room (\d+)\), ([\d.]+) m apart', log)
    check('a ground floor pad and a bedroom pad its links reach', pick is not None and pick.group(2) != '2'
          and pick.group(4) == '2', pick.group(0) if pick else 'no pick')
    check('a guard spawns on the house pad', 'house walk: guard on house pad' in log)
    check('chrGoToPad takes the order', re.search(r'chrGoToPad\(\d+\) took it', log) is not None)
    arrived = re.search(r'house walk: arrived at house pad \d+ at tick (\d+), (\d+) steps off the house, '
                        r'at (-?\d+) (-?\d+) (-?\d+) \(ground (-?\d+), pad (-?\d+)\)', log)
    check('the guard gets upstairs', arrived is not None,
          '' if arrived else next((l for l in log.splitlines() if 'not there' in l), 'no arrival line'))
    check('never on a tile of the level\'s own rooms', arrived is not None and arrived.group(2) == '0')
    if arrived:
        # the ground under him at the bedroom pad's height (2.8 m: 280 world cm), give or take the
        # top tread's (the stair's top cells meet the floor above)
        check('he gets there at the bedroom\'s height', abs(int(arrived.group(6)) - int(arrived.group(7))) <= 45,
              f'ground {arrived.group(6)}, pad {arrived.group(7)}')
    # on the way, the ground under him: the living room's, then the treads' on the way up (above
    # the living room's: the house stands on the level's ground, step 10, -478 in Facility)
    grounds = [float(m.group(1)) for m in re.finditer(r'house walk: at -?\d+ -?\d+ -?\d+ \(ground (-?\d+)\)', log)]
    check('the ground under him rises up the treads', len(grounds) >= 2
          and any(40 < g - grounds[0] < 260 for g in grounds), ' '.join(f'{g:.0f}' for g in grounds))
    if failed:
        print(f'run folder kept: {temp}')
    else:
        shutil.rmtree(temp, ignore_errors=True)
    print('FAIL' if failed else 'PASS: a guard walks up the house\'s stair on its tiles and pads')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
