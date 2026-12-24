"""The Achievements page in GoldenEye's own menus (owner, 2026-12-15: the panel keeps
its page, the native menus get one too, in pages rather than a scrolling list),
played on the hidden PC build with two unlocks in the ini (Dam's, and Old School):

  a. the mode select's fourth row (its rows 0x1C apart now, so it fits) opens the
     page, which reads the rules' count: 2 of 60, four pages of fifteen (owner: the foot
     of a page of twelve was empty);
  b. NEXT turns to page 2, as the briefing's tab does; right on the d-pad and R
     turn on, and stop at page 4 (no NEXT past the last);
  c. the cursor over page 4's last row highlights Old School;
  d. PREVIOUS, B and left on the d-pad turn back a page each, PREVIOUS or B on
     page 1 goes back to the mode select;
  e. the mode select's Cheat Options row still opens at its old place (the
     cheat page's own play test clicks it there too).
Fails on a build without the page: the fourth row is not there.
Needs a PC build and the ROM; without them it skips.
"""
import re
import tempfile

from test_boot_straight import TITLE, find_build, find_rom, run

# window thousandths of the 640x360 window (a pillarboxed 4:3; y = 3.03 a game unit + 18,
# x = 125 + 1.7 a unit). The mode select's fourth row is at y 0x12C (front.c
# MODE_ROW_Y(3)): 945. The tabs (front.h): NEXT at x 399, y 160 (803 503), PREVIOUS
# at y 260 (803 806). Page 4's last row, y 0x36 + 14 * 0x0F + 7 = 271: 839. Cheat
# Options is clicked at 866 (y 280), as test_cheats_page_play.py does.
# the title's presses, each waiting for its screen (test_boot_straight.title_starts)
SCRIPT = '\n'.join(TITLE) + """
16000 mouse 490 945
16300 mouse 491 946
17000 pad a 100
18500 mouse 803 503
18800 mouse 804 504
19500 pad a 100
20500 pad dpright 100
21500 pad rightshoulder 100
22500 pad dpright 100
23500 pad dpright 100
24500 mouse 490 839
24800 mouse 491 840
25800 mouse 803 806
26100 mouse 804 807
26800 pad a 100
27800 pad b 100
28800 pad dpleft 100
29800 mouse 490 300
30100 mouse 491 301
30800 pad b 100
33500 mouse 490 866
33800 mouse 491 867
34500 pad a 100
36500 quit
"""
INI = ('[VR]\nFrameRate=60\nAchScanned=1\nAch.m.dam=1797303332\nAch.vr.reload=1797303332\n'
       'Cheats=0\nUnlockAll=0\nGunSizeCheat=0\n')


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('SKIP: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 0
    with tempfile.TemporaryDirectory(prefix='gevr-ach-page-') as folder:
        code, log = run(build, rom, folder, SCRIPT, {'goldeneye-vr.ini': INI})
    opened = re.findall(r'achievements page: open, (\d+) of (\d+) unlocked, (\d+) pages', log)
    moves = re.findall(r'achievements page: page (\d+) of (\d+) \(rows (\d+)-(\d+)\), highlighted (\d+) \(([\w.]+)\)', log)
    pages = []
    for m in moves:   # the pages in the order they were shown (a highlight move repeats one)
        if not pages or pages[-1] != m[0]:
            pages.append(m[0])
    if pages[:1] == ['1']:
        pages = pages[1:]   # a highlight moved on page 1 before NEXT
    modesel = len(re.findall(r'cheats: Facility=\d 007=\d', log))   # init_menu06_modeselect's line
    print('opened:', opened)
    print('pages shown:', pages)
    checks = [
        ('the game ran to the end', code == 0),
        ('the fourth row opens the page: 2 of 60, four pages', opened[:1] == [('2', '60', '4')]),
        ('NEXT, then right and R, turn to page 4 and stop there, then back to page 1',
         pages[:6] == ['2', '3', '4', '3', '2', '1']),   # run() hands back the log twice
        ('page 4 holds rows 46-60', any(m[0] == '4' and m[2:4] == ('46', '60') for m in moves)),
        ('the cursor on page 4\'s last row highlights Old School',
         any(m[0] == '4' and m[5] == 'vr.reload' for m in moves)),
        ('B on page 1 goes back to the mode select', modesel >= 2),
        ('Cheat Options still opens at its old place (two rows on this file)', 'cheats: page 0 open, 2 rows' in log),
    ]
    failed = [name for name, ok in checks if not ok]
    for name, ok in checks:
        print(('PASS' if ok else 'FAIL') + ': ' + name)
    return 1 if failed else 0


if __name__ == '__main__':
    raise SystemExit(main())
