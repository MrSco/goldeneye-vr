"""FACE's Character row opens a page of every character's portrait, as Head and Outfit
do (owner, 2026-12-10: "the character select list should go to a screen like head and
outfit does so you can see all and pick not cycle through list"; src/game/gevr_online.c
ONLINE_CHARS), played on the hidden PC build with a player's pad and pointer, as Bond:

  a. A on Character opens the page: all of netCharacterName's characters, the cursor
     on the one chosen (Bond, the first), portraits drawn on its first page;
  b. right, down and A choose the tenth (one right, a row of eight down: Jaws): logged,
     saved (MpChr=9), and the page is FACE again with Jaws's body in the preview;
  c. left and right on the row still step it, as before (test_mpfolder_restored 3).

Needs a PC build and the ROM, found as test_split_playtest.py finds them.
Nothing goes online (127.0.0.1, GEVR_TEST_LOOPBACK).
"""
import re
import sys
import tempfile
from pathlib import Path

from PIL import Image

from test_boot_straight import run
from test_online_folder import LIFT, TO_FACE, script
from test_split_playtest import find_build, find_rom

CHARACTER = 747 - LIFT   # FACE's seventh row (window thousandths; no photos, no Remove row; nine rows: lifted)
STEPS = TO_FACE + [
    # the pointer puts the band on Character, then leaves (over the portraits it would move their cursor)
    f'21000 mouse 300 {CHARACTER}', f'21300 mouse 301 {CHARACTER + 1}', '21600 mouse 30 960', '22000 pad a 100',
    '23500 shot chars', '24200 pad dpright 100', '24700 pad dpdown 100', '25300 shot chars2', '25800 pad a 100',
    '27500 shot face', f'28000 mouse 300 {CHARACTER}', f'28300 mouse 301 {CHARACTER + 1}', '29000 pad dpright 100',
    '30000 quit']
INI = '[VR]\nFrameRate=60\nMpChr=0\nMpOutfit=0\nMpHead=0\n'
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
    folder = Path(tempfile.mkdtemp(prefix='gevr-face-chars-'))
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    code, log = run(build, rom, folder, script(STEPS), {'goldeneye-vr.ini': INI})
    vr = (folder / 'vr_debug.txt').read_text(errors='replace') if (folder / 'vr_debug.txt').exists() else ''
    text = log + vr
    shots = {p.stem: p for p in (folder / 'shots').glob('*.bmp')}
    check('the copy ran to the end', code == 0 and len(shots) == 3, f'exit {code}, shots {sorted(shots)}; log in {folder}')
    page = re.search(r'face: character page, (\d+) characters', text)
    check('a. A on Character opens the page of every character', page is not None and int(page.group(1)) >= 60,
          page.group(0) if page else 'not opened')
    if 'chars' in shots:
        check('a. its portraits are drawn', dark(shots['chars'], GRID) > 0.05, f'{dark(shots["chars"], GRID):.3f} dark')
    chosen = re.findall(r"face: player 1's character is ([^\r\n]+)", text)
    check('b. right, down and A choose Jaws', chosen[:1] == ['Jaws'], f'{chosen}')
    ini = (folder / 'goldeneye-vr.ini').read_text(errors='replace') if (folder / 'goldeneye-vr.ini').exists() else ''
    # saved each time: Jaws (9), then the row's step right (10)
    check('b. saved', re.search(r'^MpChr=10$', ini, re.M) is not None,
          ' '.join(re.findall(r'^MpChr=\d+', ini, re.M)))
    bodies = re.findall(r'face: preview body (\d+), head (-?\d+)', text)
    check("b. back on FACE, the preview is Jaws's", len(bodies) >= 2 and bodies[-1][0] != bodies[0][0] and bodies[-1][1] == '-1',
          f'{bodies}')
    check('c. right on the row still steps it', len(chosen) >= 2 and chosen[1] != 'Jaws', f'{chosen}')
    print('PASS' if not failed else f'FAIL: {", ".join(failed)} (log in {folder})')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
