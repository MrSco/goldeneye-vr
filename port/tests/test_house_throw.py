"""Thrown things meet the scanned house's walls and floors, played on the hidden PC build.

The house has no BG triangles: its rooms are stan tiles only. A thrown mine, grenade or knife
(gun.c makes every throw a sticky projectile) moves in propobj.c handles_projectile_motion,
which tests the level's BG triangles and props, and walks the stan only to keep its tile. In
the house nothing stopped it: it crossed a wall's tile edge, left the stan, and fell into the
theme level far below (owner, 2026-12-07: a proximity mine thrown at a wall went through it and
blew up 110 m under the house). The house's own surfaces, as shots meet them
(gevr_house_setup.c gevrHouseThrowHit), are its BG now.

The fixture house (port/tests/house_fixture.txt) goes into Facility. GEVR_HOUSE_STAND stands a
guard out of the way in the kitchen and logs Bond's spot in the living room; Bond is warped
there facing the way asked, holds the item (gevr_cheat.txt "hold<N>") and throws it (the
trigger). Where it comes to rest is logged ("house: thrown item ..."). Three runs:
 - a proximity mine at the wall between the rooms (x = 5): it sticks to the wall's living-room
   face, facing -x, between the floor and the ceiling;
 - a proximity mine thrown down: it sticks to the floor (y 0, facing up), on the real floor;
 - a grenade at the same wall: it bounces off and settles on the living room's floor.
None may end up under the house or past the wall.
Needs a PC build and the ROM, found as test_split_playtest.py finds them.
"""
import math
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
ITEM_GRENADE, ITEM_PROXIMITYMINE = 26, 28
# house metres (port/tests/house_fixture.txt): the guard in the kitchen's far corner, out of the
# way; Bond in the living room 1.4 m from the wall between the rooms (x 5, its door at z 1.5 ..
# 2.4), or in the middle of the room for the floor
GUARD = (7.5, 3.5)
NEAR_WALL = (3.6, 0.7)
MIDDLE = (2.5, 1.2)
REST = re.compile(r'house: thrown item (\d+) (stuck to the house|stuck to the level|stuck to a prop|settled) at '
                  r'-?\d+ -?\d+ -?\d+ \(house (-?[\d.]+) (-?[\d.]+) (-?[\d.]+)\) facing (-?[\d.]+) (-?[\d.]+) (-?[\d.]+)')


def throw(build, rom, folder, item, spot, way, look_down=False):
    """Bond on spot facing way (house x, z) throws item: the log"""
    cmd, env, flags = prepare(build, rom, folder, '5000 pad start 100\n6500 pad start 100\n90000 quit\n',
                              env_extra={'GEVR_HOUSE_STAND': f'{GUARD[0]} {GUARD[1]} {spot[0]} {spot[1]}'})
    cmd += ['--no-launcher', '--boot-stage', '34', '--house', str(ROOT / 'port/tests/house_fixture.txt')]
    folder = Path(folder)
    with open(folder / 'out.txt', 'wb') as out:
        game = subprocess.Popen(cmd, cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags)
        start, step, at = time.time(), 0, 0.0
        try:
            while game.poll() is None and time.time() - start < 90:
                text = logs(folder)
                watch = re.search(r'house stand: watch at (-?\d+) (-?\d+) (-?\d+) -?\d+', text)
                if step == 0 and watch:
                    # the stand hook's facing: atan2(-dx, dz) in degrees (gevr_house_setup.c houseTestStand)
                    yaw = math.degrees(math.atan2(-way[0], way[1]))
                    (folder / 'gevr_warp.txt').write_text('at {} {} {} {:.0f}\n'.format(*watch.groups(), yaw))
                    step, at = 1, time.time()
                elif step == 1 and 'warphook:' in text and time.time() - at > 1.0 or step == 1 and time.time() - at > 4.0:
                    (folder / 'gevr_cheat.txt').write_text(f'invincible maxammo hold{item}\n')
                    step, at = 2, time.time()
                elif step == 2 and f'cheathook: hold item {item}' in text and time.time() - at > 1.5:
                    # the gun hand comes up, then the throw (looking at the floor first for it)
                    script = ('0 axis righty 1 1500\n2000 axis righttrigger 1 250\n' if look_down
                              else '500 axis righttrigger 1 250\n')
                    (folder / 'gevr_script.txt').write_text(script)
                    step, at = 3, time.time()
                elif step == 3 and (REST.search(text) or time.time() - at > 15):
                    time.sleep(1.0)
                    break
                time.sleep(0.25)
        finally:
            if game.poll() is None:
                game.kill()
            game.wait()
    return logs(folder)


def rests(log, item):
    """where item came to rest: (how, house x, y, z, normal x, y, z) for each time"""
    return [(m.group(2), *(float(v) for v in m.groups()[2:])) for m in REST.finditer(log) if int(m.group(1)) == item]


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('SKIP: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 0
    temp = Path(tempfile.mkdtemp(prefix='gevr-house-throw-'))
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    # a mine at the wall: on the living room's face of it (x = 5, facing -x), off the floor
    log = throw(build, rom, temp / 'mine-wall', ITEM_PROXIMITYMINE, NEAR_WALL, (1.0, 0.0))
    check('wall: Bond holds the mine', f'cheathook: hold item {ITEM_PROXIMITYMINE}' in log)
    got = rests(log, ITEM_PROXIMITYMINE)
    first = got[0] if got else None
    check('wall: the mine sticks to the house', first is not None and first[0] == 'stuck to the house', str(got[:3]))
    check('wall: on the wall\'s face, facing the thrower',
          first is not None and abs(first[1] - 5.0) < 0.05 and first[4] < -0.95 and 0.05 < first[2] < 2.5, str(first))
    check('wall: never past the wall or under the house',
          bool(got) and all(r[1] < 5.05 and r[2] > -0.1 for r in got), str(got[:3]))

    # a mine thrown down: on the floor (y 0), facing up; the see-through floor stands 3 cm under
    # the real one in a live round, the rays-only one here on it
    log = throw(build, rom, temp / 'mine-floor', ITEM_PROXIMITYMINE, MIDDLE, (1.0, 0.0), look_down=True)
    got = rests(log, ITEM_PROXIMITYMINE)
    first = got[0] if got else None
    # a mine that settled says what the house's throw test last saw (gevr_house_setup.c): the
    # evidence if this ever fails again (once on Linux under the full suite, 2026-12-14; not
    # reproduced in 11 runs under load, at 25 fps, or with 12-tick frames over the throw)
    why = re.findall(r'house: thrown item 28 settled; .*', log)
    check('floor: the mine sticks to the house', first is not None and first[0] == 'stuck to the house',
          str(got[:3]) + (f' {why[0]}' if why else ''))
    check('floor: on the floor, facing up', first is not None and abs(first[2]) < 0.02 and first[5] > 0.95, str(first))

    # a grenade at the wall: it bounces back and lies on the living room's floor
    log = throw(build, rom, temp / 'grenade-wall', ITEM_GRENADE, NEAR_WALL, (1.0, 0.0))
    got = rests(log, ITEM_GRENADE)
    settled = [r for r in got if r[0] == 'settled']
    check('grenade: it settles', bool(settled), str(got[:3]))
    check('grenade: on the living room\'s floor, this side of the wall',
          bool(settled) and all(0.0 < r[1] < 5.0 and abs(r[2]) < 0.2 for r in settled), str(settled[:3]))

    if failed:
        print(f'run folder kept: {temp}')
    else:
        shutil.rmtree(temp, ignore_errors=True)
    print('FAIL' if failed else 'PASS: thrown things stick to and bounce off the house\'s walls and floors')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
