"""The saved faces (owner, 2026-12-05: up to ten; port/src/gevr_photo.c, src/game/gevr_online.c
ONLINE_FACES), played on the hidden PC build with a player's pad and pointer. The copy
starts with an older build's photos (photos/player1.png, its front red):

  a. they become a saved face the player wears, named as the player (Face0Name=Bond,
     MpFace=0, photos/face0.png, player1.png gone): FACE's figure wears the red;
  b. FACE's last row, Face: Bond, opens the Faces page; New face makes another (Face 2,
     no photos), worn at once: back on FACE the head has no red;
  c. right on Face steps the faces (None among them): twice from Face 2 wears Bond again,
     its photos on the head;
  d. Name types a new name for the face worn;
  e. a face chosen from the list is worn (its look too); Delete face asks once more,
     then deletes it: its place free again, the seat wearing none;
  f. the settings keep it all (Face<N>Name, MpFace).

Needs a PC build and the ROM, found as test_split_playtest.py finds them.
Nothing goes online (127.0.0.1, GEVR_TEST_LOOPBACK).
"""
import re
import sys
import tempfile
from pathlib import Path

from PIL import Image

from test_boot_straight import run
from test_face_photo import head_count, red
from test_online_folder import TO_MULTIPLAYER, script
from test_split_playtest import find_build, find_rom

FACE = 606                     # the first page's sixth row (thousandths)
FACE_ROW = 813                 # FACE's last row, Face (Player, Head, Outfit, the photos, Others', Character)
# the Faces page's rows: New face, Name, (Remove photos), Delete face, No face, then each face
NEW, NAME = 388, 448
INI = '[VR]\nFrameRate=60\nPlayerName=Bond\nMpChr=0\nMpOutfit=0\nMpHead=0\n'


def row(at, y):
    return [f'{at} mouse 300 {y}', f'{at + 300} mouse 301 {y + 1}', f'{at + 900} pad a 100']


def old_photos(path):
    """an older build's seat file: 256 x 128, the front red, the side clear"""
    path.parent.mkdir(parents=True, exist_ok=True)
    im = Image.new('RGBA', (256, 128), (0, 0, 0, 0))
    im.paste((210, 20, 20, 255), (0, 0, 128, 128))
    im.save(path)


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    folder = Path(tempfile.mkdtemp(prefix='gevr-face-library-')) / 'copy'
    old_photos(folder / 'photos' / 'player1.png')
    lines = (TO_MULTIPLAYER + [f'18500 mouse 290 {FACE}', f'18800 mouse 291 {FACE + 1}', '19500 pad a 100',
                               '21000 shot old']
             + row(21500, FACE_ROW) + ['23000 shot faces']
             + row(23500, NEW) + ['25500 shot new']
             + [f'26000 mouse 300 {FACE_ROW}', f'26300 mouse 301 {FACE_ROW + 1}', '27000 pad dpright 100',
                '28000 pad dpright 100', '29500 shot back']
             + row(30000, FACE_ROW) + row(31500, NAME) + ['32800 text Q', '33500 key Return 100']
             # Bond wears photos: New 388, Name 448, Remove 509, Delete 570, No face 631, Bond 692, Face 2 752
             + row(34500, 752)
             # Face 2 has none: New 388, Name 448, Delete 509
             + row(36000, FACE_ROW) + ['37200 shot faces2'] + row(37500, 509) + ['38800 shot armed', '39000 pad a 100',
                                                                                    '40000 shot deleted', '40500 quit'])
    code, log = run(build, rom, folder, script(lines), {'goldeneye-vr.ini': INI})
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    gevr = (folder / 'gevr.log').read_text(errors='replace') if (folder / 'gevr.log').exists() else ''
    text = log + gevr
    shots = {p.stem: p for p in (folder / 'shots').glob('*.bmp')}
    check('the copy ran to the end', code == 0 and len(shots) == 7, f'exit {code}, shots {sorted(shots)}; log in {folder}')
    if len(shots) < 7:
        print(f'FAIL (log in {folder})')
        return 1
    photos = folder / 'photos'
    check('a. the older build\'s photos are a saved face the player wears',
          'photo: player 1\'s photos are face 0, "Bond", now' in text and (photos / 'face0.png').exists()
          and not (photos / 'player1.png').exists())
    reds = [head_count(shots[n], red) for n in ('old', 'new', 'back')]
    check('a. FACE\'s figure wears them', reds[0] > 150, f'{reds[0]} red pixels')
    check('b. New face: another, worn at once, no photos', 'face: made face 1, "Face 2", for player 1' in text
          and 'face: player 1 made a new face, "Face 2"' in text and reds[1] < 15, f'{reds[1]} red pixels')
    worn = re.findall(r'face: player 1 wears (.+)', text)
    check('c. right on Face steps them, None among them: Bond again', worn[:2] == ['no face', 'Bond'] and reds[2] > 150,
          f'{worn}, {reds[2]} red pixels')
    check('d. Name renames the face worn', 'face: face 0 is "BondQ"' in text)
    check('e. a face chosen from the list is worn', 'face: player 1 wears face 1, "Face 2"' in text)
    asked, gone = text.find('face: delete face 1? A again'), text.find('face: face 1, "Face 2", deleted')
    check('e. Delete face asks once more, then deletes it', 0 <= asked < gone, f'asked at {asked}, deleted at {gone}')
    ini = (folder / 'goldeneye-vr.ini').read_text(errors='replace')
    keys = dict(re.findall(r'^(Face[01]Name|MpFace)=(.*)$', ini, re.M))
    check('f. the settings keep it: Bond renamed, Face 2\'s place free, none worn',
          keys == {'Face0Name': 'BondQ', 'Face1Name': '', 'MpFace': '-1'}, f'{keys}')
    check('f. the deleted face\'s photos gone, Bond\'s kept', (photos / 'face0.png').exists() and not (photos / 'face1.png').exists())
    print('PASS' if not failed else f'FAIL: {", ".join(failed)} (log in {folder})')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
