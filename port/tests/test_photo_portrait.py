"""A player's front photo is their portrait on the game's Select Character screen
(docs/in-game-launcher.md step 6b; front.c frontRenderCharacterPortrait), played on
the hidden PC build: the host, as Bond with the Custom head and a front photo
kept (photos/player1.png, red with a white square), hosts with bots and opens
Select Character from the lobby window's Player tab:

  a. the strip opens at the host's character, its tile the photo (the red), not
     Bond's own portrait;
  b. moved one along, the centre tile is the next character's own portrait (no
     red), and the photo has gone left with Bond's tile;
  c. stepped down to a bot's strip (the host chooses its character, #397), no
     tile is the photo: it is the host's, not the bot's.

Needs a PC build and the ROM, found as test_split_playtest.py finds them.
Nothing goes online (127.0.0.1, GEVR_TEST_LOOPBACK).
"""
# gevr_run_tests: hosts on the game's port
import sys
import tempfile
from pathlib import Path

from PIL import Image, ImageDraw

from test_boot_straight import run
from test_bot_character_play import PLAYER_TAB, SELECT_CHARACTER
from test_online_folder import HOST, script
from test_split_playtest import find_build, find_rom

INI = '[VR]\nFrameRate=60\nMpBotMode=1\nMpChr=0\nMpOutfit=0\nMpHead=0\n'
STEPS = ['30500 shot own', '31000 pad dpright 100', '32500 shot moved', '33000 pad dpdown 100', '34500 shot bot',
         '35000 quit']
# 640 x 360 window pixels: the strip's centre tile, and the one left of it
CENTRE = (290, 150, 350, 230)
CENTRE_TILE = (237, 77, 403, 283)                  # the whole centre tile, inside its white frame
LEFT = (125, 80, 190, 200)                         # faded towards the strip's edge


def photos(path):
    """the seat's photos file: the front (left half) red with a white square, no side photo"""
    im = Image.new('RGBA', (256, 128), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.rectangle((0, 0, 127, 127), fill=(200, 30, 30, 255))
    d.rectangle((44, 44, 84, 84), fill=(255, 255, 255, 255))
    path.parent.mkdir(parents=True, exist_ok=True)
    im.save(path)


def reds(path, box, faded=False):
    im = Image.open(path).convert('RGB').crop(box)
    if faded:   # blended into the paper: red well over green and blue
        return sum(1 for r, g, b in im.get_flattened_data() if r > g + 50 and r > b + 50)
    return sum(1 for r, g, b in im.get_flattened_data() if r > 150 and g < 90 and b < 90)


def white_middle(path):
    """the white square's middle in the centre tile, 0..1 across and down (the photo's 3:4 middle: 0.5, 0.5)"""
    im = Image.open(path).convert('RGB').crop(CENTRE_TILE)
    w = im.size[0]
    pts = [(i % w, i // w) for i, (r, g, b) in enumerate(im.get_flattened_data()) if r > 220 and g > 220 and b > 220]
    if not pts:
        return None
    return (round(sum(x for x, _ in pts) / len(pts) / w, 2), round(sum(y for _, y in pts) / len(pts) / im.size[1], 2))


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    folder = Path(tempfile.mkdtemp(prefix='gevr-photo-portrait-')) / 'host'
    photos(folder / 'photos' / 'player1.png')
    code, log = run(build, rom, folder, script(HOST[:-1] + PLAYER_TAB + SELECT_CHARACTER + STEPS),
                    files={'goldeneye-vr.ini': INI})
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    shots = {p.stem: p for p in (folder / 'shots').glob('*.bmp')}
    check('hosting with bots, the copy ran to the end', 'online: host' in log and code == 0 and len(shots) == 3,
          'the port was taken: another copy hosting' if 'Failed to create ENet host' in log
          else f'exit {code}, shots {sorted(shots)}; log in {folder}')
    if len(shots) < 3:
        print(f'FAIL (log in {folder})')
        return 1
    own, moved, bot = (reds(shots[n], CENTRE) for n in ('own', 'moved', 'bot'))
    check('a. the host\'s tile is their photo', own > 400, f'{own} red pixels in the centre tile')
    mid = white_middle(shots['own'])
    check('a. the photo\'s middle is the tile\'s (its white square in the middle, not doubled)',
          mid is not None and abs(mid[0] - 0.5) < 0.08 and abs(mid[1] - 0.5) < 0.08, f'{mid}')
    left = reds(shots['moved'], LEFT, faded=True)
    check('b. one along: the centre tile is the next one\'s own, the photo gone left with Bond\'s',
          moved < 40 and left > 100, f'centre {moved}, left {left} red pixels')
    whole = reds(shots['bot'], (0, 0, 640, 360))
    check('c. a bot\'s strip shows no photo', whole < 40, f'{whole} red pixels')
    print('PASS' if not failed else f'FAIL: {", ".join(failed)} (log in {folder})')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
