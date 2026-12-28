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
 - a breach in room 0's back wall (GEVR_HOUSE_BREACHES, step 5) with a guard in its doorway:
   shut, the real wall hides everything there; blown open, a room of Facility shows through it
   (gevr_house_slice.c), its grey tiles counted.
 - with both breaches open, the other ways out (the kitchen window on the back breach's wall,
   and the front door under the upstairs breach): each shows the level, all of them one level
   round the house's spot moved the same (step 10, gevr_house_spot.h), and Bond in the house
   stands at the origin of the room list's empty entries for its rooms (bg.c). Bond is warped
   onto his stand spot turned to look at each, the guard standing out of sight.
Needs a PC build and the ROM, found as test_split_playtest.py finds them.
"""
import math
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
# the guard in the doorway of the second breach (room 0's back wall), Bond 2.5 m inside
BREACH = (3.65, 4.3, 3.65, 1.8)
# the ways out of the house, with both breaches open: (the guard's spot, Bond's), the way Bond
# looks (house x, z) and the opening's number. Each shows the level (the owner, 2026-12-08: "the
# quest Mixed Reality view should see the game map level through the doors and windows and
# cracks/holes not nothing at all"), one level round the house's spot through all of them:
#  - the kitchen window (x 6 .. 7.5) is on the back breach's wall (z 4, x 3.65): seen from the
#    kitchen's far corner, along the wall;
#  - the front door (x 1 .. 1.9) is on the wall under the upstairs breach (z 0, x 2.5), looked
#    out of sideways.
OPENINGS = (
    ('window', (1.0, 1.0, 7.85, 3.75), (-1.0, 0.15), 2),
    ('front door', (7.0, 3.5, 1.2, 0.6), (0.8, -1.0), 3),
)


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


def grey_pixels(path, box):
    """level_pixels' grey (Facility's tiles and walls) in box: (left, top, right, bottom) as
    fractions of the view, top down"""
    width, height, rows = read_bmp(path)
    count = 0
    for y in range(int(height * box[1]), int(height * box[3])):
        for x in range(int(width * box[0]), int(width * box[2])):
            r, g, b = rows[y][x]
            if max(r, g, b) - min(r, g, b) < 24 and r + g + b > 150:
                count += 1
    return count


# where an opening Bond looks at straight on lies: the middle of the view, left of the gun
# (lower right) and above the HUD
OPENING_BOX = (0.10, 0.05, 0.56, 0.70)


def level_pixels(path):
    """the grey pixels where the breach is: Facility's tiled floor and walls (the guard is green
    and brown, the cut black, the background the fog's green)"""
    data = Path(path).read_bytes()
    offset = struct.unpack_from('<I', data, 10)[0]
    width, height = struct.unpack_from('<ii', data, 18)
    bpp = struct.unpack_from('<H', data, 28)[0] // 8
    stride = (width * bpp + 3) & ~3
    count = 0
    # where the hole is, left of the gun (lower right) and above the HUD
    for y in range(abs(height) * 5 // 100, abs(height) * 67 // 100):   # bottom-up rows
        row = offset + y * stride
        for x in range(width * 39 // 100, width * 55 // 100):
            b, g, r = data[row + x * bpp], data[row + x * bpp + 1], data[row + x * bpp + 2]
            if max(r, g, b) - min(r, g, b) < 24 and r + g + b > 150:
                count += 1
    return count


def warp_facing(log, way):
    """a gevr_warp.txt "at" line for Bond on his stand spot facing way (house x, z), or None before
    the stand hook has logged it (its "watch" line, which faces the guard)"""
    watch = re.search(r'house stand: watch at (-?\d+) (-?\d+) (-?\d+) -?\d+', log)
    if not watch:
        return None
    # the stand hook's facing: atan2(-dx, dz) in degrees (gevr_house_setup.c houseTestStand)
    yaw = math.degrees(math.atan2(-way[0], way[1]))
    return 'at {} {} {} {:.0f}'.format(*watch.groups(), yaw)


def stand(build, rom, folder, spot, holes, fire=False, breaches=None, way=None):
    """Bond looks at a guard standing still (firing at him if asked), or from his spot the given
    way (house x, z): the screenshot's path and the log"""
    cmd, env, flags = prepare(build, rom, folder,
                              '5000 pad start 100\n6500 pad start 100\n10500 wait warphook: \n' + (FIRE if fire else '')
                              + '14000 shot look\n15000 quit\n',
                              env_extra={'GEVR_HOUSE_STAND': ' '.join(str(v) for v in spot)})
    cmd += ['--no-launcher', '--boot-stage', '34', '--house', str(ROOT / 'port/tests/house_fixture.txt')]
    if holes:
        env['GEVR_HOUSE_HOLES'] = '1'
    if breaches is not None:
        env['GEVR_HOUSE_BREACHES'] = str(breaches)
    warp = Path(folder) / 'gevr_warp.txt'
    with open(Path(folder) / 'out.txt', 'wb') as out:
        game = subprocess.Popen(cmd, cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags)
        start, warped = time.time(), False
        try:
            while game.poll() is None and time.time() - start < 60:
                watch = re.search(r'house stand: watch (at -?\d+ -?\d+ -?\d+ -?\d+)', logs(folder))
                line = watch.group(1) if watch and way is None else warp_facing(logs(folder), way) if watch else None
                if line and not warped:
                    warp.write_bytes(line.encode() + b'\n')   # the game deletes it once read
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
    # a breach (step 5): the fixture's second (room 0's back wall, z 4) seen from inside, a guard
    # in its doorway. Shut, the real wall stands (the see-through surface clears it); blown open,
    # the hole shows a room of the level through one of its doorways (gevr_house_slice.c)
    grey = {}
    for name, n in (('breach, shut', 0), ('breach, open', 2)):
        shot, log = stand(build, rom, temp / name.replace(', ', '-'), BREACH, True, breaches=n)
        check(f'{name}: the screenshot is taken', shot.exists())
        grey[name] = level_pixels(shot) if shot.exists() else 0
        if n:
            blown = set(re.findall(r'house: breach \(opening (\d+)\) blown open', log))
            check(f'{name}: the first {n} are blown open', len(blown) == n, str(sorted(blown)))
            check(f'{name}: it shows the level round the house', re.search(r'house: breach 1 shows the level round the house', log) is not None)
            check(f'{name}: the house stands at one spot of the level',
                  re.search(r'house: stands in the level at -?\d+ -?\d+ -?\d+ cm \(ground -?\d+, score -?\d+, open', log) is not None)
    check('a shut breach is the real wall: no level behind it', grey['breach, shut'] < 50, str(grey['breach, shut']))
    check('a blown breach shows the level behind it', grey['breach, open'] > 400, str(grey['breach, open']))
    # the ways out, both breaches open: each shows its side of the level round the house
    moves = set()
    for name, spot, way, opening in OPENINGS:
        shot, log = stand(build, rom, temp / name.replace(' ', '-'), spot, True, breaches=2, way=way)
        check(f'{name}: the screenshot is taken', shot.exists())
        check(f'{name}: both breaches are blown open',
              len(set(re.findall(r'house: breach \(opening (\d+)\) blown open', log))) == 2)
        kind = 'door' if 'door' in name else 'window'
        check(f'{name}: it shows the level round the house',
              re.search(rf'house: {kind} {opening} out shows the level round the house', log) is not None)
        moves.add(tuple(sorted(set(re.findall(r'house: \d+ ways out show the level round its spot, .* moved (-?\d+) (-?\d+) (-?\d+)', log)))))
        n = grey_pixels(shot, OPENING_BOX) if shot.exists() else -1
        check(f'{name}: the level shows through it', n > 400, str(n))
        # a house room's entry in the level's room list (bg.c): Bond's model position read past the
        # list's end, a different number each run, and an opening's quad failed its range check
        # (2026-12-08: the window showed nothing in about half the runs)
        check(f"{name}: the room list holds the house's rooms", "bg: the room list holds the house's rooms too" in log)
        placed = re.findall(r'house: Bond in its room \d+, model position (\S+) (\S+) (\S+)', log)
        check(f'{name}: Bond in the house stands at the origin', placed and all(v == ('0', '0', '0') for v in placed), str(placed[:3]))
    # one level round the house, not a view of its own out of each (owner 2026-12-08: "it looks like
    # the windows and doors are drawing their own views")
    check('every way out shows the level moved the same', len(moves) == 1 and len(next(iter(moves))) == 1, str(moves))
    # the doorway between the rooms is not a way out: the kitchen beyond it, no level
    check('the doorway between the rooms has no slice', not re.search(r'house: door [01] out shows', log))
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
