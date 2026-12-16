"""The folder's long lists turn in pages by the mouse wheel and by big arrows (owner, 2026-12-10:
"arrows on menu scrolling need to be much bigger and more noticeable and the mouse wheel
should let you scroll the list too"; 2026-12-15: pages, not scrolling, as the Achievements
page), played on the hidden PC build (src/game/front.c
frontFolderOptionsDraw, frontScrollArrow, frontFolderScrollBy; port/src/input.c
inputMenuWheel; the script's `wheel` is SDL's wheel event, port/pc/pc_testinput.c):

  a. Online Multiplayer has ten rows and the page shows eight: rows 1 to 8, page 1 of 2, and a
     big dark down arrow beside the last row (the old "v" was a few pixels of a small font);
  b. the wheel down two notches turns to page 2, rows 9 and 10, and stops there: the up arrow
     shows, the down one goes; the wheel chooses nothing (it was A, the weapon change, which
     the front end drops): the page is still Online Multiplayer's;
  c. the wheel up two notches turns back to rows 1 to 8 (a page a notch, stopping at the first);
  d. a click on the down arrow turns to page 2, choosing nothing;
  e. the Select Level grid (Practice's Level, the wheel there): a row of photos down;
  f. Practice's nine rows with the cursor on the START tab (the pad's down from Bots, past
     Cheats, onto page 2's one row): the wheel down leaves it, the wheel up turns to rows 1 to 8,
     starting nothing (it did nothing there: the draw kept the tab on the last row's page,
     front.c frontPanelScrollBy; test_panel_scroll.py has every list).

Needs a PC build and the ROM, found as test_split_playtest.py finds them. Nothing goes
online (127.0.0.1, GEVR_TEST_LOOPBACK).
"""
import re
import sys
import tempfile
from pathlib import Path

from PIL import Image

from test_boot_straight import logs, run
from test_online_folder import TO_FOLDER, TO_PRACTICE, script
from test_split_playtest import find_build, find_rom

# the front end's 440 x 330 canvas in the 640 x 360 window: the 4:3 picture 480 wide from x 80
def win(x, y):
    return 80 + x * 480 / 440, y * 360 / 330


# the arrows (front.c: beside the paper's edge 0x172, 22 x 14, over the first row at 0x79 - 2
# and the eighth at 0x79 + 7 * 0x14 - 2)
ARROW_X = 0x172 - 11 - 2
UP = (*win(ARROW_X - 11, 0x77), *win(ARROW_X + 11, 0x77 + 14))
DOWN = (*win(ARROW_X - 11, 0x79 + 7 * 0x14 - 2), *win(ARROW_X + 11, 0x79 + 7 * 0x14 - 2 + 14))
# the down arrow's middle, window thousandths, for the click
DOWN_AT = (round(win(ARROW_X, 0)[0] / 640 * 1000), round(win(0, 0x79 + 7 * 0x14 + 5)[1] / 360 * 1000))

STEPS = TO_FOLDER + [
    '21000 shot top', '21500 wheel -1', '22000 wheel -1', '23000 shot scrolled', '23500 wheel 1', '23800 wheel 1', '24500 shot back',
    f'25000 mouse {DOWN_AT[0]} {DOWN_AT[1]}', f'25300 mouse {DOWN_AT[0] + 1} {DOWN_AT[1] + 1}', '26000 click 120',
    '27000 shot clicked', '27500 quit']
# e. Practice's Level (its third row: Mode, Scenario, Level; test_folder_lists.py ROWS[2]), A: the
# grid; the wheel down
LEVEL = TO_PRACTICE + ['21000 mouse 300 509', '21300 mouse 301 510', '21800 pad a 100', '23500 wheel -1',
                       '25000 quit']
# f. Practice: the pointer parked on Bots (its fourth row), the pad's down six times: Bot Skill,
# Weapons, Length, Music, Cheats (rows 2 to 9), the START tab; the wheel down, then up
TAB = TO_PRACTICE + [f'{21000 + 400 * k} pad dpdown 100' for k in range(6)] + [
    '24000 wheel -1', '24800 wheel 1', '25800 shot tab', '26300 quit']


def dark(path, box):
    """the share of the box's pixels darker than the paper's text shadows"""
    im = Image.open(path).convert('L').crop(tuple(round(v) for v in box))
    px = im.load()
    w, h = im.size
    return sum(px[x, y] < 70 for x in range(w) for y in range(h)) / float(w * h)


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    root = Path(tempfile.mkdtemp(prefix='gevr-folder-scroll-'))
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    folder = root / 'online'
    code, log = run(build, rom, folder, script(STEPS))
    shots = {p.stem: p for p in (folder / 'shots').glob('*.bmp')}
    gevr = (folder / 'gevr.log').read_text(errors='replace') if (folder / 'gevr.log').exists() else log
    seen = re.findall(r'folder: rows (\d+) to (\d+) of (\d+)', gevr)
    check('the copy ran to the end', code == 0 and len(shots) == 4, f'exit {code}, shots {sorted(shots)}; log in {folder}')
    if len(shots) < 4:
        print(f'FAIL (log in {folder})')
        return 1
    check('a. Online shows rows 1 to 8 of 10, page 1 of 2', seen[:1] == [('1', '8', '10')] and
          'folder: rows 1 to 8 of 10, page 1 of 2' in gevr, f'{seen}')
    check('a. a big down arrow beside the last row', dark(shots['top'], DOWN) > 0.4, f'{dark(shots["top"], DOWN):.2f} dark')
    check('a. no up arrow at the top', dark(shots['top'], UP) < 0.2, f'{dark(shots["top"], UP):.2f} dark')
    check('b. the wheel turns to page 2, rows 9 to 10, and stops there', seen[1:2] == [('9', '10', '10')], f'{seen}')
    check('b. the up arrow shows, the down one goes',
          dark(shots['scrolled'], UP) > 0.4 and dark(shots['scrolled'], DOWN) < 0.2,
          f'up {dark(shots["scrolled"], UP):.2f}, down {dark(shots["scrolled"], DOWN):.2f}')
    opened = [l for l in gevr.splitlines() if re.search(r'online: (host|quick|join|play or watch)|folder: .* list|bots: editor', l)]
    check('b. the wheel chooses nothing', not opened, f'{opened}')
    check('c. the wheel up turns back to rows 1 to 8', seen[2:3] == [('1', '8', '10')], f'{seen}')
    check('d. a click on the down arrow turns to page 2', seen[3:] == [('9', '10', '10')], f'{seen}')

    folder = root / 'level'
    code, log = run(build, rom, folder, script(LEVEL))
    grid = re.search(r'folder: level grid, (\d+) tiles', log)
    check('e. the Level grid opened', grid is not None, f'exit {code}; log in {folder}')
    check('e. the wheel moves its cursor a row down', 'stage select: wheel to tile' in log)

    folder = root / 'tab'
    code, log = run(build, rom, folder, script(TAB))
    gevr = (folder / 'gevr.log').read_text(errors='replace') if (folder / 'gevr.log').exists() else log
    seen = [s for s in re.findall(r'folder: rows (\d+) to (\d+) of (\d+)', gevr) if s[2] == '9']   # Practice's
    check('f. the pad down to the START tab: page 2, row 9 of 9', seen[:2] == [('1', '8', '9'), ('9', '9', '9')],
          f'exit {code}, {seen}; log in {folder}')
    check('f. the wheel up on the START tab turns to rows 1 to 8', seen[2:] == [('1', '8', '9')], f'{seen}')
    check('f. the wheel starts nothing', 'practice: start' not in gevr)

    print('FAIL' if failed else 'PASS', f'({len(failed)} failed; logs in {root})')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
