"""The stairs warning (docs/house-mixed-reality.md, step 6), played on the hidden PC build.

Where the real floor drops away ahead of the player's feet (a stair going down, a landing's open
side, a sunken room), the scan's mesh shows it (port/src/gevr_house_drop.c) and the game draws an
amber glow along the edge (src/game/gevr_house_setup.c houseDrawDrops), after the world.

The fixture house is given a mesh: its floors, with a sunken pit 30 cm deep in the living room.
Bond stands in the living room (GEVR_HOUSE_STAND's spot) and looks down at the pit's edge ahead;
GEVR_HOUSE_DROP puts the headset over his spot (on the PC there is none). With it the edge glows;
without it nothing does; standing in the open kitchen, away from any drop, nothing does either.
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
from test_house_holes import read_bmp
from test_split_playtest import find_build, find_rom

ROOT = Path(__file__).resolve().parents[2]
# the guard in the kitchen, Bond in the living room facing him (+x), the pit 0.6 m ahead of him
SPOT = (6.5, 0.7, 2.0, 0.7)
PIT = (2.6, 0.3, 4.0, 1.3)


def house_with_mesh(path):
    """port/tests/house_fixture.txt and a mesh of its floors, the living room's with the pit"""
    rects = [(0, 0, PIT[0], 4, 0.0), (PIT[2], 0, 5, 4, 0.0), (PIT[0], 0, PIT[2], PIT[1], 0.0),
             (PIT[0], PIT[3], PIT[2], 4, 0.0), (PIT[0], PIT[1], PIT[2], PIT[3], -0.3), (5.12, 0, 8, 4, 0.0)]
    verts, tris = [], []
    for x0, z0, x1, z1, y in rects:
        b = len(verts)
        verts += [(x0, y, z0), (x0, y, z1), (x1, y, z1), (x1, y, z0)]   # faces up
        tris += [(b, b + 1, b + 2), (b, b + 2, b + 3)]
    text = (ROOT / 'port/tests/house_fixture.txt').read_text().rstrip('\n') + '\n'
    text += f'mesh {len(verts)} {3 * len(tris)}\n'
    text += ''.join(f'v {x:.3f} {y:.3f} {z:.3f}\n' for x, y, z in verts)
    text += ''.join(f't {a} {b} {c}\n' for a, b, c in tris)
    Path(path).write_text(text)


def look(build, rom, folder, house, head):
    """Bond at the spot looking down ahead of him: the screenshot's path and the log"""
    env_extra = {'GEVR_HOUSE_STAND': ' '.join(str(v) for v in SPOT)}
    if head:
        env_extra['GEVR_HOUSE_DROP'] = ' '.join(str(v) for v in head)
    cmd, env, flags = prepare(build, rom, folder,
                              '5000 pad start 100\n6500 pad start 100\n11000 axis righty 1 700\n'
                              '14000 shot look\n15000 quit\n', env_extra=env_extra)
    cmd += ['--no-launcher', '--boot-stage', '34', '--house', str(house)]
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


def amber(path):
    """the glow's pixels: amber (255, 176, 32, part see-through over Facility's dark green fog),
    above the HUD's line (its ammo count is orange). The glow pulses (houseDrawDrops' 0.4 to 1.0),
    so a shot can catch it at its faintest, about (80, 70, 20) over the fog's (16, 32, 16): any
    red over green with little blue counts. Only the bright half counted, and a Linux run under
    the suite's load shot 15 pixels of an edge in plain view (2026-12-11)."""
    width, height, rows = read_bmp(path)
    count = 0
    for y in range(0, height * 3 // 4, 2):
        for x in range(0, width, 2):
            r, g, b = rows[y][x]
            if r > 55 and g > 40 and r > g + 4 and 2 * b < g:
                count += 1
    return count


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('SKIP: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 0
    temp = Path(tempfile.mkdtemp(prefix='gevr-house-drop-'))
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    house = temp / 'house.txt'
    house_with_mesh(house)
    seen = {}
    for name, head in (('by the pit', (SPOT[2], 1.6, SPOT[3])), ('no headset', None), ('in the kitchen', (6.5, 1.6, 3.0))):
        shot, log = look(build, rom, temp / name.replace(' ', '-'), house, head)
        check(f'{name}: the screenshot is taken', shot.exists())
        seen[name] = amber(shot) if shot.exists() else 0
        if head:
            check(f'{name}: the mesh gives the heights', 'house: the mesh\'s heights for the stairs warning' in log)
        if name == 'by the pit':
            edges = re.search(r'house: stairs warning: (\d+) edges within [\d.]+ m of the feet \((-?[\d.]+) (-?[\d.]+) (-?[\d.]+)\)', log)
            check('by the pit: the pit\'s edge is found, at the feet', edges is not None and int(edges.group(1)) >= 10
                  and abs(float(edges.group(3))) < 0.02, edges.group(0) if edges else 'no line')
        if name == 'in the kitchen':
            check('in the kitchen: no edge', 'house: stairs warning:' not in log)
    print(f'amber pixels: {seen}', flush=True)
    check('by the pit: its edge glows', seen['by the pit'] > 300, str(seen['by the pit']))
    check('no headset: nothing glows', seen['no headset'] < 10, str(seen['no headset']))
    check('in the kitchen: nothing glows', seen['in the kitchen'] < 10, str(seen['in the kitchen']))
    if failed:
        print(f'run folder kept: {temp}')
    else:
        shutil.rmtree(temp, ignore_errors=True)
    print('FAIL' if failed else 'PASS: the real floor\'s drops glow ahead of the feet')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
