"""Horde in "Your House" (docs/house-mixed-reality.md, step 3), played on the hidden PC build.

The host's Horde with the house on (HordeHouse=1 in the ini, the fixture house given by --house)
loads its theme level, Facility, with the house in it: Bond starts on a house pad and every guard
comes in at a house entrance, at most 8 alive. Breaches (step 5) stay shut until their wave: wave 5
blows two open, and guards come in by them, never by a shut one. The kitchen window is a way in
too: its glass breaks (GoldenEye's shatter) the first time a guard climbs in. Wave 5 is a swarm round, whose usual cap for
one player is 12, so the run starts there. The same Horde with the house off plays Facility
as it is. START WAVE comes from the gevr_net.txt hook; the one-player pause window that the
setup break opens is closed with its Resume button. Needs a PC build and the ROM, found as
test_split_playtest.py finds them.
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
from test_split_playtest import find_build, find_rom

ROOT = Path(__file__).resolve().parents[2]
# the pause window's Resume, in its canvas units (1707 x 960 in the 640 x 360 window)
RESUME = '1000 point 130 885\n1500 point 133 891\n2000 click 80\n'


def horde(build, rom, folder, house, wave=5):
    cmd, env, flags = prepare(build, rom, folder, '0 axis leftx 0 1\n300000 quit\n', {'gevr_net.txt': 'host horde\n'})
    (Path(folder) / 'goldeneye-vr.ini').write_text(
        f'[VR]\nFrameRate=60\nHordeStage=34\nHordeHouse={house}\nHordeStartWave={wave}\n')
    cmd += ['--house', str(ROOT / 'port/tests/house_fixture.txt')]
    hook = Path(folder) / 'gevr_net.txt'
    with open(Path(folder) / 'out.txt', 'wb') as out:
        game = subprocess.Popen(cmd, cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags)
        start, step, waved, failed = time.time(), 0, 0.0, 0
        try:
            while game.poll() is None and time.time() - start < 240:
                text = logs(folder)
                # another test's host on this PC holds the port: host again once it is free
                if step == 0 and text.count('nethook: host failed') > failed:
                    failed = text.count('nethook: host failed')
                    time.sleep(5)
                    hook.write_bytes(b'host horde\n')
                elif step == 0 and re.search(r'horde: \d+ reachable station pads', text):
                    time.sleep(2)
                    hook.write_bytes(b'wave\n')
                    step = 1
                elif step == 1 and 'nethook: start wave' in text:
                    (Path(folder) / 'gevr_script.txt').write_bytes(RESUME.encode())
                    step, waved = 2, time.time()
                # the swarm wave's 21 guards come in a few seconds once the countdown ends
                elif step == 2 and (time.time() - waved > 30 or 'horde: no spawn pad' in text):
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
    temp = Path(tempfile.mkdtemp(prefix='gevr-house-horde-'))
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    log = horde(build, rom, temp / 'house', 1)
    check('the round chooses the house', 'house: chosen:' in log)
    placed = re.search(r'house: \d+ tiles on \d+ floors added to the stan at .*rooms (\d+)\.\.(\d+)', log)
    pads = re.search(r'house: (\d+) pads \(from (\d+)\)', log)
    check('the house goes into Facility, the theme', placed is not None and pads is not None)
    inside = re.search(r'horde: in the house, (\d+) floor pads, (\d+) spawn pads \(\d+ inside them\), Bond starts on pad (-?\d+)', log)
    check('Horde takes the house pads', inside is not None and int(inside.group(1)) > 0 and int(inside.group(2)) > 0,
          inside.group(0) if inside else 'no line')
    if inside and pads:
        first, count = int(pads.group(2)), int(pads.group(1))
        check('Bond starts on a house pad', first <= int(inside.group(3)) < first + count, inside.group(0))
    check('the wave starts', re.search(r'nethook: start wave \(can start 1', log) is not None)
    spawns = re.findall(r'horde: wave (\d+) guard at pad (\d+) \(room (-?\d+)\), (\d+) alive', log)
    check('guards come', len(spawns) >= 8, f'{len(spawns)} spawned')
    check('it is the swarm wave (5)', bool(spawns) and all(w == '5' for (w, *_) in spawns))
    if placed and pads:
        rooms = range(int(placed.group(1)), int(placed.group(2)) + 1)
        first, count = int(pads.group(2)), int(pads.group(1))
        outside = [s for s in spawns if int(s[2]) not in rooms or not first <= int(s[1]) < first + count]
        check('every guard comes in on a house pad, in a house room', bool(spawns) and not outside,
              f'{outside[0]}' if outside else '')
    most = max((int(s[3]) for s in spawns), default=0)
    check('8 alive at most (a swarm round allows 12 elsewhere)', most == 8, f'most {most}')
    check('a spawn pad is always found', 'horde: no spawn pad' not in log)
    # breaches (step 5): sites on the fixture's outside walls, closed until the waves blow them
    # open; wave 5 has two open (gevr_house_breach.c gevrHouseBreachesForWave)
    breach_pads = dict(re.findall(r'house: breach (\d+) on pad (-?\d+)', log))
    # the round's own load: the stage loads again when the run starts, and each load's breaches
    # start shut
    last_load = log.rfind('house: breach 0 on pad')
    blown = re.findall(r'house: breach \(opening (\d+)\) blown open', log[last_load:])
    check('the house has breaches', len(breach_pads) >= 3, str(breach_pads))
    check('wave 5 blows two open, once each', len(blown) == 2 and len(set(blown)) == 2, str(blown))
    open_pads = {breach_pads[str(i)] for i in range(len(blown)) if str(i) in breach_pads}
    shut = [s for s in spawns if s[1] in breach_pads.values() and s[1] not in open_pads]
    check('no guard comes in by a breach still shut', not shut, str(shut[:1]))
    by_breach = [s for s in spawns if s[1] in open_pads]
    check('guards come in by an open breach', len(by_breach) > 0, f'{len(by_breach)} of {len(spawns)}')
    # windows (step 5): the fixture's kitchen window is low and on an outside wall; a guard can
    # climb in at the pad inside it, and the glass breaks the first time one does
    this_load = log[last_load:]
    windows = dict((pad, opening) for opening, pad in
                   re.findall(r'house: window \(opening (\d+)\) in room \d+: guards climb in at pad (\d+)', this_load))
    check('the kitchen window is a way in', len(windows) == 1, str(windows))
    used = {s[1] for s in re.findall(r'horde: wave (\d+) guard at pad (\d+)', this_load) if s[1] in windows}
    broken = re.findall(r'house: a guard breaks the window \(opening (\d+)\)', this_load)
    check('a guard comes in by the window', len(used) == 1, f'{len(used)} windows used')
    check('its glass breaks once, the first time', sorted(broken) == sorted(windows[p] for p in used), str(broken))

    # a boss wave (10): every breach open (gevrHouseBreachesForWave(10) = 6, the fixture has 4),
    # and the bosses come in by doors and breaches, never the window
    log = horde(build, rom, temp / 'boss', 1, wave=10)
    this_load = log[log.rfind('house: breach 0 on pad'):]
    windows = re.findall(r'guards climb in at pad (\d+)', this_load)
    blown = set(re.findall(r'house: breach \(opening (\d+)\) blown open', this_load))
    check('wave 10 blows every breach open', len(blown) == len(re.findall(r'house: breach \d+ on pad', this_load)), str(sorted(blown)))
    bosses = re.findall(r'horde: wave 10 guard at pad (\d+) \(room -?\d+\), \d+ alive, a boss', this_load)
    check('bosses come', len(bosses) > 0, f'{len(bosses)}')
    check('no boss climbs in by a window', not [b for b in bosses if b in windows], str(bosses))

    log = horde(build, rom, temp / 'level', 0)
    check('with the house off, no house', 'house: chosen:' not in log and 'horde: in the house' not in log)
    spawns = re.findall(r'horde: wave (\d+) guard at pad (\d+) \(room (-?\d+)\), (\d+) alive', log)
    most = max((int(s[3]) for s in spawns), default=0)
    check("with the house off, Facility's swarm round reaches 12 alive", most == 12, f'most {most}')
    if failed:
        print(f'run folder kept: {temp}')
    else:
        shutil.rmtree(temp, ignore_errors=True)
    print('FAIL' if failed else 'PASS: Horde plays in the house, guards at its entrances, 8 at a time')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
