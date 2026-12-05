"""What a guard leaves when he dies in the Diorama's figures' room (docs/house-mixed-reality.md,
step 7), played on the hidden PC build.

The room is a house beside the level (GEVR_HOUSE_FIGURES: 600 world cm a metre) that the
level's own pass never draws; the room pass draws what is in it through the room's matrix.
A guard let go over the fixture house's living room (GEVR_FIGURE_DROP) lands there, and Bond,
warped into the room facing him, shoots him dead with Ragdolls on. The PC has no room pass, so
GEVR_FIGURE_ROOMPASS runs its figures' part each frame into a list thrown away and logs what it
drew (src/game/gevr_house_figures.c). Checked (owner, 2026-12-05: each lost since 0.5.34):

  a. his ragdoll has the house to fall in: its walls, floors, ceilings and furniture are in the
     bodies' collision, so he dies in a room with walls;
  b. the body comes to rest on the room's floor, inside the house;
  c. and the room pass draws it there (it vanished as he died).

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
from test_split_playtest import find_build, find_rom

ROOT = Path(__file__).resolve().parents[2]
DROP = (1.2, 1.2)    # the living room, clear of the couch
WATCH = (4.2, 2.6)   # Bond, across the room from him


def play(build, rom, folder, seconds=90):
    cmd, env, flags = prepare(build, rom, folder, '5000 pad start 100\n6500 pad start 100\n%d quit\n' % (seconds * 1000))
    cmd += ['--no-launcher', '--boot-stage', '34', '--house', str(ROOT / 'port/tests/house_fixture.txt')]
    with open(Path(folder) / 'goldeneye-vr.ini', 'a') as ini:
        ini.write('Ragdolls=1\nBloodPatch=1\n')
    env.update(GEVR_HOUSE_FIGURES='1', GEVR_FIGURE_DROP=f'0 {DROP[0]} {DROP[1]}',
               GEVR_FIGURE_WATCH=f'{WATCH[0]} {WATCH[1]}', GEVR_FIGURE_ROOMPASS='1')
    with open(Path(folder) / 'out.txt', 'wb') as out:
        game = subprocess.Popen(cmd, cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags)
        start, warped, fired, still = time.time(), 0.0, 0, 0.0
        try:
            while game.poll() is None and time.time() - start < seconds + 30:
                text = logs(folder)
                watch = re.search(r'figures test: watch (at -?\d+ -?\d+ -?\d+ -?\d+)', text)
                if watch and not warped:
                    (Path(folder) / 'gevr_warp.txt').write_bytes(watch.group(1).encode() + b'\n')
                    warped = time.time()
                # Bond fires at him until he is down (the game deletes the script once read)
                if warped and fired < 16 and 'died in room' not in text and time.time() - warped > 2 + fired * 1.5:
                    (Path(folder) / 'gevr_script.txt').write_bytes(b'100 click 600\n')
                    fired += 1
                if not still and 'lies still in the house' in text:
                    still = time.time()
                if still and time.time() - still > 3:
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
    temp = Path(tempfile.mkdtemp(prefix='gevr-house-effects-'))
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    log = play(build, rom, temp / 'kill')
    placed = re.search(r'house: \d+ tiles on \d+ floors added to the stan at .*rooms (\d+)\.\.(\d+)', log)
    land = re.search(r'figures: guard (\d+) lands in the room at house', log)
    check('the guard lands in the room', placed is not None and land is not None)
    death = re.search(r'ragdoll: stage walls so far: [^\n]*; body (\d+) died in room (\d+) \(([^)]*)\)', log)
    in_house = death is not None and placed is not None and int(placed.group(1)) <= int(death.group(2)) <= int(placed.group(2))
    check('Bond shoots him dead there, a ragdoll', in_house, death.group(0) if death else 'no ragdoll')
    walls = re.search(r"ragdoll: the house's walls, floors, ceilings and furniture: (\d+) triangles", log)
    check("a. the house's walls are in the bodies' collision", walls is not None and int(walls.group(1)) > 12,
          walls.group(0) if walls else 'none')
    check('a. so he dies in a room with walls', death is not None and death.group(3) == 'walls',
          death.group(3) if death else '?')
    rest = re.search(r'ragdoll: body (\d+) lies still in the house at (-?[\d.]+) (-?[\d.]+) (-?[\d.]+)', log)
    on_floor = rest is not None and abs(float(rest.group(3))) < 0.1 \
        and -0.1 <= float(rest.group(2)) <= 8.1 and -0.1 <= float(rest.group(4)) <= 4.1
    check("b. the body comes to rest on the room's floor", on_floor, rest.group(0) if rest else 'never at rest')
    drawn = [int(n) for n in re.findall(r"figures' room pass: (\d+) bodies", log)]
    check('c. the room pass draws the body', bool(drawn) and max(drawn) >= 1, f'bodies drawn {drawn}')

    if failed:
        print(f'run folder kept: {temp}')
    else:
        shutil.rmtree(temp, ignore_errors=True)
    print('FAIL' if failed else "PASS: a guard dead in the figures' room leaves his body there")
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
