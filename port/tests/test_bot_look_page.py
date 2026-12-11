"""EDIT BOT's Look opens a page of every look's portrait, as FACE's Character does (owner,
2026-12-10: a bot's Look gets "a portrait grid like Character", saved faces included;
src/game/gevr_online.c onlineBotLookOpen), played on the hidden PC build with a player's pad
and pointer. Practice with bots, one saved face (Tester, on Jaws's body), Bot 1 edited:

  a. A on Look opens the page: As All looks, every character, the saved face (1 + 64 + 1),
     the cursor on the one it has (As All looks), portraits drawn;
  b. up (to the last, the saved face) and A: bot 1 wears Tester; A again, down (to the
     first), right ten times (character 9: Jaws) and A: bot 1 is Jaws, saved (MpBot1Look=109);
  c. A, right and B: the page backed out of changes nothing;
  d. right on the Look row still steps it (Jaws to the next character, Oddjob: 110).

Needs a PC build and the ROM, found as test_split_playtest.py finds them.
Nothing goes online (127.0.0.1, GEVR_TEST_LOOPBACK).
"""
import re
import sys
import tempfile
from pathlib import Path

from PIL import Image

from test_boot_straight import run
from test_online_folder import ROW, TO_PRACTICE, script
from test_split_playtest import find_build, find_rom

# Practice's Bots row; the BOTS page's first row (Bot 1); EDIT BOT's first (Look)
EDIT_BOTS, FIRST_ROW = ROW['bots'], 387


def point(at, y):
    # the pointer puts the band on the row, then leaves before A (over the page it opens, it
    # would move the page's cursor)
    return [f'{at} mouse 300 {y}', f'{at + 300} mouse 301 {y + 1}', f'{at + 600} mouse 30 960', f'{at + 800} pad a 100']


RIGHTS = [f'{32500 + 400 * k} pad dpright 100' for k in range(10)]
STEPS = (TO_PRACTICE + point(21000, EDIT_BOTS) + point(23500, FIRST_ROW) + point(26000, FIRST_ROW)
         + ['28000 shot look', '28500 pad dpup 100', '29000 shot look_last', '29500 pad a 100',
            '31000 pad a 100', '32000 pad dpdown 100'] + RIGHTS
         + ['37000 shot look_jaws', '37500 pad a 100',
            '39500 pad a 100', '40500 pad dpright 100', '41000 pad b 100',
            '43000 pad dpright 100', '44500 shot editbot', '45500 quit'])
INI = ('[VR]\nFrameRate=60\nMpScenario=0\nPracticeCheats=512\nMpBotCount=4\nMpBotDifficulty=3\n'
       'Face0Name=Tester\nFace0Chr=9\nFace0Outfit=0\nFace0Head=0\n')
GRID = (110, 95, 530, 300)   # the portraits' rows, 640 x 360 window pixels (front.c frontFolderGridDraw)


def dark(path, box):
    im = Image.open(path).convert('L').crop(box)
    px = im.load()
    w, h = im.size
    return sum(px[x, y] < 70 for x in range(w) for y in range(h)) / float(w * h)


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    folder = Path(tempfile.mkdtemp(prefix='gevr-bot-look-'))
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    code, log = run(build, rom, folder, script(STEPS), {'goldeneye-vr.ini': INI})
    vr = (folder / 'vr_debug.txt').read_text(errors='replace') if (folder / 'vr_debug.txt').exists() else ''
    text = vr or log   # the folder's lines are in both: once each
    shots = {p.stem: p for p in (folder / 'shots').glob('*.bmp')}
    check('the copy ran to the end', code == 0 and len(shots) == 4, f'exit {code}, shots {sorted(shots)}; log in {folder}')
    pages = re.findall(r"bots: bot 1's look page, (\d+) looks", text)
    check('a. A on Look opens the page of every look (As All looks, 64 characters, the saved face)',
          pages[:1] == ['66'], f'{pages}')
    if 'look' in shots:
        check('a. its portraits are drawn', dark(shots['look'], GRID) > 0.05, f'{dark(shots["look"], GRID):.3f} dark')
    looks = re.findall(r'bots: bot 1 look ([^\r\n]+)', text)
    check('b. up and A: the saved face; then Jaws', looks[:2] == ['Tester', 'Jaws'], f'{looks}')
    check('c. backed out of, the page changes nothing; d. right on the row still steps it (Oddjob)',
          len(pages) == 3 and looks[2:] == ['Oddjob'], f'pages {pages}, looks {looks}')
    ini = (folder / 'goldeneye-vr.ini').read_text(errors='replace') if (folder / 'goldeneye-vr.ini').exists() else ''
    check('b, d. saved (Jaws 109, then the step: 110)', re.search(r'^MpBot1Look=110$', ini, re.M) is not None,
          ' '.join(re.findall(r'^MpBot1Look=\d+', ini, re.M)))
    print('PASS' if not failed else f'FAIL: {", ".join(failed)} (log in {folder})')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
