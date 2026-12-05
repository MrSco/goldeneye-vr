"""The FACE page's photos (docs/in-game-launcher.md step 6b, src/game/gevr_online.c),
played on the hidden PC build with a player's pad and pointer; the file picker is
answered by the script (pc_testinput.c "pick"):

  a. Front photo (none set: "Choose") opens the picker; the picture chosen opens
     the line-up page ("face: lining up the front photo"), the picture drawn in
     its box, its points asked for at once (GE32's); B stops that;
  b. R held zooms in and the stick moves it: the box shows another square;
  c. Done saves the photos in a new saved face, which the player wears (Face0Name,
     MpFace=0): photos/face0.png, 256 x 128, the left half the square the log
     names, cut from the picture as PIL cuts it, the right half clear; the head
     goes to Custom (MpHead=0), the photo being the Custom head's;
  d. the Head grid's Custom tile is the photo now, not GoldenEye's "?"; the
     figure's face is the photo (gevr_photohead.c: its red on the head);
  e. a picker closed with nothing chosen changes nothing;
  f. on the next start the photo is read back (Remove photos, on FACE's Face
     page, shows only with one set); a side photo kept, the figure turned shows it
     on the side of the head (its blue); Remove photos removes the file (the face
     stays, worn), and the head is the model's own again (no red, no blue).

Needs a PC build and the ROM, found as test_split_playtest.py finds them.
Nothing goes online (127.0.0.1, GEVR_TEST_LOOPBACK).
"""
import re
import sys
import tempfile
from pathlib import Path

from PIL import Image, ImageDraw

from test_boot_straight import run
from test_face_page import tile
from test_online_folder import TO_MULTIPLAYER, script
from test_split_playtest import find_build, find_rom

FACE = 606                                         # the first page's sixth row (thousandths)
HEAD, FRONT, SIDE, FACE_ROW = 448, 570, 631, 813   # FACE's rows: Head, Front photo, Side photo, Face (its last)
REMOVE = 509                                       # the Faces page's third row (New face, Name, Remove photos)
DONE, DONE_SIDE = 631, 692                         # the line-up's Done: its fifth row, the side's sixth (Mirror)
BOX = (264, 129, 394, 259)                         # the line-up's box, 640 x 360 window pixels
INI = '[VR]\nFrameRate=60\nMpChr=0\nMpOutfit=0\nMpHead=11\n'


def steps(picture):
    return TO_MULTIPLAYER + [
        f'18500 mouse 290 {FACE}', f'18800 mouse 291 {FACE + 1}', '19500 pad a 100',
        f'20500 pick {picture}', f'21000 mouse 300 {FRONT}', f'21300 mouse 301 {FRONT + 1}', '22000 pad a 100',
        '23500 shot lineup0', '24000 pad b 100',
        '24600 pad rightshoulder 1000', '25800 axis leftx 0.8 500', '26800 shot lineup1',
        f'27000 mouse 300 {DONE}', f'27300 mouse 301 {DONE + 1}', '28000 pad a 100', '29500 shot face',
        f'30000 mouse 300 {HEAD}', f'30300 mouse 301 {HEAD + 1}', '31000 pad a 100', '32500 shot heads',
        '33500 quit']


# the same copy again, its photo kept: a picker closed with nothing chosen, a side photo, the
# figure turned (dragged), then Remove photos and the figure turned back
def again(side):
    return TO_MULTIPLAYER + [
        f'18500 mouse 290 {FACE}', f'18800 mouse 291 {FACE + 1}', '19500 pad a 100',
        '20500 pick -', f'21000 mouse 300 {SIDE}', f'21300 mouse 301 {SIDE + 1}', '22000 pad a 100',
        f'23000 pick {side}', f'23500 mouse 300 {SIDE}', f'23800 mouse 301 {SIDE + 1}', '24500 pad a 100',
        '25300 pad b 100', f'26000 mouse 300 {DONE_SIDE}', f'26300 mouse 301 {DONE_SIDE + 1}', '27000 pad a 100',
        # a press on the figure dragged right 78 thousandths of the window: about 90 degrees, at any frame rate
        '28000 mouse 650 550', '28300 mouse 651 551', '28500 click 1300', '28800 mouse 690 551', '29100 mouse 729 551',
        '30300 shot side',
        f'30800 mouse 300 {FACE_ROW}', f'31100 mouse 301 {FACE_ROW + 1}', '31800 pad a 100',
        f'32600 mouse 300 {REMOVE}', f'32900 mouse 301 {REMOVE + 1}', '33600 pad a 100', '34400 pad b 100',
        '35200 mouse 729 550', '35500 mouse 730 551', '35700 click 1300', '36000 mouse 690 551', '36300 mouse 651 551',
        '37100 mouse 120 680', '37500 shot removed', '38000 quit']


HEAD_BOX = (375, 120, 450, 205)                    # the figure's head on FACE, 640 x 360 window pixels


def head_count(path, want):
    im = Image.open(path).convert('RGB').crop(HEAD_BOX)
    return sum(1 for px in im.get_flattened_data() if want(*px))


def red(r, g, b):
    # the photo's red, lit: green and blue under 60 (a skin's lips and chin, closer on the
    # bigger figure, reach 160, 80, 40)
    return r > 150 and g < 60 and b < 60


def blue(r, g, b):
    return b > 150 and r < 90 and g < 90


def picture(path):
    """600 x 400: red left, blue right, a white square and a black bar in the middle"""
    im = Image.new('RGB', (600, 400), (200, 30, 30))
    d = ImageDraw.Draw(im)
    d.rectangle((300, 0, 599, 399), fill=(30, 30, 200))
    d.rectangle((250, 150, 350, 250), fill=(255, 255, 255))
    d.rectangle((280, 190, 320, 210), fill=(0, 0, 0))
    im.save(path)
    return im


def side_picture(path):
    """400 x 400 blue, a yellow bar across"""
    im = Image.new('RGB', (400, 400), (30, 30, 200))
    ImageDraw.Draw(im).rectangle((0, 180, 399, 220), fill=(230, 220, 40))
    im.save(path)


def late_answer_guard():
    """A picker can answer late (the web reads the file after it is chosen; the PC's answers
    at once, so the play run below cannot show it): the seat is taken when the picker opens,
    and an answer after FACE was left (another seat, another page, the folder closed) is
    dropped before the line-up opens, else Keep would replace the other seat's photo."""
    src = (Path(__file__).resolve().parents[2] / 'src/game/gevr_online.c').read_text(errors='replace')
    poll = re.search(r'static void onlinePhotoPoll\(void\)\n\{(.*?)\n\}', src, re.S)
    body = poll.group(1) if poll else ''
    guard = re.search(r'if \(!s_open \|\| \(s_sheet != ONLINE_FACE && s_sheet != ONLINE_PHOTO\) \|\| '
                      r'\(onlineHasLocal\(\) \? s_faceSeat : 0\) != s_photoPickSeat\)\s*\{[^}]*return;', body)
    opened = re.search(r's_photoPickSeat = seat;\s*\n\s*if \(gevrPhotoPickOpen\(\)\)', src)
    closed = re.search(r'void gevrOnlineFolderClose\(void\)\n\{[^}]*s_photoPickSeat = -1;', src)
    back = re.search(r'static s32 onlineBack\(void\)\n\{.*?\n\}', src, re.S)
    back = back and 'if (s_sheet == ONLINE_FACE) s_photoPickSeat = -1;' in back.group(0)
    return bool(guard and body.find(guard.group(0)) < body.find('gevrPhotoLineupOpen(') and opened and closed and back)


def main():
    if not late_answer_guard():
        print('FAIL: a late picker answer is not tied to the seat that opened it (gevr_online.c onlinePhotoPoll)')
        return 1
    print('PASS a late picker answer goes to the seat that opened it, or nowhere', flush=True)
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    root = Path(tempfile.mkdtemp(prefix='gevr-face-photo-'))
    folder = root / 'copy'
    pic_path = root / 'me.png'
    pic = picture(pic_path)
    side_path = root / 'side.png'
    side_picture(side_path)
    code, log = run(build, rom, folder, script(steps(pic_path.as_posix())), {'goldeneye-vr.ini': INI})
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    gevr = (folder / 'gevr.log').read_text(errors='replace') if (folder / 'gevr.log').exists() else ''
    text = log + gevr
    shots = {p.stem: p for p in (folder / 'shots').glob('*.bmp')}
    check('the copy ran to the end', code == 0 and len(shots) == 4, f'exit {code}, shots {sorted(shots)}; log in {folder}')
    if len(shots) < 4:
        print(f'FAIL (log in {folder})')
        return 1

    check('a. the picture goes to the line-up, its points asked for at once (B stops that)',
          'face: lining up the front photo' in text and 'photo: lining up a 600x400 picture' in text
          and 'face: marking stopped' in text)
    boxes = [Image.open(shots[n]).convert('RGB').crop(BOX) for n in ('lineup0', 'lineup1')]
    reds = [sum(1 for r, g, b in im.get_flattened_data() if r > 150 and g < 90 and b < 90) for im in boxes]
    whites = [sum(1 for r, g, b in im.get_flattened_data() if r > 200 and g > 200 and b > 200) for im in boxes]
    check('a. the picture is drawn in its box (red, blue, the white square)', reds[0] > 500 and whites[0] > 200,
          f'red {reds[0]}, white {whites[0]}')
    moved = sum(abs(a - b) for p, q in zip(*(im.get_flattened_data() for im in boxes)) for a, b in zip(p, q)) / (
        boxes[0].size[0] * boxes[0].size[1] * 3)
    check('b. zoomed in and moved, the box shows another square', moved > 20 and whites[1] > whites[0], f'{moved:.1f} apart, white {whites}')

    kept = re.search(r'photo: kept the square at (\d+),(\d+), (\d+) across, turned 0, mirror off, of a 600x400 picture', text)
    check('b. the square kept is smaller and moved right in the box (its middle left of the picture\'s)',
          kept is not None and int(kept.group(3)) < 380 and int(kept.group(1)) < 300, kept.group(0) if kept else '')
    saved = folder / 'photos' / 'face0.png'
    check('c. the photos file is saved', saved.exists())
    if saved.exists() and kept:
        im = Image.open(saved).convert('RGBA')
        x, y, span = (int(kept.group(i)) for i in (1, 2, 3))
        want = pic.crop((x - span // 2, y - span // 2, x - span // 2 + span, y - span // 2 + span)).resize((128, 128),
                                                                                                         Image.BOX)
        left = im.crop((0, 0, 128, 128)).convert('RGB')
        diff = sum(abs(a - b) for p, q in zip(left.get_flattened_data(), want.get_flattened_data())
                   for a, b in zip(p, q)) / (128 * 128 * 3)
        alpha_right = max(px[3] for px in im.crop((128, 0, 256, 128)).get_flattened_data())
        check('c. 256 x 128, the left half the square kept', im.size == (256, 128) and diff < 12, f'{im.size}, {diff:.1f} apart')
        check('c. the right half (no side photo) is clear', alpha_right == 0)
    ini = (folder / 'goldeneye-vr.ini').read_text(errors='replace')
    check('c. in a new saved face the player wears', re.search(r'^Face0Name=.+$', ini, re.M) is not None
          and re.search(r'^MpFace=0$', ini, re.M) is not None and 'face: made face 0' in text,
          ' '.join(re.findall(r'^(?:Face0Name|MpFace)=.*$', ini, re.M)))
    check('c. the head goes to Custom', re.search(r'^MpHead=0$', ini, re.M) is not None,
          re.search(r'^MpHead=.*$', ini, re.M).group(0) if re.search(r'^MpHead=.*$', ini, re.M) else '')

    photo_tile, question = tile(shots['heads'], 0), tile(shots['heads'], 5)
    apart = sum(abs(a - b) for a, b in zip(photo_tile, question)) / max(1, len(photo_tile))
    check('d. the Head grid\'s Custom tile is the photo, not the "?"', apart > 20, f'{apart:.1f} from the "?"')
    reds = head_count(shots['face'], red)
    check('d. the figure\'s face is the photo (its red on the head)', reds > 150 and 'photohead: a head of' in text,
          f'{reds} red pixels')

    code, log = run(build, rom, folder, script(again(side_path.as_posix())), {'goldeneye-vr.ini': ini})
    gevr = (folder / 'gevr.log').read_text(errors='replace') if (folder / 'gevr.log').exists() else ''
    text = log + gevr
    shots = {p.stem: p for p in (folder / 'shots').glob('*.bmp')}
    lined = text.find('face: lining up the side photo')
    check('e. a picker closed with nothing chosen changes nothing', code == 0 and 0 <= text.find('face: no picture chosen') < lined)
    turned = [int(t) for t in re.findall(r'face: preview turned to (\d+) degrees', text)]
    blues = head_count(shots['side'], blue) if 'side' in shots else -1
    check('f. a side photo kept, the turned figure shows it on the side of the head (its blue)',
          "face: player 1's side photo kept" in text and turned and 60 <= turned[0] <= 120 and blues > 60,
          f'turned {turned}, {blues} blue pixels')
    # the face's name ("Agent 1234", text that starts like no number) is read back: the face is
    # still in use on the next start, so the side photo joins it, no second face made
    name0 = re.search(r'^Face0Name=(.*)$', ini, re.M)
    after = (folder / 'goldeneye-vr.ini').read_text(errors='replace')
    check('f. the face\'s name is read back on the next start (the side photo joins it)',
          name0 is not None and name0.group(1) != '' and f'Face0Name={name0.group(1)}' in after
          and 'face: made face' not in text, name0.group(0) if name0 else 'no Face0Name')
    # the row is there only with a photo set: the next start read the file back
    check('f. on the next start Remove photos is there, and removes the file (the face stays, worn)',
          "face: player 1's photos removed" in text and not saved.exists()
          and re.search(r'^MpFace=0$', (folder / 'goldeneye-vr.ini').read_text(errors='replace'), re.M) is not None)
    gone = (head_count(shots['removed'], red), head_count(shots['removed'], blue)) if 'removed' in shots else (-1, -1)
    check('f. with the photos removed the head is the model\'s own (no red, no blue)', 0 <= max(gone) < 15,
          f'red {gone[0]}, blue {gone[1]}')
    print('PASS' if not failed else f'FAIL: {", ".join(failed)} (log in {folder})')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
