# gevr_run_tests: hosts on the game's port
"""Every object lying in a match is whole, so its shade draws as the cartridge's (#404).

A player's report: in a generated Deathmatch some ammo crates and guns drew red, others blue
("RGB pickups"). An object's darkening counts the shots it has taken (propobj.c
objGetShotsTaken: damage taken x 3 / health), which chrobjRenderProp folds into the shade it
draws with. The generated Deathmatch made its pickups (gevr_arena.c) with the two fields
swapped: health 0, 1000 taken. The division by zero was INT_MIN on a PC, the shade's alpha
wrapped negative and set the fog colour's top byte, and the blend drew the pickups red, by as
much as the room's shade (or blue, mixed into a fogged mission's colour).

Two copies play Practice on the hidden PC build, side by side: Archives (Full), the generated
Deathmatch (MpStage 88), and the cartridge's own multiplayer Archives (MpStage 24). Once each
round runs, the cheat hook "props99999" (bondview2.c gevrCheatProbe) lists every object in the
mission with its health, damage taken and the shots its shade counts:

  a. the pickups are there (guns, and the generated Deathmatch's ammo crates)
  b. every object has health, as the cartridge's setups and presets give it
  c. no object counts shots it never took: none taken, none counted, before anyone fires

Needs a PC build and the ROM, found as test_split_playtest.py finds them. The windows stay
hidden and nothing goes online (127.0.0.1, GEVR_TEST_LOOPBACK).
"""
import os
import re
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

from test_boot_straight import prepare
from test_online_folder import TO_PRACTICE, script
from test_split_playtest import find_build, find_rom

PROPDEF_COLLECTABLE, PROPDEF_AMMO = 8, 20
PLAY = TO_PRACTICE + ['22500 pad start 100', '150000 quit']
INI = '[VR]\nFrameRate=60\nMpScenario=0\nMpBotCount=1\nMpBotDifficulty=0\nMpBotMode=2\nMpLength=0\nMpStage={}\n'
CASES = {'generated': 88, 'cartridge': 24}
PROPS_RX = (r'cheathook: props: type (\d+) model (\d+) setup (-?\d+) at \S+ \S+ \S+ shade \S+ flags \S+'
            r' health (-?[\d.]+) taken (-?[\d.]+) shots (-?\d+)')


def play(build, rom, folder, stage, out):
    cmd, env, flags = prepare(build, rom, folder, script(PLAY), {'goldeneye-vr.ini': INI.format(stage)})
    p = subprocess.Popen(cmd, cwd=folder, env=env, stdout=open(folder / 'out.txt', 'wb'),
                         stderr=subprocess.STDOUT, creationflags=flags)

    def log():
        try:
            return (folder / 'gevr.log').read_text(errors='replace')
        except OSError:
            return ''

    try:
        end = time.time() + 120
        while time.time() < end and p.poll() is None and 'practice: round' not in log() \
                and 'round: loaded, into play' not in log():
            time.sleep(0.5)
        time.sleep(8)   # past the start, Bond standing
        tmp = folder / 'gevr_cheat.txt.tmp'
        tmp.write_text('props99999\n')
        os.replace(tmp, folder / 'gevr_cheat.txt')
        seen, steady = -1, 0
        end = time.time() + 20
        while time.time() < end and p.poll() is None and steady < 4:   # the listing done: 2 s with no new line
            n = len(re.findall(PROPS_RX, log()))
            steady = steady + 1 if n == seen and n > 0 else 0
            seen = n
            time.sleep(0.5)
        out['objs'] = [(int(t), int(m), int(s), float(h), float(d), int(n)) for t, m, s, h, d, n in
                       re.findall(PROPS_RX, log())]
        out['alive'] = p.poll() is None
    finally:
        p.kill()
        p.wait()


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    root = Path(tempfile.mkdtemp(prefix='gevr-pickup-shade-'))
    results = {name: {} for name in CASES}
    threads = []
    for name, stage in CASES.items():
        (root / name).mkdir(parents=True)
        threads.append(threading.Thread(target=play, args=(build, rom, root / name, stage, results[name])))
    for t in threads:
        t.start()
    for t in threads:
        t.join()

    failed = []

    def check(label, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + label + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(label)

    for name in CASES:
        objs = results[name].get('objs', [])
        check(f'{name}: the copy ran to the listing', results[name].get('alive', False))
        guns = [o for o in objs if o[0] == PROPDEF_COLLECTABLE]
        crates = [o for o in objs if o[0] == PROPDEF_AMMO]
        if name == 'generated':
            check(f'{name}: a. the 16 guns and the ammo crates are lying there', len(guns) >= 16 and len(crates) >= 8,
                  f'{len(guns)} guns, {len(crates)} crates of {len(objs)} objects')
        else:
            check(f'{name}: a. the guns are lying there', len(guns) >= 4, f'{len(guns)} guns of {len(objs)} objects')
        no_health = [o for o in objs if not o[3] > 0]
        check(f'{name}: b. every object has health', objs and not no_health,
              f'{len(no_health)} of {len(objs)} without, type/model/setup '
              + ', '.join(f'{t}/{m}/{s} health {h:.0f}' for t, m, s, h, d, n in no_health[:4]) if no_health
              else f'{len(objs)} objects')
        shot = [o for o in objs if o[4] != 0 or o[5] != 0]
        check(f'{name}: c. none counts shots before anyone fires', objs and not shot,
              ', '.join(f'{t}/{m}/{s} taken {d:.0f} shots {n}' for t, m, s, h, d, n in shot[:4]))
    print('PASS' if not failed else f'FAIL: {len(failed)} check(s) (logs in {root})')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
