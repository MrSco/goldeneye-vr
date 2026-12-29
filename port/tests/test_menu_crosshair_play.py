"""GoldenEye's crosshair on every page, played (issue #447; owner, 2026-12-28: "make the crosshair pointer
consistant accorss screens"): the hidden PC build with real pads, keys and a mouse, and the crosshair found in the
pictures by its red. Three copies at once; test_menu_crosshair.py has the rules one by one.

  a. the folder's pages (Practice): there from the first frame, before anything is pushed, beside the lit line; the
     d-pad and the keys take it down a line with the band; the left stick moves it alone, and A takes the line under
     it, not the one the d-pad was on; the mouse moves it where it goes;
  b. a hosted lobby on a 16:9 screen with two players, a page each side by side: each has its own, each pad's stick moves its own only,
     the mouse the first player's; round;
  c. the running match's folder of the two, the same: there, on the lit line, the stick's, the size of a page's.

Needs a PC build and the ROM. Nothing goes online (127.0.0.1).
# gevr_run_tests: hosts on the game's port
"""
import os
import re
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

os.environ.setdefault('GEVR_TEST_NO_PRESS_START', '1')   # the runner's: a match plays on at once

from PIL import Image

from test_boot_straight import run
from test_mpfolder_restored import fake_lobby, start
from test_online_folder import HOST, LROWS, TO_PRACTICE, kill_copies, script
from test_split_playtest import find_build, find_rom

LINE = 61 * 0.36   # a page's line, in the picture's pixels (test_online_folder.py ROWS, thousandths of 360)
PAGE = TO_PRACTICE + ['21000 shot open', '21500 pad dpdown 100', '22200 shot dpad', '22600 key Down 100', '23300 shot key',
                      '23700 axis lefty -0.8 200', '24700 shot stick', '25000 pad a 100', '26000 shot chosen', '26300 pad b 100',
                      f'27000 mouse 300 {LROWS[6]}', f'27300 mouse 320 {LROWS[6]}', '28000 shot mouse', '28500 quit']
TWO = HOST[:-1] + ['24000 wait after menu=26 sched', '26500 pad2 start 100', '28000 pad2 a 100', '29500 pad dpdown 100', '29500 pad2 dpdown 100']
LOBBY = TWO + ['30200 pad2 dpdown 100', '31000 shot dpad', '31500 axis2 leftx -0.8 300', '32500 shot two', '33000 axis lefty 0.8 300', '34000 shot one',
               '34500 mouse 200 300', '34800 mouse 220 320', '35500 shot mouse', '36000 quit']
MATCH = TWO + ['32000 pad start 100',   # the second is READY as they join
               '33000 wait round: loaded, into play', '38500 pad start 100', '40500 pad a 100', '42500 pad dpdown 100', '43100 shot dpad',
               '43500 axis leftx -0.8 300', '44500 shot stick', '45000 quit']


def crosshair(path, half=None, side=None):
    """(x, y, width, height) of the crosshair in the picture, or in its upper (0) or lower (1) half, or on its left (0)
    or right (1) side: its red, apart from the paper's paler CONFIDENTIAL; None for none"""
    im = Image.open(path).convert('RGB')
    w, h = im.size
    px = im.load()
    rows = range(0, h) if half is None else range(half * h // 2, (half + 1) * h // 2)
    # a match's page: the red of the health arcs is further right, above no page
    across = range(w) if side is None else range(side * w // 2, (side + 1) * w // 2)
    at = [(x, y) for y in rows for x in across if px[x, y][0] > 120 and px[x, y][1] < 60 and px[x, y][2] < 60]
    if len(at) < 20:
        return None
    xs, ys = [p[0] for p in at], [p[1] for p in at]
    return (min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2, max(xs) - min(xs) + 1, max(ys) - min(ys) + 1


def near(a, b, by=6):
    return a is not None and b is not None and abs(a[0] - b[0]) <= by and abs(a[1] - b[1]) <= by


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    temp = Path(tempfile.mkdtemp(prefix='gevr-menu-crosshair-'))
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    server, env = fake_lobby()
    start([])

    def play(tag, shape, lines):
        folder = temp / tag
        code, log = run(build, rom, folder, script(lines), {'goldeneye-vr.ini': f'[VR]\nFrameRate=60\nScreenShape={shape}\n'}, env_extra=env)
        kill_copies(folder)
        return code, log, {p.stem: p for p in (folder / 'shots').glob('*.bmp')}

    try:
        with ThreadPoolExecutor(3) as pool:
            page, lobby, match = [f.result() for f in (pool.submit(play, 'page', 0, PAGE), pool.submit(play, 'lobby', 1, LOBBY),
                                                       pool.submit(play, 'match', 0, MATCH))]
    finally:
        server.shutdown()

    code, log, shots = page
    check('a. the folder\'s run to its end', code == 0 and len(shots) == 6, f'exit {code}, {sorted(shots)}')
    if len(shots) == 6:
        at = {k: crosshair(p) for k, p in shots.items()}
        check('a. there before anything is pushed', at['open'] is not None, f'{at["open"]}')
        check('a. the d-pad, then the key Down: a line further each, the crosshair with it', at['dpad'] and at['key']
              and abs(at['dpad'][1] - LROWS[4] * 0.36) < 8 and abs(at['key'][1] - at['dpad'][1] - LINE) < 6, f'{at["dpad"]}, {at["key"]}')
        check('a. the stick moves it up, along no line', at['stick'] and at['key'][1] - at['stick'][1] > 1.5 * LINE
              and abs(at['stick'][0] - at['key'][0]) < 6, f'{at["key"]} to {at["stick"]}')
        # a slower copy's push goes less far: the line it is on now, told by its own page
        on = round((at['stick'][1] / 0.36 - LROWS[0]) / 61) if at['stick'] else -1
        opens = ('folder: Mode list, ', 'folder: Scenario list, ', 'folder: level grid, ')
        came = [w for w in opens + ('folder: Bot Skill list, ',) if w in log]
        check('a. A takes the line under it, not the d-pad\'s Bot Skill', 0 <= on < 3 and came == [opens[on]], f'line {on + 1}: {came}')
        check('a. the mouse has it where it goes', at['mouse'] and abs(at['mouse'][0] - 0.320 * 640) < 5
              and abs(at['mouse'][1] - LROWS[6] * 0.36) < 5, f'{at["mouse"]}')

    code, log, shots = lobby
    check('b. the lobby\'s run to its end', code == 0 and len(shots) == 4, f'exit {code}, {sorted(shots)}')
    if len(shots) == 4:
        at = {k: (crosshair(p, side=0), crosshair(p, side=1)) for k, p in shots.items()}
        check('b. each page has its own', all(at['dpad']), f'{at["dpad"]}')
        check('b. round', all(c and abs(c[2] - c[3]) <= 7 for c in at['dpad']), f'{at["dpad"]}')
        check('b. player 2\'s stick moves player 2\'s only', near(at['two'][0], at['dpad'][0], 2) and at['two'][1]
              and at['dpad'][1][0] - at['two'][1][0] > 30, f'{at["dpad"]} to {at["two"]}')
        check('b. player 1\'s stick moves player 1\'s only', near(at['one'][1], at['two'][1], 2) and at['one'][0]
              and at['one'][0][1] - at['two'][0][1] > 30, f'{at["two"]} to {at["one"]}')
        check('b. the mouse has player 1\'s only', near(at['mouse'][1], at['one'][1], 2) and at['mouse'][0]
              and abs(at['mouse'][0][0] - 0.220 * 640) < 5 and abs(at['mouse'][0][1] - 0.320 * 360) < 5, f'{at["mouse"]}')

    code, log, shots = match
    check('c. the match\'s run to its end', code == 0 and len(shots) == 2, f'exit {code}, {sorted(shots)}')
    if len(shots) == 2:
        at = {k: crosshair(p, 0) for k, p in shots.items()}
        check('c. on the match\'s folder too', at['dpad'] is not None, f'{at["dpad"]}')
        check('c. the stick moves it along the line', at['stick'] and at['dpad'] and at['dpad'][0] - at['stick'][0] > 40
              and abs(at['dpad'][1] - at['stick'][1]) < 4, f'{at["dpad"]} to {at["stick"]}')
        check('c. round, and the size of a page\'s', at['dpad'] and abs(at['dpad'][2] - at['dpad'][3]) <= 5 and abs(at['dpad'][3] - 32) <= 5, f'{at["dpad"]}')

    if failed:
        print(f'run folders kept: {temp}')
    print('FAIL' if failed else 'PASS: one crosshair, on every page, for the stick, the d-pad, the keys and the mouse')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
