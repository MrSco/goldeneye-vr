"""The photo line-up as GE32's (docs/in-game-launcher.md step 6b, owner 2026-12-05;
src/game/gevr_online.c ONLINE_PHOTO, front.c frontPhotoLineupDraw, port/src/gevr_photo.c),
played on the hidden PC build with a player's pad and pointer; the file picker is
answered by the script (pc_testinput.c "pick"):

  1. a front photo: the picture chosen asks for its points at once ("Click the eye on
     the left", ...); four clicks on the box place them and the fit follows (its turn and
     size from the points: the picture's points are the targets turned 10 degrees, 300
     pixels to the cut, so Size 133, Turn 10); Done keeps the cut with each point's
     dot where the head wants it (gevrPhotoMarkTarget). Meanwhile the figure beside the
     box is held still a little off the front (logged at 20 degrees; two shots a second
     apart alike) and wears the photo as it is lined up (its red on the head);
  2. the next start, Front photo says "Line up" and opens it again with the same picture
     and fit (logged: 600x400, Size 133, Turn 10); two clicks on Size's ">" and three on
     Turn's "<" change it (Size 144, Turn 4), and Done keeps a cut where the points sit
     where that fit puts them;
  3. a side photo looking right: a pad's stick moves the cross and A places the ear
     there (the cross moved right of the middle); B stops; Mark points starts again and
     three clicks place the ear, the nose tip and the chin: the fit mirrors it (logged
     "mirror on"); the figure is held in profile (90 degrees, facing left). Mirror turned off and
     Done keep a cut mirrored back: the ear's dot where the target's mirror is;
  4. Side photo, Line up, Photo: Choose: another picture (green), its points asked for
     at once; B stops; Done keeps the green one.

Needs a PC build and the ROM, found as test_split_playtest.py finds them.
Nothing goes online (127.0.0.1, GEVR_TEST_LOOPBACK). GEVR_KEEP_SHOTS=DIR copies each
run's shots there to look at.
"""
import math
import os
import re
import shutil
import sys
import tempfile
from pathlib import Path

from PIL import Image, ImageDraw

from test_boot_straight import run
from test_online_folder import TO_MULTIPLAYER, script
from test_split_playtest import find_build, find_rom

FACE = 606                                         # the first page's sixth row (thousandths)
FRONT, SIDE = 570, 631                             # FACE's Front photo and Side photo rows
# the line-up's rows: Mark points, Size, Turn, (the side's Mirror,) Photo, Done
MARK, SIZE, TURN, MIRROR = 388, 448, 509, 570
CHOOSE, DONE = 570, 631
CHOOSE_SIDE, DONE_SIDE = 631, 692
ARROW_LEFT, ARROW_RIGHT = 318, 372                 # a "< 88 >" value's halves (window thousandths across)
# the photo's box: folder pixels 0xA8..0x120 x 0x76..0xEE (gevr_online.c PHOTO_BOX_*), in the
# 640 x 360 window's 4:3 middle (480 wide from 80; 1.0909 window pixels a folder pixel)
BOX_L, BOX_T, BOX_W = 80 + 168 * 480 / 440, 118 * 360 / 330, 120 * 480 / 440
VIEW = (399, 121, 492, 268)                        # the held figure's box, window pixels (PHOTO_VIEW_*)
INI = '[VR]\nFrameRate=60\nMpChr=0\nMpOutfit=0\nMpHead=11\n'

FRONT_TARGETS = [(0.36, 0.40), (0.64, 0.40), (0.5, 0.58), (0.5, 0.71)]   # gevr_photo.c s_markFront
SIDE_TARGETS = [(0.42, 0.58), (0.03, 0.68), (0.15, 0.97)]                # s_markSide
FRONT_DOTS = [(0, 210, 0), (0, 0, 230), (240, 230, 0), (230, 0, 230)]
SIDE_DOTS = [(0, 210, 0), (240, 230, 0), (230, 0, 230)]


def place(c, span, turn, mirror, t):
    """where a fit (gevr_photo.c GevrPhotoFit) puts the cut's point t on the picture"""
    a = math.radians(turn)
    lx, ly = (t[0] - 0.5) * span * (-1 if mirror else 1), (t[1] - 0.5) * span
    return c[0] + math.cos(a) * lx - math.sin(a) * ly, c[1] + math.sin(a) * lx + math.cos(a) * ly


def unplace(c, span, turn, mirror, p):
    """the cut's point (0..1) a picture's point is at, under a fit"""
    a = math.radians(turn)
    dx, dy = p[0] - c[0], p[1] - c[1]
    lx, ly = math.cos(a) * dx + math.sin(a) * dy, -math.sin(a) * dx + math.cos(a) * dy
    return 0.5 + lx / span * (-1 if mirror else 1), 0.5 + ly / span


def picture(path, size, back, centre, span, turn, mirror, targets, dots):
    """a picture with a dot at each point a fit would take to its target"""
    im = Image.new('RGB', size, back)
    d = ImageDraw.Draw(im)
    points = [place(centre, span, turn, mirror, t) for t in targets]
    for (x, y), colour in zip(points, dots):
        d.ellipse((x - 7, y - 7, x + 7, y + 7), fill=colour)
    im.save(path)
    return points


def box_mouse(size, p):
    """the window thousandths of a picture's point in the box as Mark points shows it: the
    whole picture, its long side across (gevrPhotoFitWhole)"""
    span = max(size)
    cu, cv = (p[0] - size[0] / 2) / span + 0.5, (p[1] - size[1] / 2) / span + 0.5
    return round((BOX_L + cu * BOX_W) / 640 * 1000), round((BOX_T + cv * BOX_W) / 360 * 1000)


def click(at, x, y):
    return [f'{at} mouse {x} {y}', f'{at + 300} mouse {x + 1} {y + 1}', f'{at + 700} pad a 100']


def row(at, y):
    return click(at, 300, y)


def to_face():
    return TO_MULTIPLAYER + [f'18500 mouse 290 {FACE}', f'18800 mouse 291 {FACE + 1}', '19500 pad a 100']


def centroid(im, colour, tol=60):
    """the middle of a dot's pixels in an RGB image, or None"""
    xs, ys = [], []
    w, h = im.size
    px = im.load()
    for y in range(h):
        for x in range(w):
            r, g, b = px[x, y][:3]
            if abs(r - colour[0]) + abs(g - colour[1]) + abs(b - colour[2]) < tol:
                xs.append(x)
                ys.append(y)
    return (sum(xs) / len(xs), sum(ys) / len(ys)) if len(xs) >= 6 else None


def near(got, want, within=5.0):
    return got is not None and math.hypot(got[0] - want[0], got[1] - want[1]) <= within


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    root = Path(tempfile.mkdtemp(prefix='gevr-face-lineup-'))
    folder = root / 'copy'
    keep = os.environ.get('GEVR_KEEP_SHOTS')
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    def play(name, lines, ini):
        code, log = run(build, rom, folder, script(lines), {'goldeneye-vr.ini': ini})
        gevr = (folder / 'gevr.log').read_text(errors='replace') if (folder / 'gevr.log').exists() else ''
        shots = {p.stem: p for p in (folder / 'shots').glob('*.bmp')}
        if keep:
            out = Path(keep) / name
            out.mkdir(parents=True, exist_ok=True)
            for p in shots.values():
                shutil.copy(p, out / p.name)
        check(f'{name}: the copy ran to the end', code == 0, f'exit {code}; log in {folder}')
        return log + gevr, shots, (folder / 'goldeneye-vr.ini').read_text(errors='replace')

    # 1. a front photo, its points marked
    front_size, front_centre = (600, 400), (300, 190)
    front_path = root / 'front.png'
    points = picture(front_path, front_size, (200, 30, 30), front_centre, 300, 10, False, FRONT_TARGETS, FRONT_DOTS)
    lines = to_face() + [f'20500 pick {front_path.as_posix()}'] + row(21000, FRONT) + ['23000 shot marking']
    at = 23500
    for p in points:
        lines += click(at, *box_mouse(front_size, p))
        at += 1300
    lines += [f'{at + 500} shot held0', f'{at + 1500} shot held1'] + row(at + 2000, DONE) + [f'{at + 4000} quit']
    text, shots, ini = play('front', lines, INI)
    asked = re.findall(r'photo: marked (.+?) at', text)[:4]   # the game's log is read twice (its file and its output)
    check('1. a new picture asks for its points at once, in GE32\'s order',
          asked == ['the eye on the left', 'the eye on the right', 'the nose', 'the mouth']
          and 'face: marking the front photo' not in text, f'{asked}')
    fitted = re.search(r'photo: fitted the front photo to its points: centre ([\d.-]+),([\d.-]+), size (\d+), '
                       r'turn (-?\d+), mirror off', text)
    size, turn = (int(fitted.group(3)), int(fitted.group(4))) if fitted else (0, 0)
    check('1. the points fit it: Size 133, Turn 10 from where they are', fitted is not None and abs(size - 133) <= 3
          and abs(turn - 10) <= 2, fitted.group(0) if fitted else 'no fit logged')
    kept1 = re.search(r'photo: kept the square at (-?\d+),(-?\d+), (\d+) across, turned (-?\d+), mirror off', text)
    saved = folder / 'photos' / 'player1.png'
    first = Image.open(saved).convert('RGB').crop((0, 0, 128, 128)) if saved.exists() else None
    found = [centroid(first, c) if first else None for c in FRONT_DOTS]
    want = [(t[0] * 128, t[1] * 128) for t in FRONT_TARGETS]
    check('1. Done keeps a cut with each point where the head wants it',
          all(near(g, w) for g, w in zip(found, want)), f'dots {found}, targets {want}')
    check('1. kept beside it: the picture and the fit', (folder / 'photos' / 'player1-front.jpg').exists()
          and (folder / 'photos' / 'player1-front.txt').exists())
    held = re.findall(r'face: preview held at (-?\d+) degrees', text)
    check('1. the figure is held a little off the front', held[:1] == ['20'], f'{held}')
    if 'held0' in shots and 'held1' in shots:
        a, b = (Image.open(shots[n]).convert('RGB').crop(VIEW) for n in ('held0', 'held1'))
        apart = sum(abs(x - y) for p, q in zip(a.get_flattened_data(), b.get_flattened_data()) for x, y in zip(p, q)) / (
            a.size[0] * a.size[1] * 3)
        reds = sum(1 for r, g, b_ in a.get_flattened_data() if r > 150 and g < 60 and b_ < 60)
        check('1. it stands still (two shots a second apart alike)', apart < 1.5, f'{apart:.2f} apart')
        check('1. it wears the photo as it is lined up (its red on the head)', reds > 60, f'{reds} red pixels')
    else:
        check('1. the held shots', False, f'{sorted(shots)}')

    # 2. Line up again: the same picture and fit; Size and Turn change the cut
    lines = to_face() + row(20500, FRONT) + ['22500 shot again']
    at = 23000
    for x in (ARROW_RIGHT, ARROW_RIGHT):
        lines += click(at, x, SIZE)
        at += 1000
    for x in (ARROW_LEFT, ARROW_LEFT, ARROW_LEFT):
        lines += click(at, x, TURN)
        at += 1000
    lines += [f'{at} shot stepped'] + row(at + 500, DONE) + [f'{at + 2500} quit']
    text, shots, ini = play('again', lines, ini)
    again = re.search(r"photo: lining up player 1's front photo again: its 600x400 picture, size (\d+), turn (-?\d+), "
                      r"mirror off", text)
    check('2. Line up opens it with its picture and fit', again is not None and (int(again.group(1)), int(again.group(2)))
          == (size, turn) and "face: lining up the front photo again" in text, again.group(0) if again else 'not reopened')
    kept = re.search(r'photo: kept the square at (-?\d+),(-?\d+), (\d+) across, turned (-?\d+), mirror off', text)
    span1, turn1 = (int(kept1.group(3)), int(kept1.group(4))) if kept1 else (0, 0)
    check('2. two steps of Size up and three of Turn down', kept is not None and int(kept.group(4)) == turn1 - 6
          and abs(int(kept.group(3)) - span1 / 1.04 ** 2) <= 2, f'{kept.group(0) if kept else "not kept"}; '
          f'first {span1} across, turned {turn1}')
    second = Image.open(saved).convert('RGB').crop((0, 0, 128, 128)) if saved.exists() else None
    if kept and second and first:
        c, span, t = (int(kept.group(1)), int(kept.group(2))), int(kept.group(3)), int(kept.group(4))
        want = [tuple(v * 128 for v in unplace(c, span, t, False, p)) for p in points]
        found = [centroid(second, col) for col in FRONT_DOTS]
        check('2. the cut is the new fit\'s: each point where that fit puts it',
              all(near(g, w, 6) for g, w in zip(found, want)), f'dots {found}, want {want}')
        before = [centroid(first, col) for col in FRONT_DOTS]
        moved = sum(math.hypot(a[0] - b[0], a[1] - b[1]) for a, b in zip(before, found) if a and b)
        check('2. and not the first cut (its points moved)', moved > 6, f'{moved:.1f} pixels in all')

    # 3. a side photo looking right: a pad's mark, then the points, the mirror
    side_size, side_centre = (500, 500), (250, 240)
    side_path = root / 'side.png'
    points = picture(side_path, side_size, (30, 30, 200), side_centre, 350, -6, True, SIDE_TARGETS, SIDE_DOTS)
    lines = to_face() + [f'20500 pick {side_path.as_posix()}'] + row(21000, SIDE) + [
        # the stick moves the cross (the pointer left alone), A places it
        '23500 axis leftx 0.6 400', '24500 pad a 100', '25200 shot padmark', '25500 pad b 100'] + row(26000, MARK)
    at = 27500
    for p in points:
        lines += click(at, *box_mouse(side_size, p))
        at += 1300
    lines += [f'{at} shot sidefit'] + row(at + 500, MIRROR) + row(at + 2000, DONE_SIDE) + [f'{at + 4000} quit']
    text, shots, ini = play('side', lines, ini)
    padmark = re.search(r'photo: marked the ear at ([\d.]+),([\d.]+)', text)
    check('3. the stick moved the cross and A placed the ear there', padmark is not None
          and float(padmark.group(1)) > 0.52 and 'face: marking stopped' in text, padmark.group(0) if padmark else '')
    fitted = re.search(r'photo: fitted the side photo to its points: .*mirror on', text)
    check('3. the points fit it, mirrored (it looks right)', fitted is not None, fitted.group(0) if fitted else '')
    held = re.findall(r'face: preview held at (-?\d+) degrees', text)
    check('3. the figure is held in profile', '90' in held, f'{held}')
    kept = re.search(r'photo: kept the square at .*turned (-?\d+), mirror off', text)
    check('3. Mirror turned off', 'face: the side photo\'s mirror off' in text and kept is not None, kept.group(0) if kept else '')
    side_cut = Image.open(saved).convert('RGB').crop((128, 0, 256, 128)) if saved.exists() else None
    ear = centroid(side_cut, SIDE_DOTS[0]) if side_cut else None
    check('3. the cut mirrored back: the ear\'s dot where the target\'s mirror is',
          near(ear, ((1 - SIDE_TARGETS[0][0]) * 128, SIDE_TARGETS[0][1] * 128), 6), f'ear at {ear}')

    # 4. Photo: Choose on the line-up: another picture
    green_path = root / 'green.png'
    Image.new('RGB', (300, 300), (30, 200, 30)).save(green_path)
    lines = to_face() + row(20500, SIDE) + [f'22000 pick {green_path.as_posix()}'] + row(22500, CHOOSE_SIDE) + [
        '24500 shot chosen', '25000 pad b 100'] + row(25500, DONE_SIDE) + ['27500 quit']
    text, shots, ini = play('choose', lines, ini)
    check('4. Photo: Choose opens another picture and asks for its points',
          'photo: lining up a 300x300 picture' in text and 'face: marking stopped' in text)
    side_cut = Image.open(saved).convert('RGB').crop((128, 0, 256, 128)) if saved.exists() else None
    greens = sum(1 for r, g, b in side_cut.get_flattened_data() if g > 150 and r < 80 and b < 80) if side_cut else 0
    check('4. Done keeps the new one', greens > 128 * 128 * 0.9, f'{greens} green pixels')
    front_left = Image.open(saved).convert('RGB').crop((0, 0, 128, 128)) if saved.exists() else None
    check('4. the front photo untouched', front_left is not None and second is not None
          and list(front_left.get_flattened_data()) == list(second.get_flattened_data()))
    print('PASS' if not failed else f'FAIL: {", ".join(failed)} (log in {folder})')
    if not failed:
        shutil.rmtree(root, ignore_errors=True)
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
