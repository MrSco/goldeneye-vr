"""A player's photos on a Bean head (the XBLA art; docs/in-game-launcher.md step 6b,
gevr_photohead.c gevrPhotoHeadOverlay), played on the hidden PC build:

  a photos file set (a red front, a blue side) and the Custom head, the FACE
  page's figure is Bean's (its head a skinned Bean head), and
  a. its face is the front photo (the red on the head), the overlay logged;
  b. turned a quarter (a drag), the side of its head is the side photo (blue);
  c. with Bean's models and no photos, the head is the model's own (no red, no
     blue): the photos are drawn over it, never in place of it.

Bean's files are GEVR_BEAN_FILES (tools/gevr_run_tests.py finds the main
checkout's build/xbla-files), linked into each copy's texture pack folder.
Needs a PC build and the ROM, found as test_split_playtest.py finds them.
Nothing goes online (127.0.0.1, GEVR_TEST_LOOPBACK).
"""
import re
import sys
import tempfile
import threading
from pathlib import Path

from PIL import Image, ImageDraw

from gevr_testcc import link_dir, unlink_dir
from test_boot_straight import run
from test_face_photo import HEAD_BOX, blue, head_count, red
from test_oddjob_hats_play import bean_files
from test_online_folder import TO_FACE, bean_steps, script
from test_split_playtest import find_build, find_rom

# Bean's folder on the 16:9 shape is stretched across the screen as the release draws it
# (front.c gevrBeanFolderStretched), the figure with it: 4/3 wider about the middle
STRETCHED_BOX = (320 + (HEAD_BOX[0] - 320) * 4 // 3, HEAD_BOX[1], 320 + (HEAD_BOX[2] - 320) * 4 // 3, HEAD_BOX[3])
INI = '[VR]\nFrameRate=60\nMpChr=0\nMpOutfit=0\nMpHead=0\n'

STEPS = bean_steps(TO_FACE) + [
    '21500 shot front',
    # a press on the figure dragged right 78 thousandths of the window: about 90 degrees (test_face_photo),
    # then the pointer off it (on the stretched folder the drag ends on the head, its red cross in the shot)
    '22000 mouse 650 550', '22300 mouse 651 551', '22500 click 1300', '22800 mouse 690 551', '23100 mouse 729 551',
    '23900 mouse 120 680', '24300 shot side', '24800 quit']


def photos(path):
    """the photos file: a red front with a white square, a blue side with a yellow bar"""
    im = Image.new('RGBA', (256, 128), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.rectangle((0, 0, 127, 127), fill=(210, 30, 30, 255))
    d.rectangle((44, 40, 84, 80), fill=(255, 255, 255, 255))
    d.rectangle((128, 0, 255, 127), fill=(30, 30, 210, 255))
    d.rectangle((128, 56, 255, 72), fill=(230, 220, 40, 255))
    path.parent.mkdir(parents=True, exist_ok=True)
    im.save(path)


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    xbla = bean_files()
    if not xbla:
        print("FAIL: needs Bean's files (GEVR_BEAN_FILES, or the main checkout's build/xbla-files)")
        return 1
    root = Path(tempfile.mkdtemp(prefix='gevr-face-photo-bean-'))
    cases = ('photo', 'plain')
    results, links = {}, []

    def play(name):
        results[name] = run(build, rom, root / name, script(STEPS), {'goldeneye-vr.ini': INI})

    try:
        for name in cases:
            folder = root / name
            if name == 'photo':
                photos(folder / 'photos' / 'player1.png')
            link = folder / 'texture-packs' / 'ge007-bean' / 'files'
            link.parent.mkdir(parents=True)
            link_dir(xbla, link)
            links.append(link)
        threads = [threading.Thread(target=play, args=(name,)) for name in cases]
        for t in threads:
            t.start()
        for t in threads:
            t.join()
    finally:
        for link in links:   # the junction only, never the player's files behind it
            unlink_dir(link)

    failed = []

    def check(label, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + label + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(label)

    shots = {}
    for name in cases:
        code, log = results[name]
        gevr = root / name / 'gevr.log'
        text = log + (gevr.read_text(errors='replace') if gevr.exists() else '')
        shots[name] = {p.stem: p for p in (root / name / 'shots').glob('*.bmp')}
        # the idle's loop blended the root's height in from the floor, the figure a hip's
        # height down for two frames each second: a shot that caught one saw no head
        check(f'{name}: settled, the figure never bobs', 'face: preview root jumped' not in text,
              [l for l in text.splitlines() if 'root jumped' in l][:2])
        check(f'{name}: the copy ran to the end', code == 0 and len(shots[name]) == 2,
              f'exit {code}, shots {sorted(shots[name])}; log in {root / name}')
        check(f"{name}: Bean's models are on", re.search(r'gevr bean: CheadbrosnanZ -> new/char/', text) is not None)
        worn = re.search(r"photohead: a Bean head wears seat 0's photos, (\d+) of (\d+) triangles", text)
        if name == 'photo':
            check('a. the overlay is built on the Bean head', worn is not None and int(worn.group(1)) > 0,
                  worn.group(0) if worn else 'not logged')
        else:
            check('c. no photos, no overlay', worn is None)
    if len(shots['photo']) < 2 or len(shots['plain']) < 2:
        print(f'FAIL (logs in {root})')
        return 1

    front = head_count(shots['photo']['front'], red, STRETCHED_BOX)
    check("a. the Bean figure's face is the front photo (its red on the head)", front > 150, f'{front} red pixels')
    side = head_count(shots['photo']['side'], blue, STRETCHED_BOX)
    check('b. turned, the side of its head is the side photo (its blue)', side > 60, f'{side} blue pixels')
    plain = [head_count(shots['plain'][n], f, STRETCHED_BOX) for n in ('front', 'side') for f in (red, blue)]
    check("c. without photos the Bean head is the model's own (no red, no blue)", max(plain) < 15, str(plain))
    print('PASS' if not failed else f'FAIL: {", ".join(failed)} (logs in {root})')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
