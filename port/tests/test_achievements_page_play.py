"""The Achievements page in GoldenEye's own menus (owner, 2026-12-15: the panel keeps
its page, the native menus get one too), played on the hidden PC build with two
unlocks in the ini (Dam's, and Old School):

  a. the mode select's fourth row (its rows 0x1C apart now, so it fits) opens the
     page, which reads the rules' count: 2 of 60;
  b. the cursor pushed below the list scrolls it a row at a time (quicker as it is
     held), to the end: the last twelve, Old School highlighted;
  c. pushed above the list, it scrolls back to the top;
  d. B goes back to the mode select;
  e. the mode select's Cheat Options row still opens at its old place (the
     cheat page's own play test clicks it there too).
Fails on a build without the page: the fourth row is not there.
Needs a PC build and the ROM; without them it skips.
"""
import re
import tempfile

from test_boot_straight import find_build, find_rom, run

# window thousandths of the 640x360 window (a pillarboxed 4:3; y = 3.03 a game unit + 18).
# The mode select's fourth row is at y 0x12C (front.c MODE_ROW_Y(3)); the page's list
# runs y 0x3C to 0xFC, so 840 (y 271) is below it and 150 (y 44) above it; Cheat Options
# is clicked at 866 (y 280), as test_cheats_page_play.py does.
SCRIPT = """6000 pad start 100
8000 pad start 100
10000 pad start 100
12000 pad start 100
14000 pad start 100
16000 mouse 490 945
16300 mouse 491 946
17000 pad a 100
19000 mouse 490 840
19300 mouse 491 841
29000 mouse 490 150
29300 mouse 491 151
39000 pad b 100
41000 mouse 490 866
41300 mouse 491 867
42000 pad a 100
44000 quit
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
    opened = re.findall(r'achievements page: open, (\d+) of (\d+) unlocked', log)
    rows = re.findall(r'achievements page: rows (\d+)-(\d+) of (\d+), highlighted (\d+) \(([\w.]+)\)', log)
    modesel = len(re.findall(r'cheats: Facility=\d 007=\d', log))   # init_menu06_modeselect's line
    ends = [r for r in rows if r[1] == r[2]]
    tops_after_end = rows[rows.index(ends[0]) + 1:] if ends else []
    print('opened:', opened)
    print('scrolled to the end:', ends[:1], 'then back to', tops_after_end[-1:] if tops_after_end else None)
    checks = [
        ('the game ran to the end', code == 0),
        ('the fourth row opens the page: 2 of 60', opened[:1] == [('2', '60')]),
        ('below the list it scrolls to the end, Old School highlighted',
         bool(ends) and ends[0][:2] == ('49', '60') and ends[0][4] == 'vr.reload'),
        ('it scrolled a row at a time', len(rows) >= 48 and all(int(b[0]) - int(a[0]) in (-1, 0, 1)
                                                                for a, b in zip(rows, rows[1:]))),
        ('above the list it scrolls back to the top', bool(tops_after_end) and tops_after_end[-1][0] == '1'),
        ('B goes back to the mode select', modesel >= 2),
        ('Cheat Options still opens at its old place (two rows on this file)', 'cheats: page 0 open, 2 rows' in log),
    ]
    failed = [name for name, ok in checks if not ok]
    for name, ok in checks:
        print(('PASS' if ok else 'FAIL') + ': ' + name)
    return 1 if failed else 0


if __name__ == '__main__':
    raise SystemExit(main())
