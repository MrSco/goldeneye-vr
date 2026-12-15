"""A guard killed at the edge of the stairwell in the Diorama's figures' room falls down it
(docs/house-mixed-reality.md, step 7; review R4, 2026-12-05), played on the hidden PC build.

The figures' house is the test house with its stair (house_stair_mesh.inc.h: the game finds a
stair of treads from the living room up through a stairwell in the bedroom's floor, x 3.3..4.8,
z 0.9..3.3 on its grid; the bedroom keeps its floor over the stair's foot, gevrHouseStairLeaves). A guard is let go on the bedroom's floor (2.8 m) at the stairwell's edge
(GEVR_FIGURE_DROP, floor 1), Bond is warped just behind him and kills him (gevr_cheat.txt "kill":
a blast from Bond, which throws him away from Bond, over the edge), with Ragdolls on.

The bodies collide with the house's walls, floors, ceilings and furniture
(port/src/gevr_ragdoll_house.c), which must be open where the walk tiles are: with the bedroom's
whole floor outline in, the body lay on a slab no one sees over the stairwell. Checked: he dies
there, and the body leaves the bedroom's floor and comes to rest down the stairwell (on the
stair's walk, a slope it slides down to the foot of). A blast's throw has a sideways part: a try
whose body stays on the real floor beside the stairwell is played again, up to three times; a body
lying over the stairwell at the bedroom's height (the slab) fails at once. Where each surface is,
and that a shot down the stairwell is not stopped there, is pinned in
port/tests/house_occlude_native.c's test_stairwell (in the game a shot down it also ends at the
edge of the bedroom's walk tiles, GoldenEye's own shot walk, so a play test can't fire one).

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
WELL = (3.3, 4.8, 0.9, 3.3)   # the stairwell on the stair's grid: x0, x1, z0, z1
# the living room's back wall (house_fixture.txt room 0, z 0..4): the stair's foot is at z 3.3..3.5
# (house_stair_mesh.inc.h), and a body sliding off it skids on along the floor under the bedroom up
# to that wall (seen at z 3.92 once under the full suite, 2026-12-14: past the old +0.6 guess)
FOOT_WALL = 4.0
TRIES = 3
REST = r'ragdoll: body \d+ (?:lies still|fades) in the house at (-?[\d.]+) (-?[\d.]+) (-?[\d.]+)'


def play(build, rom, folder, house, seconds=60):
    cmd, env, flags = prepare(build, rom, folder, '5000 pad start 100\n6500 pad start 100\n%d quit\n' % (seconds * 1000))
    cmd += ['--no-launcher', '--boot-stage', '34', '--house', str(house)]
    with open(Path(folder) / 'goldeneye-vr.ini', 'a') as ini:
        ini.write('Ragdolls=1\n')
    env.update(GEVR_HOUSE_FIGURES='1', GEVR_FIGURE_DROP=f'0 {DROP[0]} {DROP[1]} 1',
               GEVR_FIGURE_WATCH=f'{WATCH[0]} {WATCH[1]} 1')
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

    house = stairs_house(temp)
    down = slab = None
    for k in range(TRIES):
        log = play(build, rom, temp / f'try{k}', house)
        if k == 0:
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
        rest = re.search(REST, log)
        at = tuple(float(v) for v in rest.groups()) if rest else None
        print(f'try {k + 1}: the body ' + (f'lay at house {at[0]:.2f} {at[1]:.2f} {at[2]:.2f}' if at else 'never lay'), flush=True)
        if at and at[1] > UPPER - 0.3 and WELL[0] <= at[0] <= WELL[1] and WELL[2] <= at[2] <= WELL[3]:
            slab = at   # over the stairwell at the bedroom's height: on nothing anyone sees
            break
        if at and at[1] < UPPER - 0.3:
            down = at
            break
    check('no body lies over the stairwell at the floor above it', slab is None,
          f'at house {slab[0]:.2f} {slab[1]:.2f} {slab[2]:.2f}' if slab else '')
    check("the body falls off the bedroom's floor and comes to rest down the stairwell", down is not None
          and WELL[0] - 0.1 <= down[0] <= WELL[1] + 0.1 and WELL[2] - 0.1 <= down[2] <= FOOT_WALL,
          f'at house {down[0]:.2f} {down[1]:.2f} {down[2]:.2f}' if down else f'not in {TRIES} tries')

    if failed:
        print(f'run folder kept: {temp}')
    else:
        shutil.rmtree(temp, ignore_errors=True)
    print('FAIL' if failed else 'PASS: a guard killed at the stairwell falls down it')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
