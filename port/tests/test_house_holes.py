"""The scanned home hides the guards behind it (docs/house-mixed-reality.md, step 4), played on the hidden PC build.

Over passthrough, the real walls, floors and furniture are what the player sees, so the house's
see-through surfaces (port/src/gevr_house_occlude.c, drawn before the level by
src/game/gevr_house_setup.c gevrHouseOccludeDepth, clear and writing depth) keep every pixel of
a guard that stands behind one from being drawn. On the PC,
GEVR_HOUSE_HOLES turns them on for --house, and the cut shows as the clear colour.

The fixture house goes into Facility. GEVR_HOUSE_STAND stands a guard still in the kitchen and
logs a spot in the living room facing him; Bond is warped there. Three runs:
 - across the wall between the rooms, the surfaces off: the guard shows (no BG is drawn);
 - the same with them on: he is cut;
 - through the door between the rooms, on: he shows;
 - across the wall, on, Bond firing at it: the shots stop at the real wall and mark it
   (house: mark lines, gevr_house_decal.h), the guard behind still cut.
Needs a PC build and the ROM, found as test_split_playtest.py finds them.
"""
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from test_boot_straight import logs, prepare
from test_split_playtest import find_build, find_rom

ROOT = Path(__file__).resolve().parents[2]
# house metres: the guard in the kitchen, Bond in the living room; the wall between them runs
# along x = 5 .. 5.12 with its door at z 1.5 .. 2.4 (port/tests/house_fixture.txt)
WALL = (6.5, 0.7, 2.0, 0.7)
DOOR = (6.5, 1.95, 2.0, 1.95)


def read_bmp(path):
    """an uncompressed 24- or 32-bit BMP: (width, height, rows of (r, g, b) top first)"""
    data = Path(path).read_bytes()
    offset, = struct.unpack_from('<I', data, 10)
    width, height, _, bpp = struct.unpack_from('<iiHH', data, 18)
    step = bpp // 8
    stride = (width * step + 3) & ~3
    rows = []
    for y in range(abs(height)):
        row = y if height < 0 else abs(height) - 1 - y
        base = offset + row * stride
        rows.append([(data[base + x * step + 2], data[base + x * step + 1], data[base + x * step]) for x in range(width)])
    return width, abs(height), rows


def figure_pixels(path):
    """pixels in the middle of the view (where the guard's head and chest are) that are neither the
    level's fog colour (nothing drawn: no BG in the house) nor the cut's black, leaving out the
    crosshair and, below it, the gun"""
    width, height, rows = read_bmp(path)
    counts = {}
    for x in range(0, width, 4):   # the fog: the commonest colour along a row high in the view
        counts[rows[height // 5][x]] = counts.get(rows[height // 5][x], 0) + 1
    fog = max(counts, key=counts.get)
    count = 0
    for y in range(height // 4, height * 3 // 5):
        for x in range(width * 3 // 8, width * 5 // 8):
            if abs(x - width // 2) < 14 and abs(y - height // 2) < 14:
                continue
            r, g, b = rows[y][x]
            if r + g + b > 30 and abs(r - fog[0]) + abs(g - fog[1]) + abs(b - fog[2]) > 30:
                count += 1
    return count


FIRE = '11000 axis righttrigger 1 120\n11800 axis righttrigger 1 120\n12600 axis righttrigger 1 120\n'


def stand(build, rom, folder, spot, holes, fire=False):
    """Bond looks at a guard standing still (firing at him if asked): the screenshot's path and the log"""
    cmd, env, flags = prepare(build, rom, folder,
                              '5000 pad start 100\n6500 pad start 100\n' + (FIRE if fire else '') + '14000 shot look\n15000 quit\n',
                              env_extra={'GEVR_HOUSE_STAND': ' '.join(str(v) for v in spot)})
    cmd += ['--no-launcher', '--boot-stage', '34', '--house', str(ROOT / 'port/tests/house_fixture.txt')]
    if holes:
        env['GEVR_HOUSE_HOLES'] = '1'
    warp = Path(folder) / 'gevr_warp.txt'
    with open(Path(folder) / 'out.txt', 'wb') as out:
        game = subprocess.Popen(cmd, cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags)
        start, warped = time.time(), False
        try:
            while game.poll() is None and time.time() - start < 60:
                watch = re.search(r'house stand: watch (at -?\d+ -?\d+ -?\d+ -?\d+)', logs(folder))
                if watch and not warped:
                    warp.write_bytes(watch.group(1).encode() + b'\n')   # the game deletes it once read
                    warped = True
                time.sleep(0.25)
            if game.poll() is None:
                game.kill()
        finally:
            game.wait()
    return Path(folder) / 'shots' / 'look.bmp', logs(folder)


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('SKIP: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 0
    temp = Path(tempfile.mkdtemp(prefix='gevr-house-holes-'))
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    seen = {}
    marks = []
    for name, spot, holes, fire in (('wall, off', WALL, False, False), ('wall, on', WALL, True, False),
                                    ('door, on', DOOR, True, False), ('wall, fired at', WALL, True, True)):
        shot, log = stand(build, rom, temp / name.replace(', ', '-'), spot, holes, fire)
        if fire:
            marks = re.findall(r'house: mark \d+ \(impact \d+\) at (-?[\d.]+) (-?[\d.]+) (-?[\d.]+) '
                               r'facing (-?[\d.]+) (-?[\d.]+) (-?[\d.]+)', log)
        check(f'{name}: the guard stands', 'house stand: guard at' in log)
        check(f'{name}: the screenshot is taken', shot.exists())
        if holes:
            made = re.search(r'house: (\d+) see-through triangles', log)
            check(f'{name}: the see-through surfaces are built', made is not None and int(made.group(1)) > 50,
                  made.group(0) if made else 'no line')
        seen[name] = figure_pixels(shot) if shot.exists() else 0
    print(f"figure pixels: {seen}", flush=True)
    check('across the wall, surfaces off: the guard shows', seen['wall, off'] > 200, str(seen['wall, off']))
    check('across the wall, surfaces on: he is cut', seen['wall, on'] < seen['wall, off'] * 0.1, str(seen['wall, on']))
    check('through the door, surfaces on: he shows', seen['door, on'] > 200, str(seen['door, on']))
    # the living room's face of the wall is x = 5, facing it (-x), between the floor and the ceiling
    on_wall = [m for m in marks if abs(float(m[0]) - 5.0) < 0.02 and float(m[3]) < -0.99 and 0.0 < float(m[1]) < 2.5]
    check('fired at the wall: each shot marks the real wall', len(marks) >= 2 and len(on_wall) == len(marks),
          f'{len(on_wall)} of {len(marks)} marks on it: {marks[:3]}')
    check('fired at the wall: the guard behind it stays cut', seen['wall, fired at'] < seen['wall, off'] * 0.1,
          str(seen['wall, fired at']))
    if failed:
        print(f'run folder kept: {temp}')
    else:
        shutil.rmtree(temp, ignore_errors=True)
    print('FAIL' if failed else 'PASS: the scanned walls hide the guards behind them, their doors do not')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
