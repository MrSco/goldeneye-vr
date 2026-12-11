"""Guards walk into the house from the level round it (docs/house-mixed-reality.md, step 10 part 3),
played on the hidden PC build.

The house stands in the level: the level's floor where it stands is cut out of the level's
collision tiles, and each door out is linked to the level's floor outside it (port/src/gevr_house_cut.c),
its pad to the level's paths (src/game/gevr_house_setup.c houseJoinLevel). The owner, 2026-12-08:
"they spawn in the level and then come through from the level ... less jarring and appear out of
nowhere less".

  A. GEVR_HOUSE_WALK=in spawns a guard on a level waypoint pad round the house, metres out, and
     sends him with the game's own chrGoToPad to the ground floor pad farthest from the doors out.
     He takes the order, walks the level's rooms, crosses into the house and gets there; nothing of
     the level is left under the house (its pads gone, its ways across it cut).
  B. Horde in the house: the guards come out of the level round it (their pads in the level's
     rooms, not the house's); A is the walk they take in.

Facility (scale 1.2065) and Archives. Needs a PC build and the ROM, found as test_split_playtest.py
finds them.
"""
# gevr_run_tests: hosts on the game's port
import re
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from test_boot_straight import logs, prepare
from test_house_horde import RESUME
from test_split_playtest import find_build, find_rom

ROOT = Path(__file__).resolve().parents[2]
HOUSE = ROOT / 'port/tests/house_fixture.txt'
STAGES = ((34, 'Facility'), (24, 'Archives'))
PLACED = r'house: \d+ tiles on \d+ floors added to the stan at .*rooms (\d+)\.\.(\d+)'


def walk_in(build, rom, folder, stage):
    # START twice skips the intro (the guard waits for Bond's own view)
    cmd, env, flags = prepare(build, rom, folder, '5000 pad start 100\n6500 pad start 100\n100000 quit\n')
    cmd += ['--no-launcher', '--boot-stage', str(stage), '--house', str(HOUSE)]
    env['GEVR_HOUSE_WALK'] = 'in'
    with open(Path(folder) / 'out.txt', 'wb') as out:
        game = subprocess.Popen(cmd, cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags)
        start = time.time()
        try:
            while game.poll() is None and time.time() - start < 110:
                text = logs(folder)
                if re.search(r'house walk: (arrived|not there|the guard is gone|no guard|chrGoToPad\(\d+\) refused)', text):
                    break
                if 'stage: loading: first frame waited' in text and 'house walk:' not in text and time.time() - start > 25:
                    break   # no house in the level: nothing to walk
                time.sleep(0.5)
        finally:
            game.kill()
            game.wait()
    return logs(folder)


def horde(build, rom, folder, stage):
    cmd, env, flags = prepare(build, rom, folder, '0 axis leftx 0 1\n300000 quit\n', {'gevr_net.txt': 'host horde\n'}, {})
    (Path(folder) / 'goldeneye-vr.ini').write_text(
        f'[VR]\nFrameRate=60\nHordeStage={stage}\nHordeHouse=1\nHouseWarned=1\nHordeStartWave=1\n')
    cmd += ['--house', str(HOUSE)]
    hook = Path(folder) / 'gevr_net.txt'
    with open(Path(folder) / 'out.txt', 'wb') as out:
        game = subprocess.Popen(cmd, cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags)
        start, step, failed, waved = time.time(), 0, 0, 0.0
        try:
            while game.poll() is None and time.time() - start < 240:
                text = logs(folder)
                if step == 0 and text.count('nethook: host failed') > failed:
                    failed = text.count('nethook: host failed')
                    time.sleep(5)
                    hook.write_bytes(b'host horde\n')
                elif step == 0 and re.search(r'horde: \d+ reachable station pads', text):
                    (Path(folder) / 'gevr_cheat.txt').write_bytes(b'invincible\n')
                    hook.write_bytes(b'wave\n')
                    step = 1
                elif step == 1 and 'nethook: start wave' in text:
                    (Path(folder) / 'gevr_script.txt').write_bytes(RESUME.encode())
                    step, waved = 2, time.time()
                elif step == 2 and (time.time() - waved > 75 or len(re.findall(
                        r'horde: wave \d+ guard at pad', text[text.rfind('nethook: start wave'):])) >= 4
                        and time.time() - waved > 45):
                    break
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
    temp = Path(tempfile.mkdtemp(prefix='gevr-house-walk-in-'))
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    for stage, name in STAGES:
        # A. a guard from the level round the house walks in by a door
        log = walk_in(build, rom, temp / f'walk-{stage}', stage)
        placed = re.search(PLACED, log)
        check(f'{name}: the house goes in', placed is not None)
        # cutting the level's ways across the house split a hall, and GoldenEye's check froze the
        # load (Facility, 2026-12-09); the port says so in the log instead
        check(f'{name}: the path tables pass GoldenEye\'s check', 'paths: the level\'s path tables fail' not in log
              and 'stage: loading: lvlStageLoad done' in log)
        cut = re.search(r'house: in the level, its floor cut out of the level\'s: (\d+) of (\d+) tiles cut', log)
        check(f'{name}: the level\'s floor under it is cut out', cut is not None and int(cut.group(1)) > 0,
              cut.group(0) if cut else '')
        joins = re.findall(r'house: door (\d+) out joins the level\'s floor', log)
        check(f'{name}: a door out joins the level\'s floor', len(joins) >= 1, str(joins))
        links = re.findall(r'house: door \d+ out\'s pad \d+ joins (\d+) level waypoints', log)
        check(f'{name}: its pad joins the level\'s paths', any(int(n) > 0 for n in links), str(links))
        pick = re.search(r'house walk: in from level pad (-?\d+) \(room (-?\d+)\) to house pad (-?\d+) \(room (-?\d+)\), ([\d.]+) m apart',
                         log)
        check(f'{name}: a level pad round the house, metres out, has a way in',
              pick is not None and int(pick.group(1)) >= 0 and float(pick.group(5)) > 4.0, pick.group(0) if pick else '')
        check(f'{name}: chrGoToPad takes the order', re.search(r'chrGoToPad\(\d+\) took it', log) is not None)
        rooms = [int(r) for r in re.findall(r'house walk: room (-?\d+) \(house room -?\d+\)', log)]
        if placed:
            first = int(placed.group(1))
            check(f'{name}: he starts in the level\'s rooms', bool(rooms) and rooms[0] < first, str(rooms[:6]))
            check(f'{name}: and walks into the house\'s', any(r >= first for r in rooms), str(rooms[:12]))
        arrived = re.search(r'house walk: arrived at house pad \d+ at tick (\d+)', log)
        check(f'{name}: he gets there', arrived is not None,
              '' if arrived else next((l for l in log.splitlines() if 'not there' in l), 'no arrival line'))
        gone = re.search(r'house: in the level: (\d+) level pads under it gone \((\d+) waypoints\), (\d+) put on their cut '
                         r'tile\'s piece, (\d+) level ways across it cut \((\d+) joined round it, (\d+) not\), '
                         r'(\d+) links from its doors', log)
        check(f'{name}: the level\'s paths are joined to it', gone is not None and int(gone.group(7)) > 0,
              gone.group(0) if gone else '')
        # a level way the house cut leaves no part of the level's paths cut off (a way of pads
        # round the house joins them): every line, the Horde run's too
        apart = re.findall(r'level ways across it cut \(\d+ joined round it, (\d+) not\)', log)
        check(f'{name}: no level way it cuts leaves the paths in two', bool(apart) and all(a == '0' for a in apart),
              str(apart))

        # B. Horde: the guards come out of the level round it
        log = horde(build, rom, temp / f'horde-{stage}', stage)
        placed = re.search(PLACED, log)
        check(f'{name} Horde: the path tables pass GoldenEye\'s check', 'paths: the level\'s path tables fail' not in log)
        level = re.search(r'house: in the level: (\d+) of the level\'s pads round it are ways in, (\d+) of its own', log)
        check(f'{name} Horde: the level\'s pads round it are ways in', level is not None and int(level.group(1)) > 0,
              level.group(0) if level else '')
        wave = log[log.rfind('nethook: start wave'):]
        spawns = [int(r) for r in re.findall(r'horde: wave \d+ guard at pad \d+ \(room (-?\d+)\)', wave)]
        check(f'{name} Horde: guards come', len(spawns) >= 3, f'{len(spawns)} spawned')
        if placed:
            first = int(placed.group(1))
            outside = [r for r in spawns if 0 <= r < first]
            check(f'{name} Horde: most come out of the level round it', len(outside) * 2 > len(spawns), str(spawns))

    if not failed:
        shutil.rmtree(temp, ignore_errors=True)
    print(f'{"FAIL" if failed else "PASS"}: {len(failed)} failed' + (f'; logs in {temp}' if failed else ''))
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
