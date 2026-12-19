"""The flat pause is GoldenEye's own MP pause (docs/in-game-launcher.md, step 9; GE32's): one
player online on a flat screen, START opens the watch's SCORES page ("< PLAY >", the rank,
everyone's scores in two columns) with OPTIONS under it, not the pause window; A there (or a
click on OPTIONS) opens the pause window (port/vr/vr_pause_menu.cpp) with every function it had
(src/game/mpmenu.c gevrPauseFaceUp; port/src/input.c gevrNativePauseOpen waits for it).

Played on the hidden PC build, Practice against bots: START shows the page (logged "pause:
face up", "pause face: 4 players, 2 a column"), B plays on, START shows it again, A opens the
window ("pause face: options"), and its Restart match starts the round again (a second "round:
loaded, into play"); after it, START and a click on OPTIONS open the window again. Screenshots:
shots/face.bmp (the page), shots/options.bmp (the window).

Needs a PC build and the ROM, found as test_split_playtest.py finds them. Nothing goes online
(127.0.0.1, GEVR_TEST_LOOPBACK).
"""
import os
import re
import shutil
import sys
import tempfile
from pathlib import Path

from test_boot_straight import run
from test_online_folder import TO_PRACTICE, script
from test_split_playtest import find_build, find_rom

# the pause window's Restart match (canvas units, 1707 x 960 in the 640 x 360 window: test_online_folder.py)
RESTART = (413, 893)
# the page's OPTIONS, window thousandths (under the scores: shots/face.bmp)
OPTIONS = (500, 694)
# Each step waits for what it acts on (pc_testinput.c "wait"): the round in play, the page up, the
# window open; and quit waits for the shot before it (the full suite, 2026-12-18: options2 never
# written, its frame and quit's run as one on a busy computer)
PAUSE = TO_PRACTICE + ['22500 pad start 100', '23000 wait round: loaded, into play', '30000 pad start 100',
                       '30500 wait pause: face up', '31500 shot face', '32500 pad b 100',
                       '33500 pad start 100', '34000 wait pause: face up', '34500 pad a 100', '35000 wait pause face: options',
                       '35500 shot options',
                       f'36000 point {RESTART[0]} {RESTART[1]}', f'36400 point {RESTART[0] + 7} {RESTART[1] + 3}', '37000 click 80',
                       '37500 wait round: loaded, into play', '45000 pad start 100', '45500 wait pause: face up',
                       f'46000 mouse {OPTIONS[0]} {OPTIONS[1]}', f'46300 mouse {OPTIONS[0] + 1} {OPTIONS[1] + 1}',
                       '46800 click 80', '47000 wait pause face: options', '47800 shot options2', '48500 quit']


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    temp = Path(tempfile.mkdtemp(prefix='gevr-pauseface-'))
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    code, log = run(build, rom, temp / 'pause', script(PAUSE))
    lines = [l for l in log.splitlines() if 'pause' in l and ('face' in l or 'panel' in l)]
    check('Practice played', 'practice: start' in log, f'exit {code}')
    check('START: GoldenEye\'s page, not the window', log.count('pause: face up') >= 2, f'{lines}')
    listed = re.findall(r'pause face: (\d+) players, (\d+) a column', log)
    check('the page lists the match in two columns', bool(listed) and int(listed[0][0]) >= 2
          and int(listed[0][1]) == (int(listed[0][0]) + 1) // 2, f'{listed}')
    check('A on it: the pause window', 'pause face: options' in log, f'{lines}')
    check('the window\'s Restart match plays the round again', log.count('round: loaded, into play') >= 2,
          f'{log.count("round: loaded, into play")} round(s)')
    check('a click on OPTIONS: the window again', log.count('pause face: options') >= 2, f'{lines}')
    for name in ('face', 'options', 'options2'):
        check(f'shot {name}', (temp / 'pause' / 'shots' / f'{name}.bmp').exists())
    keep = os.environ.get('GEVR_SHOTS_OUT')   # the shots kept to look at (a passing test's folder goes)
    if keep:
        Path(keep).mkdir(parents=True, exist_ok=True)
        for shot in temp.glob('*/shots/*.bmp'):
            shutil.copy(shot, Path(keep) / shot.name)
    print('PASS' if not failed else 'FAIL: ' + ', '.join(failed) + f' (logs in {temp})')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
