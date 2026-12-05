"""The FACE page (docs/in-game-launcher.md step 6a, src/game/gevr_online.c), played on
the hidden PC build with a player's pad and pointer, as Bond (MpChr=0) with no look:

  a. the first page's Face row opens FACE, and its 3D preview loads Bond as
     himself (front.c frontLookPreviewDraw: "face: preview body B, head H") and
     draws: the box on the page's right has the figure's dark pixels, centred
     in it. The window is 16:9 and the front end pillarboxed: a viewport
     fast3d does not squeeze stood the figure 40 pixels right (2026-12-04).
     It stands as GE32's: head to hips, cut by the screen's foot (owner,
     2026-12-04: ours floated in a box above the info line), and settled it
     never bobs (the idle's every loop dropped it a hip's height for two
     frames: "face: preview root jumped"). Its rows have no numbers and it stands
     three quarters turned, arms at its sides (GE32's, owner 2026-12-04);
  b. Head opens the head grid, its first tile the Custom one, drawn with
     GoldenEye's "?" until a photo is set (owner, 2026-12-04), its cursor on the second tile (the pointer,
     left where the Head row was, points at it); two right, one down and A
     choose head 11: logged, and the preview reloads with it on Bond's body;
  c. Outfit opens the outfit grid; two right and A choose the third outfit
     (Natalya's, a body with its own head): logged, and the preview reloads with
     her body and no separate head; the figure stands unarmed, head to thigh;
  d. both choices saved (MpHead=11, MpOutfit=2);
  f. the figure stands still facing the player; R held turns it, and a press
     on it dragged sideways turns it on, choosing nothing (owner, 2026-12-04:
     no auto-turn, a turn by controls that work everywhere: L and R, a drag);
  g. nothing is covered (GE32 audit, 2026-12-05: the figure hid "Character: James
     Bon..."): the rows stop at 0xFC and the figure stands right of them, at 16:9
     and in a 4:3 window;
  e. the grid's labels (the cursor's name, "More 1/2") and the PREVIOUS tab,
     drawn after the portraits, and the FACE page's info line, drawn after the
     preview, are on clear paper: no dark boxes. A portrait or the preview that
     left its combiner set for the text gave each a dark background (2026-12-04).

Needs a PC build and the ROM, found as test_split_playtest.py finds them.
Nothing goes online (127.0.0.1, GEVR_TEST_LOOPBACK).
"""
import re
import sys
import tempfile
from pathlib import Path

from PIL import Image

from test_boot_straight import run
from test_online_folder import TO_MULTIPLAYER, script
from test_split_playtest import find_build, find_rom

FACE, HEAD, OUTFIT = 606, 448, 509   # the first page's sixth row; FACE's second and third (thousandths)
STEPS = TO_MULTIPLAYER + [
    f'18500 mouse 290 {FACE}', f'18800 mouse 291 {FACE + 1}', '19500 pad a 100', '20200 shot face0', '21000 shot face',
    f'21500 mouse 300 {HEAD}', f'21800 mouse 301 {HEAD + 1}', '22500 pad a 100', '24000 shot heads',
    '24500 pad dpright 100', '25000 pad dpright 100', '25500 pad dpdown 100', '26500 shot heads2',
    '27000 pad a 100', '28500 shot face2', f'29000 mouse 300 {OUTFIT}', f'29300 mouse 301 {OUTFIT + 1}',
    '30000 pad a 100', '31500 shot outfits', '32000 pad dpright 100', '32500 pad dpright 100', '33000 pad a 100',
    '34500 shot face3', '35000 pad rightshoulder 600', '36200 shot turned',
    # a press on the figure dragged right: 100 thousandths of the window
    '36500 mouse 650 550', '36800 mouse 651 551', '37000 click 1300', '37300 mouse 700 551', '37600 mouse 751 551',
    '38800 shot dragged', '39500 quit']
INI = '[VR]\nFrameRate=60\nMpChr=0\nMpOutfit=0\nMpHead=0\n'
# 640 x 360 window pixels: the preview's box, the grid's foot line and PREVIOUS tab, FACE's info line
PREVIEW = (357, 175, 484, 358)                     # gevr_online.c LOOK_BOX_*: 0xFE..0x172, the bottom 170 lines
FOOT = (357, 345, 484, 360)                        # its last lines: the screen's foot
ROWS_RIGHT = 80 + 0xFC * 480 / 440                 # FACE_ROWS_RIGHT: where the rows' values stop
LABEL, MORE, PREVIOUS_TAB = (140, 316, 290, 334), (410, 316, 485, 334), (505, 255, 522, 335)
INFO = (138, 306, 305, 336)                        # FACE's info line, on the left beside the figure
NUMBERS = (154, 130, 166, 255)                     # where a numbered page's rows have the gap after "1."


def dark(path, box):
    """the share of the box's pixels darker than the paper's text shadows"""
    im = Image.open(path).convert('L').crop(box)
    px = im.load()
    w, h = im.size
    return sum(px[x, y] < 70 for x in range(w) for y in range(h)) / float(w * h)


def at_four_three(line):
    """a script line for a 640 x 480 window, whose paper is 360 high from y 60"""
    p = line.split()
    if p[1] == 'mouse':
        p[3] = str(round((int(p[3]) * 360 / 1000 + 60) / 480 * 1000))
    return ' '.join(p)


def figure_left(path, top):
    """the figure's left edge, window pixels: its dark pixels under the rows and clear of the
    info line (window lines 302..318 and 338..358 of the paper, which starts at top: the
    last row, Face, ends at 300)"""
    im = Image.open(path).convert('L')
    px = im.load()
    ys = [top + y for y in list(range(302, 318)) + list(range(338, 358))]
    cols = [x for x in range(200, 500) if sum(px[x, y] < 70 for y in ys) > 1]
    return min(cols) if cols else None


def centre_x(path, box):
    """the dark pixels' mean x, window pixels (None when there are none)"""
    im = Image.open(path).convert('L')
    px = im.load()
    xs = [x for x in range(box[0], box[2]) for y in range(box[1], box[3]) if px[x, y] < 70]
    return sum(xs) / len(xs) if xs else None


def tile(path, i):
    """grid tile i's portrait on page one's first row, window pixels (tile 0 at x 143..178,
    tile 5 at 356..391, y 132..178), grey levels, 3 pixels in from its edges"""
    l = 143 + round(i * (356 - 143) / 5)
    return list(Image.open(path).convert('L').crop((l + 3, 135, l + 32, 175)).getdata())


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    folder = Path(tempfile.mkdtemp(prefix='gevr-face-')) / 'copy'
    code, log = run(build, rom, folder, script(STEPS), {'goldeneye-vr.ini': INI})
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    gevr = (folder / 'gevr.log').read_text(errors='replace') if (folder / 'gevr.log').exists() else ''
    previews = [(int(b), int(h)) for b, h in re.findall(r'face: preview body (\d+), head (-?\d+)', gevr)]
    shots = {p.stem: p for p in (folder / 'shots').glob('*.bmp')}
    check('the copy ran to the end', code == 0 and len(shots) == 9, f'exit {code}, shots {sorted(shots)}; log in {folder}')
    if len(previews) < 3 or len(shots) < 9:
        check('three previews', False, f'{previews}')
        print(f'FAIL (log in {folder})')
        return 1
    bond = previews[0]
    check('a. the preview loads Bond as himself', bond[1] >= 0, f'{previews}')
    check('a. it draws the figure', dark(shots['face'], PREVIEW) > 0.05, f'{dark(shots["face"], PREVIEW):.3f} dark')
    check('a. cut by the screen\'s foot, as GE32\'s', dark(shots['face'], FOOT) > 0.3, f'{dark(shots["face"], FOOT):.3f} dark')
    # GE32's FACE rows have no numbers (owner, 2026-12-04): the labels start where the numbers
    # stood, so the gap a numbered page has after them holds letters (numbered: 0.001)
    check('a. its rows have no numbers, as GE32\'s', dark(shots['face'], NUMBERS) > 0.02,
          f'{dark(shots["face"], NUMBERS):.3f} dark where the numbers end')
    check('a. settled, it never bobs', 'face: preview root jumped' not in gevr,
          [l for l in gevr.splitlines() if 'root jumped' in l][:2])
    # the box is the paper's 0xFE..0x172: x 420 in the window's 4:3 middle (480 of 640 wide)
    mid = 80 + (0xFE + 0x172) / 2 * 480 / 440
    xs = [centre_x(shots[n], (PREVIEW[0] - 15, PREVIEW[1], PREVIEW[2] + 15, PREVIEW[3])) for n in ('face', 'face2', 'face3')]
    check('a. the figure stands in the middle of its box', all(x is not None and abs(x - mid) < 15 for x in xs),
          f'{[round(x or 0) for x in xs]}, the box middle {mid:.0f}')
    heads = re.findall(r"face: player 1's head is (.+)", log)   # the choices' lines: vr_debug.txt
    check('b. a head chosen from the grid', len(heads) == 1 and heads[0] != 'Custom', f'{heads}')
    check('b. the preview wears it on Bond\'s body', previews[1][0] == bond[0] and previews[1][1] not in (bond[1], -1),
          f'{previews}')
    outfits = re.findall(r"face: player 1's outfit is (.+)", log)
    check('c. an outfit chosen from the grid', len(outfits) == 1 and outfits[0] != 'Custom', f'{outfits}')
    check('c. the preview changes the body, its own head', previews[2][0] != bond[0] and previews[2][1] == -1,
          f'{previews}')
    # the first tile is the Custom one: GoldenEye's "?" portrait (head 5's, one of the
    # unpictured characters'), both shown dim with the cursor elsewhere
    a, b = tile(shots['heads2'], 0), tile(shots['heads2'], 5)
    diff = sum(abs(x - y) for x, y in zip(a, b)) / max(1, len(a))
    other = sum(abs(x - y) for x, y in zip(a, tile(shots['heads2'], 1))) / max(1, len(a))
    check('b. the Custom tile is the "?" portrait, not a face', len(a) == len(b) and diff < 12 and other > 20,
          f'{diff:.1f} from the "?", {other:.1f} from the second tile, a face')
    # it stands still: two shots 0.8 s apart, no input between (the idle breathes, no more)
    still = [list(Image.open(shots[n]).convert('L').crop(PREVIEW).getdata()) for n in ('face0', 'face')]
    moved = sum(abs(x - y) for x, y in zip(*still)) / max(1, len(still[0]))
    check('f. the figure does not turn by itself', moved < 6, f'{moved:.1f} apart')
    turns = [int(t) for t in re.findall(r'face: preview turned to (\d+) degrees', gevr)]
    # how far depends on the frame rate (a busy computer's hidden copy runs slower): it turned
    check('f. R held turns it', len(turns) >= 1 and 10 < turns[0] < 200, f'{turns}')
    step = (turns[1] - turns[0]) % 360 if len(turns) >= 2 else None
    turned = [list(Image.open(shots[n]).convert('L').crop(PREVIEW).getdata()) for n in ('face3', 'turned', 'dragged')]
    seen = [sum(abs(x - y) for x, y in zip(turned[i], turned[i + 1])) / max(1, len(turned[0])) for i in (0, 1)]
    check('f. and the figure is drawn turned each time', min(seen) > 8, f'{[round(v, 1) for v in seen]} apart')
    check('f. a drag on it turns it on', step is not None and 60 < step < 180, f'{turns}')
    check('f. the press on it chose nothing', len(re.findall(r"face: player 1's", log)) == 2 and len(previews) == 3,
          f'{previews}')
    ini = (folder / 'goldeneye-vr.ini').read_text(errors='replace')
    saved = dict(re.findall(r'^(MpHead|MpOutfit)=(\d+)', ini, re.M))
    check('d. both saved', saved == {'MpHead': '11', 'MpOutfit': '2'}, f'{saved}')
    for name, shot, box in (('the grid\'s name', 'outfits', LABEL), ('"More 1/2"', 'outfits', MORE),
                            ('the PREVIOUS tab', 'outfits', PREVIOUS_TAB), ('FACE\'s info line', 'face3', INFO)):
        share = dark(shots[shot], box)
        check(f'e. {name} on clear paper', share < 0.15, f'{share:.3f} dark')
    left = figure_left(shots['face'], 0)
    check('g. the figure stands right of the rows (16:9)', left is not None and left >= ROWS_RIGHT,
          f'its left edge at {left}, the rows end at {ROWS_RIGHT:.0f}')
    # a 4:3 window: the paper 360 high from y 60, the same x (the pointer's rows moved with it)
    four = Path(tempfile.mkdtemp(prefix='gevr-face43-')) / 'copy'
    steps = [at_four_three(line) for line in TO_MULTIPLAYER + [f'18500 mouse 290 {FACE}', f'18800 mouse 291 {FACE + 1}',
                                                       '19500 pad a 100', '21000 shot face', '21500 quit']]
    code, log = run(build, rom, four, script(steps),
                    {'goldeneye-vr.ini': INI, 'goldeneye.ini': '[Video]\nDefaultWidth=640\nDefaultHeight=480\nDefaultFullscreen=0\n'})
    shot = four / 'shots' / 'face.bmp'
    left = figure_left(shot, 60) if shot.exists() else None
    check('g. the figure stands right of the rows (4:3)', left is not None and left >= ROWS_RIGHT,
          f'exit {code}, its left edge at {left}; log in {four}')
    print('PASS' if not failed else f'FAIL: {", ".join(failed)} (log in {folder})')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
