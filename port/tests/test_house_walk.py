"""A guard walks the house (docs/house-mixed-reality.md, step 2), played on the hidden PC build.

The fixture house (port/tests/house_fixture.txt) goes into Facility with --house, Bond is
warped into it off the guard's way, START skips the intro, and GEVR_HOUSE_WALK=auto (src/game/gevr_house_setup.c) spawns
a guard on the house pad farthest from another room's pad that links to it, and sends him
there with the game's own chrGoToPad. He must take the order, reach the pad, cross into the
other house room, and never stand on a tile of the level's own rooms.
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
# the game's own line test (GEVR_HOUSE_LINES) on the fixture's ground floor, house metres:
# from, to, height above the floor (cm), what it tests, and the answer
LINES = (
    (4.0, 0.7, 6.0, 0.7, 150, 'tiles', 'blocked'),    # through the wall between rooms 0 and 1
    (4.0, 1.95, 6.0, 1.95, 150, 'tiles', 'clear'),    # through their door
    (0.2, 3.4, 3.2, 3.4, 40, 'sight', 'blocked'),     # across the couch (0.85 m), low
    (0.2, 3.4, 3.2, 3.4, 150, 'sight', 'clear'),      # over it, at a guard's eyes
    (0.2, 3.4, 3.2, 3.4, 40, 'tiles', 'clear'),       # the couch object is what stops it
)


# a free-standing panel in the living room that only the room mesh holds (no scanned wall or
# furniture box): x 2.0, z 0.5..1.5, 2 m high
PANEL = ('mesh 4 6\nv 2.000 0.000 0.500\nv 2.000 2.000 0.500\nv 2.000 2.000 1.500\nv 2.000 0.000 1.500\n'
         't 0 1 2\nt 0 2 3\n')
# what a shot stops on (review 5): the surfaces every machine has, not the host's mesh alone
SHOTS = (
    (1.0, 1.0, 3.0, 1.0, 100, 'shot', 'clear'),       # through the mesh-only panel
    (4.0, 0.7, 6.0, 0.7, 150, 'shot', 'blocked'),     # through the wall between rooms 0 and 1
    (4.0, 1.95, 6.0, 1.95, 150, 'shot', 'clear'),     # through their door
)


def walk(build, rom, folder, stage, house=ROOT / 'port/tests/house_fixture.txt', lines=LINES, holes=False):
    # START twice skips the intro (the guard waits for Bond's own view)
    cmd, env, flags = prepare(build, rom, folder, '5000 pad start 100\n6500 pad start 100\n90000 quit\n')
    cmd += ['--no-launcher', '--boot-stage', str(stage), '--house', str(house)]
    env['GEVR_HOUSE_WALK'] = 'auto'
    env['GEVR_HOUSE_LINES'] = '; '.join(f'{a} {b} {c} {d} {h} {kind}' for (a, b, c, d, h, kind, _) in lines)
    if holes:
        env['GEVR_HOUSE_HOLES'] = '1'   # the see-through surfaces, which shots stop on
    warp = Path(folder) / 'gevr_warp.txt'
    with open(Path(folder) / 'out.txt', 'wb') as out:
        game = subprocess.Popen(cmd, cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags)
        start, warped = time.time(), False
        try:
            while game.poll() is None and time.time() - start < 100:
                text = logs(folder)
                # Bond where he sees the walk, off its way (gevr_house_setup.c "watch"), once;
                # the game deletes the file when it reads it
                watch = re.search(r'house walk: watch (at -?\d+ -?\d+ -?\d+ -?\d+)', text)
                if watch and not warped:
                    warp.write_bytes(watch.group(1).encode() + b'\n')
                    warped = True
                if re.search(r'house walk: (arrived|not there|the guard is gone|no guard|chrGoToPad\(\d+\) refused)', text):
                    break
                if 'stage: loading: first frame waited' in text and 'house walk:' not in text and time.time() - start > 25:
                    break   # no house in the level: nothing to walk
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
    temp = Path(tempfile.mkdtemp(prefix='gevr-house-walk-'))
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    log = walk(build, rom, temp / 'facility', 34)
    placed = re.search(r'house: \d+ tiles on \d+ floors added to the stan at .*rooms (\d+)\.\.(\d+)', log)
    check('the house goes into Facility', placed is not None)
    check('its pads go into the setup', re.search(r'house: 26 pads \(from \d+\)', log) is not None)
    # the couch and the bed; the rug (2 cm) and the wall shelf (1.8 m up) are no obstacles
    check('the furniture is solid objects', 'house: 2 of 4 furniture boxes are solid objects' in log)
    sizes = re.search(r'house furniture 0: at .* axes ([\d.]+) ([\d.]+) ([\d.]+)', log)
    check('the couch object fills its box (2 x 0.85 x 0.9 m)', sizes is not None
          and abs(float(sizes.group(1)) / float(sizes.group(2)) - 2.0 / 0.85) < 0.3
          and abs(float(sizes.group(3)) / float(sizes.group(2)) - 0.9 / 0.85) < 0.2, sizes.group(0) if sizes else '')
    for i, (*_, height, kind, want) in enumerate(LINES):
        got = re.search(rf'house line {i} \({kind} at {height} cm\): (clear|blocked)', log)
        check(f'line {i} ({kind} at {height} cm) is {want}', got is not None and got.group(1) == want,
              got.group(0) if got else 'no line')
    pick = re.search(r'house walk: auto picks house pad (\d+) \(room (\d+)\) to (\d+) \(room (\d+)\), ([\d.]+) m apart', log)
    check('two pads in different rooms, metres apart', pick is not None and float(pick.group(5)) > 5.0,
          pick.group(0) if pick else '')
    check('a guard spawns on the house pad', 'house walk: guard on house pad' in log)
    check('chrGoToPad takes the order', re.search(r'chrGoToPad\(\d+\) took it', log) is not None)
    arrived = re.search(r'house walk: arrived at house pad \d+ at tick (\d+), (\d+) steps off the house', log)
    check('the guard gets there', arrived is not None,
          '' if arrived else next((l for l in log.splitlines() if 'not there' in l), 'no arrival line'))
    check('never on a tile of the level\'s own rooms', arrived is not None and arrived.group(2) == '0')
    if placed and pick:
        other = int(placed.group(1)) + int(pick.group(4))
        check('he crosses into the other house room', f'house walk: room {other} (house room {pick.group(4)})' in log)
    # a scan whose floors failed to load: rooms with no outline a guard can stand on (one with
    # none, one a 5 cm sliver) is no house; Facility loads as it is, not with zero tiles
    bare = temp / 'bare_house.txt'
    bare.write_text('gevr-house 1\nroom 0.000 2.500 0\nroom 0.000 2.500 3 0.000 0.000 4.000 0.000 4.000 0.050\n')
    log = walk(build, rom, temp / 'bare', 34, house=bare)
    check('a scan with no usable floor is no house', 'house: chosen' not in log and 'added to the stan' not in log
          and 'stage: loading: lvlStageLoad done' in log,
          next((l for l in log.splitlines() if 'added to the stan' in l or 'house: chosen' in l), ''))
    # shots: the host's room mesh is never sent, so a peer has none of it; a shot stops only on what
    # both have (the panel is in the see-through surfaces all the same)
    meshed = temp / 'meshed_house.txt'
    meshed.write_text((ROOT / 'port/tests/house_fixture.txt').read_text() + PANEL)
    log = walk(build, rom, temp / 'shots', 34, house=meshed, lines=SHOTS, holes=True)
    kept = re.search(r'house: the room mesh\'s \d+ triangles: \d+ on the scanned surfaces, .* to (\d+)', log)
    check('the panel is in the room mesh drawn', kept is not None and int(kept.group(1)) > 0, kept.group(0) if kept else '')
    for i, (*_, height, kind, want) in enumerate(SHOTS):
        got = re.search(rf'house line {i} \({kind} at {height} cm\): (clear|blocked)', log)
        check(f'shot line {i} is {want}', got is not None and got.group(1) == want, got.group(0) if got else 'no line')
    if failed:
        print(f'run folder kept: {temp}')
    else:
        shutil.rmtree(temp, ignore_errors=True)
    print('FAIL' if failed else 'PASS: a guard paths across the house on its tiles and pads')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
