"""PRESS START when a match loads (GE32's "Press Start"), played on the hidden PC build.

Practice on Bunker II with three bots, the prompt on (the other play tests turn it off:
test_boot_straight.py prepare, GEVR_TEST_NO_PRESS_START). After the load:

a. the host waits for a press (src/game/gevr_pressstart.c armed by lv.c), the prompt drawn
   (a shot of it);
b. while it waits the stick held forward moves it nowhere ("where", the cheat hook);
c. START lets it go, once;
d. then the same stick walks it (the press opened no pause: it is the prompt's);
e. the bots never wait (only this machine's players do).

Needs a PC build and the ROM, found as test_split_playtest.py finds them.
Nothing goes online (127.0.0.1, GEVR_TEST_LOOPBACK).
"""
import math
import re
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from test_boot_straight import logs, prepare
from test_online_folder import FIRST, TO_MULTIPLAYER, script
from test_split_playtest import find_build, find_rom

PLAY = TO_MULTIPLAYER + [f'18500 mouse 290 {FIRST["practice"]}', f'18800 mouse 291 {FIRST["practice"] + 1}',
                         '19500 pad a 100', '22500 pad start 100', '90000 quit']
INI = '[VR]\nFrameRate=60\nMpScenario=0\nMpBotCount=3\nMpBotDifficulty=0\nMpStage=27\nMpLength=1\nMpWarmup=0\n'
WHERE_RX = r'cheathook: where: at (-?\d+) (-?\d+) (-?\d+)'


def own_log(folder):
    f = Path(folder) / 'gevr.log'
    return f.read_text(errors='replace') if f.exists() else ''


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    folder = Path(tempfile.mkdtemp(prefix='gevr-press-start-')) / 'host'
    cmd, env, flags = prepare(build, rom, folder, script(PLAY), {'goldeneye-vr.ini': INI},
                              env_extra={'GEVR_TEST_NO_PRESS_START': '0'})
    spots = {}
    notes = []
    with open(folder / 'out.txt', 'wb') as out:
        p = subprocess.Popen(cmd, cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags)
        try:
            def wait(rx, secs, since=0):
                end = time.time() + secs
                while time.time() < end and p.poll() is None:
                    m = re.search(rx, own_log(folder)[since:])
                    if m:
                        return m
                    time.sleep(0.2)
                return None

            def where(name):
                since = len(own_log(folder))
                (folder / 'gevr_cheat.txt').write_text('where\n')
                m = wait(WHERE_RX, 5, since)
                if m:
                    spots[name] = tuple(int(v) for v in m.groups())

            if not wait(r'pressstart: player 0 waits for a press', 120):
                notes.append('never armed')
                return
            wait(r'round: loaded, into play', 20)
            time.sleep(1.5)
            where('loaded')
            (folder / 'gevr_script.txt').write_text('0 axis lefty -1 3000\n1500 shot press_start\n')
            time.sleep(3.6)
            where('held')
            (folder / 'gevr_script.txt').write_text('0 pad start 150\n1200 shot after_press\n')
            if not wait(r'pressstart: player 0 pressed start', 5):
                notes.append('the press never let it go')
            time.sleep(1.5)
            where('released')
            (folder / 'gevr_script.txt').write_text('0 axis lefty -1 2500\n')
            time.sleep(3.0)
            where('walked')
            time.sleep(1.0)
        finally:
            p.kill()
            p.wait()
    gevr = logs(folder)
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    def dist(a, b):
        return math.dist(spots[a], spots[b]) if a in spots and b in spots else -1

    check('nothing stopped short', not notes, str(notes))
    check('a. the host waits for a press after the load', 'pressstart: player 0 waits for a press' in gevr)
    check('a. a shot of the prompt', (folder / 'shots' / 'press_start.bmp').exists())
    check('b. the stick held moves it nowhere while it waits', 0 <= dist('loaded', 'held') < 5, f'{dist("loaded", "held"):.0f} units, {spots}')
    presses = re.findall(r'pressstart: player 0 pressed start', own_log(folder))   # gevr.log alone (logs() has out.txt too)
    check('c. START lets it go, once', len(presses) == 1, f'{len(presses)}')
    # a pause open (START's own job) would hold the walk below, and shows in shots/after_press
    check('d. then the stick walks it (no pause opened by the press)', dist('released', 'walked') > 100,
          f'{dist("released", "walked"):.0f} units')
    check('e. only this machine\'s players wait (no bot)', not re.search(r'pressstart: player [1-9] waits', gevr))
    check('nobody went by the time limit', 'goes by itself' not in gevr)
    print('PASS' if not failed else 'FAIL: ' + ', '.join(failed) + f' (log in {folder})')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
