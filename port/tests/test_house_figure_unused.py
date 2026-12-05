"""The Diorama's figures' house costs nothing until a figure is put in it (review R7, 2026-12-05),
played on the hidden PC build.

Solo Facility loads the figures' house beside the level at every load where the Diorama can be
turned on, with the Diorama mostly off. It keeps what a live switch needs (its tiles, pads and
stan) and leaves the rest until a figure first lands in it:
  a. no figure: the copy keeps no scan mesh, the house's surfaces for shots and the bodies' walls
     are never made, the room pass (GEVR_FIGURE_ROOMPASS, the headset's per-frame part) draws
     nothing, and Bond's shots in Facility test none of the house;
  b. a guard dropped in: the surfaces and the bodies' walls are made when he lands; Bond's shots
     in Facility then pass the house's box by without testing its triangles, and once Bond is in
     the house (the guard fights him there) the rays do test them.

The house is the test house with its stair mesh (port/tests/house_stair_mesh.inc.h). The window
stays hidden and silent. Needs a PC build and the ROM.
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

DROP = (1.2, 1.2)    # the living room, clear of the couch
WATCH = (4.2, 2.6)   # Bond, across the room from him
FACILITY_SHOTS = ''.join(f'{8000 + k * 700} click 300\n' for k in range(25))   # 8 s .. 25 s
HOUSE_SHOTS = ''.join(f'{34000 + k * 700} click 300\n' for k in range(12))     # 34 s .. 42 s
WARP_AFTER = 28.0    # seconds of play: after the Facility shots, before the house's


def play(build, rom, folder, house, drop, seconds):
    script = '5000 pad start 100\n6500 pad start 100\n' + FACILITY_SHOTS + (HOUSE_SHOTS if drop else '')
    cmd, env, flags = prepare(build, rom, folder, script + '%d quit\n' % (seconds * 1000))
    cmd += ['--no-launcher', '--boot-stage', '34', '--house', str(house)]
    env.update(GEVR_HOUSE_FIGURES='1', GEVR_FIGURE_ROOMPASS='1')
    with open(Path(folder) / 'goldeneye-vr.ini', 'a') as ini:
        ini.write('Ragdolls=1\n')
    if drop:
        env.update(GEVR_FIGURE_DROP=f'0 {DROP[0]} {DROP[1]}', GEVR_FIGURE_WATCH=f'{WATCH[0]} {WATCH[1]}')
    warp = Path(folder) / 'gevr_warp.txt'
    with open(Path(folder) / 'out.txt', 'wb') as out:
        game = subprocess.Popen(cmd, cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags)
        start, warped = time.time(), False
        try:
            while game.poll() is None and time.time() - start < seconds + 30:
                text = logs(folder)
                watch = re.search(r'figures test: watch (at -?\d+ -?\d+ -?\d+ -?\d+)', text)
                if drop and watch and not warped and time.time() - start > WARP_AFTER:
                    warp.write_bytes(watch.group(1).encode() + b'\n')   # the game deletes it once read
                    warped = True
                time.sleep(0.25)
        finally:
            if game.poll() is None:
                game.kill()
            game.wait()
    return logs(folder)


def at(log, pattern):
    m = re.search(pattern, log)
    return m.start() if m else -1


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    temp = Path(tempfile.mkdtemp(prefix='gevr-house-unused-'))
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    house = stairs_house(temp)

    log = play(build, rom, temp / 'unused', house, drop=False, seconds=30)
    check("a. the house is chosen for the figures", "house: chosen for the Diorama's figures" in log)
    placed = re.search(r'house: \d+ tiles on \d+ floors added to the stan', log)
    check('a. its floors go into Facility (a live switch needs them)', placed is not None)
    bare = re.search(r"house: the figures' room keeps no scan mesh \((\d+) triangles left out\)", log)
    check('a. the copy keeps no scan mesh', bare is not None and int(bare.group(1)) > 0,
          bare.group(0) if bare else 'the mesh copied')
    check("a. no surfaces for shots are made", "surfaces for the figures' shots" not in log)
    check("a. no walls for the bodies are made", "ragdoll: the house's walls" not in log)
    check('a. the room pass draws nothing', "figures' room pass:" not in log)
    check("a. no ray tests the house", "a ray first tests the house's surfaces" not in log)
    check('a. the stage played on', 'quit' in log.lower() or 'lvlStageLoad done' in log)

    log = play(build, rom, temp / 'used', house, drop=True, seconds=46)
    dropped = at(log, r'figures test: drop guard')
    lands = at(log, r'figures: guard \d+ lands in the room at')
    used = at(log, r"house: the figures' room is first used")
    surfaces = at(log, r"house: \d+ surfaces for the figures' shots")
    walls = at(log, r"ragdoll: the house's walls, floors, ceilings and furniture: \d+ triangles")
    warp = at(log, r'warphook: pad \d+ -> ')
    passed = at(log, r"house: a ray first passes the house's surfaces by")
    tested = at(log, r"house: a ray first tests the house's surfaces")
    check('b. a guard lands in the house', lands >= 0)
    check('b. the house is first used when he lands, not at the load', dropped >= 0 and lands > used > dropped)
    check("b. its surfaces for shots are made then", used >= 0 and surfaces > used)
    check("b. and the bodies' walls", used >= 0 and walls > used, f'at {walls}' if walls >= 0 else 'never')
    check("b. Bond's shots in Facility pass the house by", passed >= 0 and (warp < 0 or passed < warp),
          f'passed at {passed}, warp at {warp}')
    check("b. none tests the house's triangles before Bond is in it", warp >= 0 and (tested < 0 or tested > warp),
          f'tested at {tested}, warp at {warp}')
    check("b. in the house, the rays test them", warp >= 0 and tested > warp, f'tested at {tested}')
    check("b. the room pass draws once he is in", "figures' room pass:" in log)

    if failed:
        print(f'run folder kept: {temp}')
    else:
        shutil.rmtree(temp, ignore_errors=True)
    print('FAIL' if failed else "PASS: the figures' house costs nothing until a figure is put in it")
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
