"""What a guard leaves when he dies in the Diorama's figures' room (docs/house-mixed-reality.md,
step 7), played on the hidden PC build.

The room is a house beside the level (GEVR_HOUSE_FIGURES: 600 world cm a metre) that the
level's own pass never draws; the room pass draws what is in it through the room's matrix.
A guard wearing a hat is let go over the fixture house's living room (GEVR_FIGURE_DROP) and lands
there. His hat is knocked off as a shot at it would (GEVR_FIGURE_HAT: the PC can't aim at a hat),
and Bond, warped into the room and turned to face him before each shot, shoots him dead with
Ragdolls on. The PC has no room pass, so GEVR_FIGURE_ROOMPASS runs its figures' part each frame
into a list thrown away and logs what it drew (src/game/gevr_house_figures.c). Checked (owner,
2026-12-05: each lost since 0.5.34):

  a. his ragdoll has the house to fall in: its walls, floors, ceilings and furniture are in the
     bodies' collision, so he dies in a room with walls;
  b. the body comes to rest on the room's floor, inside the house;
  c. and the room pass draws it there (it vanished as he died);
  d. his hat and the gun he dropped as he died lie on the room's floor, and the room pass draws
     them there (and not the furniture's stand-in boxes: the real furniture is seen);
  e. with the Blood patch, his blood pools on the room's floor under the body (the house's own
     surfaces and marks, gevr_house_decal.h), and the room pass draws it.

The window stays hidden and silent. Needs a PC build and the ROM.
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
DROP = (1.2, 1.2)    # the living room, clear of the couch
WATCH = (4.2, 2.6)   # Bond, across the room from him
FIGURE_CM = 600.0    # GEVR_HOUSE_FIGURE_CM: world cm a house metre
BLOOD_TYPE = 16      # GEVR_BLOOD_IMPACT_TYPE (src/game/gevr_blood.h)


def face(text, watch):
    """An "at" warp line: Bond where he was warped, turned to the guard's last logged place."""
    land = re.search(r'figures: guard \d+ lands in the room at house (-?[\d.]+) -?[\d.]+ (-?[\d.]+) '
                     r'\(world (-?\d+) -?\d+ (-?\d+)', text)
    poses = re.findall(r'figures: guard \d+ at house (-?[\d.]+) -?[\d.]+ (-?[\d.]+), action', text)
    if not land:
        return None
    hx, hz = (float(v) for v in (poses[-1] if poses else (land.group(1), land.group(2))))
    ox = float(land.group(3)) - FIGURE_CM * float(land.group(1))
    oz = float(land.group(4)) - FIGURE_CM * float(land.group(2))
    gx, gz = ox + FIGURE_CM * hx, oz + FIGURE_CM * hz
    wx, wy, wz = (float(v) for v in watch.groups()[:3])
    yaw = math.degrees(math.atan2(-(gx - wx), gz - wz))
    return f'at {wx:.0f} {wy:.0f} {wz:.0f} {yaw:.0f}\n'


def play(build, rom, folder, seconds=120):
    cmd, env, flags = prepare(build, rom, folder, '5000 pad start 100\n6500 pad start 100\n%d quit\n' % (seconds * 1000))
    cmd += ['--no-launcher', '--boot-stage', '34', '--house', str(ROOT / 'port/tests/house_fixture.txt')]
    with open(Path(folder) / 'goldeneye-vr.ini', 'a') as ini:
        ini.write('Ragdolls=1\nBloodPatch=1\n')
    env.update(GEVR_HOUSE_FIGURES='1', GEVR_FIGURE_DROP=f'0 {DROP[0]} {DROP[1]}',
               GEVR_FIGURE_WATCH=f'{WATCH[0]} {WATCH[1]}', GEVR_FIGURE_ROOMPASS='1', GEVR_FIGURE_HAT='1')
    warp, script = Path(folder) / 'gevr_warp.txt', Path(folder) / 'gevr_script.txt'
    with open(Path(folder) / 'out.txt', 'wb') as out:
        game = subprocess.Popen(cmd, cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags)
        start, warped, fired, still = time.time(), 0.0, 0, 0.0
        try:
            while game.poll() is None and time.time() - start < seconds + 30:
                text = logs(folder)
                watch = re.search(r'figures test: watch at (-?\d+) (-?\d+) (-?\d+) (-?\d+)', text)
                if watch and not warped:
                    warp.write_bytes(f'at {" ".join(watch.groups())}\n'.encode())   # the game deletes it once read
                    warped = time.time()
                # Bond turns to where the guard last stood and fires, until he is down
                if warped and fired < 40 and 'died in room' not in text and time.time() - warped > 2 + fired * 1.5:
                    aim = face(text, watch)
                    if aim and not warp.exists():
                        warp.write_bytes(aim.encode())
                        time.sleep(0.3)
                    script.write_bytes(b'100 click 600\n')
                    fired += 1
                # the body at rest, and where the gun he dropped lies logged since
                if not still and re.search(r'(lies still|fades) in the house', text):
                    still = time.time()
                if still and time.time() - still > 5:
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
    rest = re.search(r'ragdoll: body (\d+) (?:lies still|fades) in the house at (-?[\d.]+) (-?[\d.]+) (-?[\d.]+)', log)
    on_floor = rest is not None and abs(float(rest.group(3))) < 0.1 \
        and -0.1 <= float(rest.group(2)) <= 8.1 and -0.1 <= float(rest.group(4)) <= 4.1
    check("b. the body comes to rest on the room's floor", on_floor, rest.group(0) if rest else 'never at rest')
    drawn = [int(n) for n in re.findall(r"figures' room pass: (\d+) bodies", log)]
    check('c. the room pass draws the body', bool(drawn) and max(drawn) >= 1, f'bodies drawn {drawn}')

    check('d. his hat is knocked off', re.search(r"figures test: guard \d+'s hat knocked off", log) is not None)
    lying = {}
    for kind, x, y, z in re.findall(r"figures' room: an? (\w+) at house (-?[\d.]+) (-?[\d.]+) (-?[\d.]+)", log):
        lying[kind] = (float(x), float(y), float(z))   # the last place each was drawn at
    for kind in ('hat', 'gun'):
        at = lying.get(kind)
        check(f"d. the room pass draws his {kind} on the room's floor",
              at is not None and -0.05 <= at[1] < 0.1 and -0.1 <= at[0] <= 8.1 and -0.1 <= at[2] <= 4.1,
              f'at house {at[0]:.2f} {at[1]:.2f} {at[2]:.2f}' if at else 'not drawn')
    objects = [int(n) for n in re.findall(r"figures' room pass: \d+ bodies, (\d+) loose objects", log)]
    # what each drawn thing was (gevr_house_figures.c names them on the draw after the count
    # changes): as he falls a third object showed for a moment once (Linux, the full suite,
    # 2026-12-14), so the check is that the count settles on his hat and gun and that nothing
    # drawn is a stand-in box (a "thing": no gun, no hat)
    kinds = sorted(set(re.findall(r"figures' room: an? (\w+) at house", log)))
    check("d. and nothing else: not the furniture's stand-in boxes",
          bool(objects) and objects[-1] == 2 and set(kinds) <= {'gun', 'hat'},
          f'loose objects drawn {objects}, kinds {kinds}')

    surfaces = re.search(r"house: (\d+) surfaces for the figures' shots and marks", log)
    check("e. the house's surfaces are there for blood to land on", surfaces is not None and int(surfaces.group(1)) > 0,
          surfaces.group(0) if surfaces else 'none')
    # each mark once (the log is read from both the game's log and its output)
    blood = sorted({m[0]: tuple(float(v) for v in m[1:]) for m in
                    re.findall(rf'house: mark (\d+) \(impact {BLOOD_TYPE}\) at (-?[\d.]+) (-?[\d.]+) (-?[\d.]+) facing',
                               log)}.values())
    under = rest is not None and any(abs(b[1]) < 0.01 and math.hypot(b[0] - float(rest.group(2)), b[2] - float(rest.group(4))) < 0.3
                                     for b in blood)
    check('e. his blood pools on the floor under the body', under, f'{len(blood)} blood marks, the first {blood[:2]}')
    marks = [int(n) for n in re.findall(r"figures' room pass: \d+ bodies, \d+ loose objects, (\d+) marks", log)]
    check('e. and the room pass draws it', bool(marks) and bool(blood) and max(marks) >= len(blood), f'marks drawn {marks[-3:]}')

    if failed:
        print(f'run folder kept: {temp}')
    else:
        shutil.rmtree(temp, ignore_errors=True)
    print('FAIL' if failed else "PASS: a guard dead in the figures' room leaves his body, hat, gun and blood there")
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
