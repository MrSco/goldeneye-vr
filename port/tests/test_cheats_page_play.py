"""GoldenEye's own Cheat Options page is the one cheat page (owner, 2026-12-15), played
on the hidden PC build with a fresh file, Cheats=0 and UnlockAll=0:

  a. the mode select's third row opens Cheat Options before the file has earned a
     cheat: Unlock All and Gun Size are its rows (two rows);
  b. A on Unlock All: on, saved, and every cheat listed at once (31 rows, the
     hidden ones with them); A on the first cheat (Invincibility): on, saved in Cheats;
  c. PREVIOUS: the mode select reads Unlock all live (Facility and 007 open);
  d. Cheat Options again, Unlock All off: Facility and 007 locked again in the same
     run, and Invincibility, still on, stays listed (three rows);
  e. back at the file select its line counts the one cheat, as the page has it.
Fails on the launcher-tab build: its Cheat Options page had neither row.
Needs a PC build and the ROM; without them it skips.
"""
import re
import tempfile
from pathlib import Path

from test_boot_straight import TITLE, find_build, find_rom, run

# window thousandths of the 640x360 window (a pillarboxed 4:3; y = 3.03 a game unit + 18,
# x = 125 + 1.7 a unit). Mode select's third row (Cheat Options, y 275 on); the page's
# rows from y 0x35: two rows 20 apart, 31 rows 16 apart (front.c gevrCheatPagePitch)
UNLOCK = '330 204'           # row 0, either pitch
FIRST_CHEAT = '330 299'      # row 2 of 31: Invincibility
# the title's presses, each waiting for its screen (test_boot_straight.title_starts)
SCRIPT = '\n'.join(TITLE) + """
16000 mouse 490 866
16300 mouse 491 867
17000 pad a 100
19000 mouse {u}
19300 mouse {u1}
20000 pad a 100
21500 mouse {c}
21800 mouse {c1}
22500 pad a 100
24000 pad b 100
26000 mouse 490 866
26300 mouse 491 867
27000 pad a 100
29000 mouse {u}
29300 mouse {u1}
30000 pad a 100
31500 pad b 100
33500 pad b 100
36000 quit
"""


def nudge(xy):
    x, y = map(int, xy.split())
    return f'{x + 1} {y + 1}'


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('SKIP: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 0
    script = SCRIPT.format(u=UNLOCK, u1=nudge(UNLOCK), c=FIRST_CHEAT, c1=nudge(FIRST_CHEAT))
    with tempfile.TemporaryDirectory(prefix='gevr-cheats-page-') as folder:
        ini = 'goldeneye-vr.ini'
        code, log = run(build, rom, folder, script, {ini: '[VR]\nFrameRate=60\nCheats=0\nUnlockAll=0\nGunSizeCheat=0\n'})
        saved = (Path(folder) / ini).read_text().splitlines()
    toggles = re.findall(r'cheats: page (\d+) row (\d+) (on|off), (\d+) rows, Cheats=(\w+) UnlockAll=(\d)', log)
    gates = re.findall(r'cheats: Facility=(\d) 007=(\d)', log)
    print('toggles:', toggles)
    print('mode select gates:', gates)
    checks = [
        ('the game ran to the end', code == 0),
        ('Unlock All on lists every cheat (31 rows)', len(toggles) > 0 and toggles[0][:4] == ('0', '0', 'on', '31')),
        ('A on the first cheat ticks Invincibility (Cheats=4)', len(toggles) > 1 and toggles[1][1:3] == ('2', 'on')
         and toggles[1][4] == '4'),
        ('Unlock All off keeps the ticked cheat listed (3 rows)', len(toggles) > 2 and toggles[2][:4] == ('0', '0', 'off', '3')),
        ('the mode select reads Unlock all live: locked, open, locked again',
         gates[:3] == [('0', '0'), ('1', '1'), ('0', '0')]),
        ('saved: UnlockAll=0, Cheats=4', 'UnlockAll=0' in saved and 'Cheats=4' in saved),
        ('the file select line counts the one cheat', 'title: info line "Starts with: 1 cheat"' in log),
    ]
    for name, ok in checks:
        print(('PASS ' if ok else 'FAIL ') + name)
    return int(not all(ok for _, ok in checks))


if __name__ == '__main__':
    raise SystemExit(main())
