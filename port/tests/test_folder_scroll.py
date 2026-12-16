"""The folder's long lists turn in pages by the mouse wheel and by big arrows (owner, 2026-12-10:
"arrows on menu scrolling need to be much bigger and more noticeable and the mouse wheel
should let you scroll the list too"; 2026-12-15: pages, not scrolling, as the Achievements
page; then "10 items should fit on one page": a list longer than eight rows moves up into the
room under the title, ten a page), played on the hidden PC build (src/game/front.c
frontFolderOptionsDraw, FOLDER_LIFT, frontScrollArrow, frontFolderScrollBy; port/src/input.c
inputMenuWheel; the script's `wheel` is SDL's wheel event, port/pc/pc_testinput.c):

  a. Online Multiplayer's ten rows are one page: no arrows, no page to turn;
  b. Practice's Scenario list (seventeen) shows rows 1 to 10, page 1 of 2, a big dark down arrow
     beside the tenth row (the old "v" was a few pixels of a small font) and no up arrow;
  c. the wheel down two notches turns to page 2, rows 11 to 17, and stops there: the up arrow
     shows, the down one goes; the wheel chooses nothing (it was A, the weapon change, which
     the front end drops): the list stays open;
  d. the wheel up two notches turns back to rows 1 to 10 (a page a notch, stopping at the first);
  e. a click on the down arrow turns to page 2, choosing nothing;
  f. the Select Level grid (Practice's Level, the wheel there): a row of photos down;
  g. Practice's nine rows are one page; the pad down to the START tab and the wheel there
     start nothing (test_panel_scroll.py has every list's pages).

Needs a PC build and the ROM, found as test_split_playtest.py finds them. Nothing goes
online (127.0.0.1, GEVR_TEST_LOOPBACK).
"""
import re
import sys
import tempfile
from pathlib import Path

from PIL import Image

from test_boot_straight import logs, run
from test_online_folder import LIFT, TO_FOLDER, TO_PRACTICE, script
from test_split_playtest import find_build, find_rom

# the front end's 440 x 330 canvas in the 640 x 360 window: the 4:3 picture 480 wide from x 80
def win(x, y):
    return 80 + x * 480 / 440, y * 360 / 330


# the arrows of a lifted list (front.c: beside the paper's edge 0x172, 22 x 14, over the first
# row at 0x79 - FOLDER_LIFT - 2 and the tenth at 0x79 - FOLDER_LIFT + 9 * 0x14 - 2)
TOP = 0x79 - 0x1B
ARROW_X = 0x172 - 11 - 2
UP = (*win(ARROW_X - 11, TOP - 2), *win(ARROW_X + 11, TOP - 2 + 14))
DOWN = (*win(ARROW_X - 11, TOP + 9 * 0x14 - 2), *win(ARROW_X + 11, TOP + 9 * 0x14 - 2 + 14))
# the down arrow's middle, window thousandths, for the click
DOWN_AT = (round(win(ARROW_X, 0)[0] / 640 * 1000), round(win(0, TOP + 9 * 0x14 + 5)[1] / 360 * 1000))
# a lifted sub-page's rows, window thousandths (test_folder_lists.py LROWS)
LROWS = [387 - LIFT + 61 * k for k in range(10)]


def point(at, y):
    """the pointer on a sub-page's row at y (window thousandths), then the pad's A"""
    return [f'{at} mouse 300 {y}', f'{at + 300} mouse 301 {y + 1}', f'{at + 800} pad a 100']


# a. Online's folder, a shot
ONLINE = TO_FOLDER + ['21000 shot online', '21500 quit']
# b-e. Practice's Scenario (its second row), A: the list; the wheel down twice, up twice, the
# down arrow clicked
STEPS = TO_PRACTICE + point(21000, LROWS[1]) + [
    '22500 shot top', '23000 wheel -1', '23500 wheel -1', '24500 shot scrolled', '25000 wheel 1', '25300 wheel 1', '26000 shot back',
    f'26500 mouse {DOWN_AT[0]} {DOWN_AT[1]}', f'26800 mouse {DOWN_AT[0] + 1} {DOWN_AT[1] + 1}', '27500 click 120',
    '28500 shot clicked', '29000 quit']
# f. Practice's Level (its third row: Mode, Scenario, Level), A: the grid; the wheel down
LEVEL = TO_PRACTICE + point(21000, LROWS[2]) + ['23500 wheel -1', '25000 quit']
# g. Practice: the pointer parked on Bots (its fourth row), the pad's down six times: Bot Skill,
# Weapons, Length, Music, Cheats (rows 5 to 9), the START tab; the wheel down, then up
TAB = TO_PRACTICE + [f'{21000 + 400 * k} pad dpdown 100' for k in range(6)] + [
    '24000 wheel -1', '24800 wheel 1', '25800 shot tab', '26300 quit']


def dark(path, box):
    """the share of the box's pixels darker than the paper's text shadows"""
    im = Image.open(path).convert('L').crop(tuple(round(v) for v in box))
    px = im.load()
    w, h = im.size
    return sum(px[x, y] < 70 for x in range(w) for y in range(h)) / float(w * h)


def folder_lines(text):
    """the folder's page lines in order: ('all', count) or (first, last, count)"""
    out = []
    for m in re.finditer(r'folder: (?:all (\d+) rows on one page|rows (\d+) to (\d+) of (\d+))', text):
        out.append(('all', m.group(1)) if m.group(1) else (m.group(2), m.group(3), m.group(4)))
    return out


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

    def game_log(folder, log):
        return (folder / 'gevr.log').read_text(errors='replace') if (folder / 'gevr.log').exists() else log

    folder = root / 'online'
    code, log = run(build, rom, folder, script(ONLINE))
    gevr = game_log(folder, log)
    shot = folder / 'shots' / 'online.bmp'
    check('a. Online ran to its shot', code == 0 and shot.exists(), f'exit {code}; log in {folder}')
    check('a. Online\'s ten rows are one page', ('all', '10') in folder_lines(gevr) and
          not re.search(r'folder: rows \d+ to \d+ of 10', gevr), f'{folder_lines(gevr)}')
    if shot.exists():
        check('a. no arrows beside them', dark(shot, DOWN) < 0.2 and dark(shot, UP) < 0.2,
              f'down {dark(shot, DOWN):.2f}, up {dark(shot, UP):.2f} dark')

    folder = root / 'scenarios'
    code, log = run(build, rom, folder, script(STEPS))
    shots = {p.stem: p for p in (folder / 'shots').glob('*.bmp')}
    gevr = game_log(folder, log)
    seen = folder_lines(gevr)
    check('the copy ran to the end', code == 0 and len(shots) == 4, f'exit {code}, shots {sorted(shots)}; log in {folder}')
    if len(shots) < 4:
        print(f'FAIL (log in {folder})')
        return 1
    # Practice's own line first, then the list's pages; Practice's again would be the list closed
    lst = seen[seen.index(('all', '9')) + 1:] if ('all', '9') in seen else []
    check('b. Practice\'s nine rows are one page', ('all', '9') in seen, f'{seen}')
    check('b. the Scenario list shows rows 1 to 10 of 17, page 1 of 2', lst[:1] == [('1', '10', '17')] and
          'folder: rows 1 to 10 of 17, page 1 of 2' in gevr, f'{lst}')
    check('b. a big down arrow beside the tenth row', dark(shots['top'], DOWN) > 0.4, f'{dark(shots["top"], DOWN):.2f} dark')
    check('b. no up arrow at the top', dark(shots['top'], UP) < 0.2, f'{dark(shots["top"], UP):.2f} dark')
    check('c. the wheel turns to page 2, rows 11 to 17, and stops there', lst[1:2] == [('11', '17', '17')], f'{lst}')
    check('c. the up arrow shows, the down one goes',
          dark(shots['scrolled'], UP) > 0.4 and dark(shots['scrolled'], DOWN) < 0.2,
          f'up {dark(shots["scrolled"], UP):.2f}, down {dark(shots["scrolled"], DOWN):.2f}')
    check('c. the wheel chooses nothing: the list stays open', ('all', '9') not in lst, f'{lst}')
    check('d. the wheel up turns back to rows 1 to 10', lst[2:3] == [('1', '10', '17')], f'{lst}')
    check('e. a click on the down arrow turns to page 2', lst[3:] == [('11', '17', '17')], f'{lst}')

    folder = root / 'level'
    code, log = run(build, rom, folder, script(LEVEL))
    grid = re.search(r'folder: level grid, (\d+) tiles', log)
    check('f. the Level grid opened', grid is not None, f'exit {code}; log in {folder}')
    check('f. the wheel moves its cursor a row down', 'stage select: wheel to tile' in log)

    folder = root / 'tab'
    code, log = run(build, rom, folder, script(TAB))
    gevr = game_log(folder, log)
    check('g. Practice\'s nine rows on one page, no pages to turn', ('all', '9') in folder_lines(gevr) and
          not re.search(r'folder: rows \d+ to \d+ of 9', gevr), f'exit {code}, {folder_lines(gevr)}; log in {folder}')
    check('g. the wheel on the START tab starts nothing', 'practice: start' not in gevr)

    print('FAIL' if failed else 'PASS', f'({len(failed)} failed; logs in {root})')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
