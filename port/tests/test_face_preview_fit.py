"""The FACE page's 3D preview fits every character and draws on a depth of its own
(front.c frontLookPreviewDraw), played on the hidden PC build with the N64 art:

  owner, 2026-12-10: "the models for jaws head is cut of and other's heads have back
  culling or depth issue and shows like see through or something"

  a. each figure is framed on its own height: the top of its bounding boxes goes where
     Bond's stands, a little under the box's top ("its top at T, the camera at C" logged,
     C = T - 42). The camera used to be at one height for all, and Jaws (a head taller)
     stood with his head above the box;
  b. each head is whole and near the box's top: Jaws's hair and Oddjob's hat are just
     under it (Jaws's whole head was above it, the first dark lines his shoulders);
  c. Natalya's back hair stays behind her face. Drawn with no depth, a strand of it lay
     dark across her cheek (the owner's picture): dark pixels with skin on both sides.

Four copies at once (Jaws, Natalya, Oddjob, Baron Samedi). Needs a PC build and the
ROM, found as test_split_playtest.py finds them. Nothing goes online (127.0.0.1).
"""
import re
import sys
import tempfile
import threading
from pathlib import Path

from PIL import Image

from test_boot_straight import run
from test_face_page import PREVIEW
from test_online_folder import TO_FACE, script
from test_split_playtest import find_build, find_rom

CASES = {'jaws': 9, 'natalya': 1, 'oddjob': 10, 'samedi': 11}   # MpChr: netCharacterName's order
STEPS = TO_FACE + ['21000 shot face', '21500 quit']
ROOM = 42   # front.c: LOOK_PREVIEW_TOP_Y - LOOK_PREVIEW_ROOM - LOOK_PREVIEW_EYE_Y


def figure_top(path):
    """the first line of the preview's box with dark figure pixels (hair, a hat, a suit)"""
    im = Image.open(path).convert('L')
    for y in range(PREVIEW[1], PREVIEW[3]):
        if sum(1 for x in range(PREVIEW[0], PREVIEW[2]) if im.getpixel((x, y)) < 70) >= 3:
            return y
    return None


def strand(path):
    """dark pixels with skin within five pixels on both sides: hair drawn over a face"""
    im = Image.open(path).convert('RGB')
    n = 0
    for y in range(PREVIEW[1], PREVIEW[3]):
        row = [im.getpixel((x, y)) for x in range(PREVIEW[0], PREVIEW[2])]
        skin = [r > 150 and r - g >= 20 and r - b >= 50 for r, g, b in row]
        for i, p in enumerate(row):
            if max(p) < 0x60 and any(skin[max(0, i - 5):i]) and any(skin[i + 1:i + 6]):
                n += 1
    return n


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    root = Path(tempfile.mkdtemp(prefix='gevr-face-fit-'))
    results = {}

    def play(name):
        ini = f'[VR]\nFrameRate=60\nMpChr={CASES[name]}\nMpOutfit=0\nMpHead=0\n'
        results[name] = run(build, rom, root / name, script(STEPS), {'goldeneye-vr.ini': ini})

    threads = [threading.Thread(target=play, args=(name,)) for name in CASES]
    for t in threads:
        t.start()
    for t in threads:
        t.join()

    failed = []

    def check(label, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + label + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(label)

    shots = {}
    for name in CASES:
        code, log = results[name]
        gevr = root / name / 'gevr.log'
        text = log + (gevr.read_text(errors='replace') if gevr.exists() else '')
        shot = root / name / 'shots' / 'face.bmp'
        check(f'{name}: the copy ran to the end', code == 0 and shot.exists(), f'exit {code}; log in {root / name}')
        if shot.exists():
            shots[name] = shot
        framed = re.search(r'face: preview head at (-?\d+), its top at (-?\d+), the camera at (-?\d+)', text)
        check(f'a. {name} is framed on his or her own top', framed is not None and
              int(framed.group(3)) == int(framed.group(2)) - ROOM, framed.group(0) if framed else 'not logged')
    if len(shots) < len(CASES):
        print(f'FAIL (logs in {root})')
        return 1
    tops = {name: figure_top(shots[name]) for name in ('jaws', 'natalya', 'oddjob')}
    # under the top, but near it: a head above the box (Jaws's was) leaves the shoulders first
    check("b. each head is whole, just under the box's top (Jaws's hair, Oddjob's hat)",
          all(t is not None and PREVIEW[1] + 2 <= t <= PREVIEW[1] + 16 for t in tops.values()),
          f'first dark lines {tops}, box top {PREVIEW[1]}')
    hair = strand(shots['natalya'])
    check("c. Natalya's back hair stays behind her face", hair < 50, f'{hair} dark pixels between skin')
    if failed:
        print(f'FAIL: {", ".join(failed)} (logs in {root})')
        return 1
    print('PASS')
    return 0


if __name__ == '__main__':
    sys.exit(main())
