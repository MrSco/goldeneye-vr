"""A guard killed at the edge of the stairwell in the Diorama's figures' room falls down it
(docs/house-mixed-reality.md, step 7; review R4, 2026-12-05), played on the hidden PC build.

The figures' house is the test house with its stair (house_stair_mesh.inc.h: the game finds a
stair of treads from the living room up through a stairwell in the bedroom's floor, x 3.3..4.8,
z 0.9..3.3 on its grid; the bedroom keeps its floor over the stair's foot, gevrHouseStairLeaves).
A guard is let go on the bedroom's floor (2.8 m) at the stairwell's edge (GEVR_FIGURE_DROP, floor
1), Bond is warped just behind him and kills him (gevr_cheat.txt "kill": a blast from Bond, which
throws him away from Bond, over the edge), with Ragdolls on.

The bodies collide with the house's walls, floors, ceilings and furniture
(port/src/gevr_ragdoll_house.c), which must be open where the walk tiles are (with the bedroom's
whole floor outline in, the body lay on a slab no one sees over the stairwell) and closed where
the real house is solid. The game logs the body's path (GEVR_RAGDOLL_PATH), and the test judges
the way it went, not only where it ended: it leaves the bedroom's floor through the stairwell (its
pelvis goes under the floor there, the hole) and comes to rest on the ground floor, in the house,
or on the stair's walk (a body landing across its side can lie on the slope: seen 2026-12-20 at
4.74 1.24 2.18, still for 2 s on the walk, about 1.19 m high there).
Where on the ground floor is up to the throw: the blast's throw goes from Bond to the guard, who
may have stepped aside first (a jump out of the way, a grenade throw), and then the body may miss
the stair and roll on through the door to the kitchen (2026-12-20, under the full suite: at 5.23
0.02 1.67, a legitimate end that the old box around the stair's foot failed).

A try whose body stays on the bedroom's floor beside the stairwell, or goes off the bedroom's floor
where it has no wall (this house's bedroom has one, on the south), is played again, up to three
times. A body lying over the stairwell at the bedroom's height (the slab), lying in a floor's
thickness, going down through the bedroom's floor anywhere but the stairwell, or out of the house
fails at once.

Then the throws that found the gaps (GEVR_FIGURE_THROW, 2026-12-20). Hard down the stairwell
toward the door, which took the body through the 12 cm between the living room's and the kitchen's
walls beside the door frame and out of the house: it must go down the stairwell and come to rest
under it, in the house. Harder, which took it in from the stairwell's side between the
living room's ceiling and the bedroom's floor to lie in the floor's thickness: it must lie on a
surface (now it crosses the stairwell and lands on the kitchen's roof). Where each surface is, the
walls' and floors' thickness closed and
that a shot down the stairwell is not stopped there, is pinned in
port/tests/house_occlude_native.c's test_stairwell and test_thickness (in the game a shot down it
also ends at the edge of the bedroom's walk tiles, GoldenEye's own shot walk, so a play test can't
fire one).

The window stays hidden and silent. Needs a PC build and the ROM.
"""
import re
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from test_boot_straight import logs, prepare
from test_house_stairs import stairs_house
from test_split_playtest import find_build, find_rom

DROP = (4.0, 3.38)   # the bedroom's floor at the stairwell's edge (z 3.3)
WATCH = (4.0, 3.7)   # Bond, just behind him, the stairwell beyond him
UPPER = 2.8          # the bedroom's floor
CEILING = 2.5        # the living room's ceiling under it (house_fixture.txt)
WELL = (3.3, 4.8, 0.9, 3.3)   # the stairwell on the stair's grid: x0, x1, z0, z1
# the stair's grid (house_stairs native: x 3.3, z 0.6, 5 by 10 cells of 0.3): under the bedroom's
# floor in it nothing but the stair's walk holds a body (the floor under the stair is the ground's)
STAIR = (3.3, 4.8, 0.6, 3.6)
BEDROOM = (0.0, 5.0, 0.0, 4.0)   # the bedroom's outline, over the living room's
HOUSE = (0.0, 8.0, 0.0, 4.0)     # the ground floor: the living room, the kitchen and the door between
# the throws that went wrong before the walls' and floors' thickness were closed (2026-12-20): the
# guard where he had stepped to, the body's throw in house metres a second, and whether it must go
# down the stairwell (the harder one now crosses it and goes off the bedroom's floor onto the
# kitchen's roof, where the bedroom has no wall)
THROWS = (((4.13, 3.40), (0.445, 0.0, -1.222), 'toward the door (it went out of the house beside the frame)', True),
          ((4.13, 3.40), (0.592, 0.0, -1.269), "harder (it lay in the bedroom floor's thickness)", False))
TRIES = 3
REST = r'ragdoll: body \d+ (?:lies still|fades) in the house at (-?[\d.]+) (-?[\d.]+) (-?[\d.]+)'
PATH = r'ragdoll path: body \d+ t (-?[\d.]+) at (-?[\d.]+) (-?[\d.]+) (-?[\d.]+)'


def play(build, rom, folder, house, drop=DROP, throw=None, seconds=60):
    cmd, env, flags = prepare(build, rom, folder, '5000 pad start 100\n6500 pad start 100\n%d quit\n' % (seconds * 1000))
    cmd += ['--no-launcher', '--boot-stage', '34', '--house', str(house)]
    with open(Path(folder) / 'goldeneye-vr.ini', 'a') as ini:
        ini.write('Ragdolls=1\n')
    env.update(GEVR_HOUSE_FIGURES='1', GEVR_FIGURE_DROP=f'0 {drop[0]} {drop[1]} 1',
               GEVR_FIGURE_WATCH=f'{WATCH[0]} {WATCH[1]} 1', GEVR_RAGDOLL_PATH='1')
    if throw:
        env['GEVR_FIGURE_THROW'] = '%g %g %g' % throw
    warp, cheat = Path(folder) / 'gevr_warp.txt', Path(folder) / 'gevr_cheat.txt'
    with open(Path(folder) / 'out.txt', 'wb') as out:
        game = subprocess.Popen(cmd, cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags)
        start, warped, killed = time.time(), 0.0, False
        try:
            while game.poll() is None and time.time() - start < seconds + 30:
                text = logs(folder)
                watch = re.search(r'figures test: watch at (-?\d+ -?\d+ -?\d+ -?\d+)', text)
                if watch and not warped:
                    warp.write_bytes(f'at {watch.group(1)}\n'.encode())   # the game deletes it once read
                    warped = time.time()
                if warped and not killed and time.time() - warped > 3 and 'warphook: pad' in text:
                    cheat.write_bytes(b'kill600\n')   # world units: him alone, the house is far beside the level
                    killed = True
                if killed and 'cheathook: kill' in text and cheat.exists():
                    cheat.unlink()
                if re.search(REST, text):
                    break
                time.sleep(0.25)
        finally:
            if game.poll() is None:
                game.kill()
            game.wait()
    return logs(folder)


def inside(box, x, z, margin=0.0):
    return box[0] - margin <= x <= box[1] + margin and box[2] - margin <= z <= box[3] + margin


def path_of(log):
    """the body's pelvis, tick by tick: (t, x, y, z) (the log is read from three files: once each)"""
    return sorted({float(m.group(1)): tuple(float(v) for v in m.groups()[1:])
                   for m in re.finditer(PATH, log)}.items())


def way_down(path):
    """where the pelvis went under the bedroom's floor (past the ceiling under it): x, z, or None"""
    for k, (t, (x, y, z)) in enumerate(path):
        if y < CEILING - 0.1:
            if k == 0:
                return x, z
            x0, y0, z0 = path[k - 1][1]
            f = (y0 - CEILING) / (y0 - y) if y0 > CEILING else 1.0
            return x0 + (x - x0) * f, z0 + (z - z0) * f
    return None


def judge(log):
    """('down', ...) it went down the stairwell and lies under it (the ground floor, the stair's
    walk); ('again', ...) it
    stayed upstairs or left the bedroom's floor where it has no wall; ('fail', ...) a gap"""
    rest = re.search(REST, log)
    at = tuple(float(v) for v in rest.groups()) if rest else None
    path = path_of(log)
    where = f'at house {at[0]:.2f} {at[1]:.2f} {at[2]:.2f}' if at else 'never lay'
    if not path:
        return 'fail', 'no path logged (GEVR_RAGDOLL_PATH)'
    down = way_down(path)
    lowest = min(p[1][1] for p in path)
    if down and not inside(BEDROOM, *down):
        return 'again', f'off the bedroom\'s floor where it has no wall, at {down[0]:.2f} {down[1]:.2f}; {where}'
    if lowest < -0.1:
        return 'fail', f'out of the house: down to y {lowest:.2f}; {where}'
    if at and at[1] > UPPER - 0.3 and inside(WELL, at[0], at[2]):
        return 'fail', f'over the stairwell at the floor above it (a slab): {where}'
    if at and CEILING - 0.1 < at[1] < UPPER - 0.05 and inside(BEDROOM, at[0], at[2]):
        return 'fail', f"in the bedroom floor's thickness: {where}"
    if not down:
        return 'again', f"stayed up, on the bedroom's floor or the kitchen's roof: {where}"
    if not inside(WELL, *down, margin=0.1):
        return 'fail', f"down through the bedroom's floor at {down[0]:.2f} {down[1]:.2f}, not the stairwell; {where}"
    if at and -0.05 <= at[1] <= 0.3 and inside(HOUSE, at[0], at[2]):
        return 'down', f'down the stairwell at {down[0]:.2f} {down[1]:.2f}, lying on the ground floor {where}'
    if at and 0.3 < at[1] < CEILING - 0.1 and inside(STAIR, at[0], at[2]):
        return 'down', f"down the stairwell at {down[0]:.2f} {down[1]:.2f}, lying on the stair's walk {where}"
    return 'fail', f"down the stairwell at {down[0]:.2f} {down[1]:.2f}, but not lying on the ground floor or the stair: {where}"


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    temp = Path(tempfile.mkdtemp(prefix='gevr-house-stairwell-'))
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    def tries(name, drop=DROP, throw=None, count=TRIES):
        for k in range(count):
            log = play(build, rom, temp / f'{name}{k}', house, drop, throw)
            kind, detail = judge(log)
            print(f'{name} try {k + 1}: {detail}', flush=True)
            if kind != 'again':
                return log, kind, detail
        return log, kind, detail if count == 1 else f'stayed off the stairwell in {count} tries'

    house = stairs_house(temp)
    log, kind, detail = tries('kill')
    check('the game finds the stair', re.search(r'house: 1 stairs', log) is not None)
    placed = re.search(r'house: \d+ tiles on \d+ floors added to the stan at .*rooms (\d+)\.\.(\d+)', log)
    land = re.search(r'figures: guard \d+ lands in the room at house [^\n]*, room (\d+)\)', log)
    check("he lands on the bedroom's floor (the house's room 2)",
          placed is not None and land is not None and int(land.group(1)) == int(placed.group(1)) + 2,
          land.group(0) if land else 'never')
    walls = re.search(r"ragdoll: the house's walls, floors, ceilings and furniture: (\d+) triangles", log)
    check("the house is in the bodies' collision", walls is not None, walls.group(0) if walls else 'none')
    kill = re.search(r'cheathook: kill \d+: (\d+) guards', log)
    death = re.search(r'ragdoll: [^\n]*body (\d+) died in room (\d+)', log)
    check('he alone is killed there, a ragdoll', kill is not None and kill.group(1) == '1' and death is not None,
          (kill.group(0) if kill else 'no kill') + '; ' + (death.group(0) if death else 'no ragdoll'))
    check("the body leaves the bedroom's floor down the stairwell and comes to rest under it (the ground floor, the stair)",
          kind == 'down', detail)
    for k, (drop, throw, what, goes_down) in enumerate(THROWS):
        log, kind, detail = tries(f'throw{k}', drop, throw, TRIES if goes_down else 1)
        thrown = 'figures test: the body thrown at' in log
        if goes_down:
            check(f'thrown {what}: it goes down the stairwell and comes to rest under it, in the house',
                  thrown and kind == 'down', detail)
        else:
            check(f"thrown {what}: it lies on a surface, not in a wall's or floor's thickness nor out of the house",
                  thrown and kind != 'fail', detail)

    if failed:
        print(f'run folder kept: {temp}')
    else:
        shutil.rmtree(temp, ignore_errors=True)
    print('FAIL' if failed else 'PASS: a guard killed at the stairwell falls down it')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
