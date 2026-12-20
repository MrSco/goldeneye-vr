"""The pause watch's face against GLideN64's, played: Dam on a hidden, muted PC copy (issue #440).

The N64 draws the watch arm without depth, in list order: the dial goes over the raised bezel
ring and only a thin rim of the bezel shows round it. Depth-tested, the ring hid the dial, and
an HD pack's bezel picture (spokes, numerals) showed whole: doubled ticks, a sideways "30".
The fix draws such layers in their list's order again (gevr_model.h, painter's sections).

The references are GLideN64's own pictures of the same moment: mupen64plus 2.6.0 with
GLideN64 a04081a, the retail ROM, Dam, START, the watch as it comes up, cropped to the dial
round its green screen and scaled by that screen's width (160x160, grey;
data/watch_bezel_gliden64, one file each: the HD+AI pack, no pack). The rig that took them
is in the goldeneye-vr-tools repo (emu/gliden64-ref).

Two runs, each cropped the same way at the shot whose screen is nearest the reference's size,
the second time the watch comes up (the first waits for the pack's pictures, SCRIPT):

  a. the HD+AI pack (GEVR_HD_PACK): no doubled ticks (white in the band just outside the
     dial's long ticks, where the pack's spokes and numerals showed), and the face's radial
     brightness profile within a few hundredths of GLideN64's in every ring, both measured
     where our 16:9 view shows the face (zoomed in, the bezel runs under its bars: in_view)
  b. no pack: the same against GLideN64's no-pack picture

Needs a PC build (GEVR_PC_BUILD or tools/build_pc.py's), the ROM (GEVR_GE_ROM) and the HD+AI
pack (GEVR_HD_PACK, a GoldenEye-007-HD checkout); gevr_run_tests.py gives them all.
"""
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_boot_straight import logs, prepare  # noqa: E402
from test_death_texture_memory import link, unlink  # noqa: E402
from test_split_playtest import find_build, find_rom  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
REFS = Path(__file__).resolve().parent / 'data' / 'watch_bezel_gliden64'
SKIP, WARM, PAUSE = 12000, 16000, 24000   # the intro skipped; the watch up once; START for the shots
SHOTS = list(range(PAUSE + 1000, PAUSE + 2800, 50))
# START skips the intro once it reaches mode 3 (its last shot); a slow copy got there late and
# the press went to mode 2. The shots catch the watch as it comes up, so its pictures can't be
# waited for then: the pack decodes and uploads them a few a frame (gfx_pc.cpp
# gevr_texpack_frame), and with four copies on llvmpipe the face's 25 were still queued 1.5 s
# into the first rise. A first pause brings the watch all the way up (bondview2.c logs it open)
# and waits there until the pack has its pictures in (pc_testinput.c packready); START puts it
# away, and the second pause is the one shot.
SCRIPT = ''.join([f'{SKIP - 1} wait intro-mode: 0 -> 3\n', f'{SKIP} pad start 100\n',
                  f'{SKIP + 200} wait intro-mode: 0 -> 4\n',
                  f'{WARM} pad start 100\n', f'{WARM + 100} wait watch: open, game paused\n',
                  f'{WARM + 200} packready\n', f'{WARM + 1700} pad start 100\n',
                  f'{PAUSE} pad start 100\n'] +
                 [f'{t} shot s{t}\n' for t in SHOTS] + [f'{SHOTS[-1] + 800} quit\n'])
SCREEN = '[Video]\nDefaultWidth=1280\nDefaultHeight=960\nDefaultFullscreen=0\n'
SIZE = 160
RINGS = [(0.55 + 0.05 * i, 0.60 + 0.05 * i) for i in range(8)]   # radii, 1 = 1.05 screen widths
TICK_BAND = (0.70, 0.75)   # just outside the long ticks: black on the N64, the pack's spokes in v0.6.4
BRIGHT = 170
PROFILE_TOLERANCE = 0.03
BAND_TOLERANCE = 0.03
SIZE_TOLERANCE = 0.12   # of the frame's width
PAGE_ROWS = 0.04        # of the screen's height with green text: the menu page is up
VIEW_SHARE = 0.35       # of each ring inside the 16:9 view, at least (zoomed all the way: 0.44)
PAGE_SIZE = 0.25        # of the frame's width: smaller, the energy bar alone fills that many rows


def screen_box(im):
    """the dial's green screen: (x0, y0, x1, y1), or None"""
    import numpy as np
    a = np.asarray(im.convert('RGB')).astype(int)
    r, g, b = a[..., 0], a[..., 1], a[..., 2]
    m = (g > 25) & (g < 140) & (g > 1.6 * r + 8) & (g > 1.6 * b + 8)
    ys, xs = np.nonzero(m)
    if len(xs) < 500:
        return None
    x0, x1 = np.percentile(xs, [3, 97])
    y0, y1 = np.percentile(ys, [3, 97])
    return x0, y0, x1, y1


def shows_page(im):
    """the pause menu's page is up: rows of bright green text on the screen (the watch alone
    shows only its thin energy bar: 0.01 of the screen's height; the page about 0.10)"""
    import numpy as np
    x0, y0, x1, y1 = screen_box(im)
    a = np.asarray(im.convert('RGB')).astype(int)[int(y0):int(y1), int(x0):int(x1)]
    r, g, b = a[..., 0], a[..., 1], a[..., 2]
    text = (g > 150) & (g > 1.6 * r + 8) & (g > 1.6 * b + 8)
    return text.any(1).mean() > PAGE_ROWS


def dial(im):
    """the dial round its screen, scaled by the screen's width, grey, SIZE square"""
    from PIL import Image
    x0, y0, x1, y1 = screen_box(im)
    cx, cy, h = (x0 + x1) / 2, (y0 + y1) / 2, (x1 - x0) * 1.05
    return im.crop((int(cx - h), int(cy - h), int(cx + h), int(cy + h))).resize((SIZE, SIZE), Image.LANCZOS).convert('L')


def in_view(im):
    """dial()'s square, True where the game drew: not the bars of its 16:9 view in the 4:3
    window. Zoomed all the way in, the bezel runs under them top and bottom (rings from 0.6
    out), where GLideN64's 4:3 frame still has it: both are measured where ours shows."""
    import numpy as np
    from PIL import Image
    a = np.asarray(im.convert('L')).astype(int)
    drawn = (np.outer(a.max(1) > 8, a.max(0) > 8) * 255).astype(np.uint8)
    x0, y0, x1, y1 = screen_box(im)
    cx, cy, h = (x0 + x1) / 2, (y0 + y1) / 2, (x1 - x0) * 1.05
    box = (int(cx - h), int(cy - h), int(cx + h), int(cy + h))
    return np.asarray(Image.fromarray(drawn).crop(box).resize((SIZE, SIZE), Image.BILINEAR)) > 200


def ring(lo, hi):
    """dial()'s square, True between two radii"""
    import numpy as np
    yy, xx = np.mgrid[0:SIZE, 0:SIZE]
    r = np.hypot(xx - SIZE / 2 + 0.5, yy - SIZE / 2 + 0.5) / (SIZE / 2)
    return (r >= lo) & (r < hi)


def bright(grey, lo, hi, view=None):
    """the share of bright pixels between two radii (inside view, when given)"""
    import numpy as np
    a = np.asarray(grey).astype(float)
    m = ring(lo, hi) & (view if view is not None else True)
    return float((a[m] > BRIGHT).mean())


def play(build, rom, pack_dir, pack_id):
    """(the shots, by time; gevr.log)"""
    folder = Path(tempfile.mkdtemp(prefix='gevr-bezel-'))
    at = folder / 'texture-packs' / (pack_id or 'none')
    ini = '[VR]\nFrameRate=60\n' + (f'ActiveTexturePack={pack_id}\n' if pack_id else '')
    try:
        cmd, env, flags = prepare(build, rom, folder, SCRIPT, {'goldeneye.ini': SCREEN, 'goldeneye-vr.ini': ini})
        env['SDL_AUDIODRIVER'] = 'dummy'
        if pack_dir:
            link(pack_dir, at)
        with open(folder / 'out.txt', 'wb') as out:
            try:
                subprocess.run(cmd + ['--no-launcher', '--boot-stage', '33'], cwd=folder, env=env, stdout=out,
                               stderr=subprocess.STDOUT, creationflags=flags, timeout=180)
            except subprocess.TimeoutExpired:
                pass
        from PIL import Image
        shots = {t: Image.open(folder / 'shots' / f's{t}.bmp').convert('RGB') for t in SHOTS
                 if (folder / 'shots' / f's{t}.bmp').is_file()}
        log = (folder / 'gevr.log').read_text(errors='replace') if (folder / 'gevr.log').is_file() else logs(folder)
        return shots, log
    finally:
        if pack_dir:
            unlink(at)   # first: a delete must never reach the pack
        shutil.rmtree(folder, ignore_errors=True)


def main():
    from PIL import Image
    build, rom, hd = find_build(), find_rom(), os.environ.get('GEVR_HD_PACK')
    if not build or not rom or not hd or not (Path(hd) / 'GOLDENEYE').is_dir():
        print('FAIL: needs a PC build, the ROM and the HD+AI pack (GEVR_PC_BUILD, GEVR_GE_ROM, GEVR_HD_PACK)')
        return 1
    fails = []

    def check(name, ok, detail):
        print(f'{"PASS" if ok else "FAIL"} {name}: {detail}', flush=True)
        if not ok:
            fails.append(name)

    for key, pack_dir, pack_id in (('a', hd, 'ge007-hd-ai'), ('b', None, None)):
        ref_file = REFS / ('hdai.png' if pack_dir else 'nopack.png')
        ref = Image.open(ref_file)
        width = float(ref.text['lcd_width'])
        shots, log = play(build, rom, pack_dir, pack_id)
        late = [line for line in log.splitlines() if 'input script:' in line and 'timed out' in line]
        check(f'{key}. the script waited for the game (play, the watch, the pack\'s pictures)', not late,
              late[0] if late else 'every wait met')
        if pack_dir:
            check(f'{key}. the watch arm has its painter\'s section',
                  "model Csuit_lf_handZ: painter's section in list" in log,
                  next((l for l in log.splitlines() if "Csuit_lf_handZ: painter's" in l), 'no section line'))
        sized = {t: screen_box(im) for t, im in shots.items()}
        sized = {t: (b[2] - b[0]) / shots[t].width for t, b in sized.items() if b is not None}
        check(f'{key}. shots of the watch coming up', len(shots) == len(SHOTS) and sized,
              f'{len(shots)} of {len(SHOTS)} shots, {len(sized)} show the screen')
        if not sized:
            continue
        # the watch grows as it comes up, then the pause zooms in further and puts its menu
        # page over the screen: the biggest shot of the watch before the page shows. The crop
        # is scaled by the screen, so a size apart from the reference's matters little; the
        # size check only makes sure it is the watch up close.
        order = sorted(sized)
        page = next((i for i, t in enumerate(order) if sized[t] >= PAGE_SIZE and shows_page(shots[t])),
                    len(order))
        rising = order[:page]
        best = max(rising, key=lambda t: sized[t]) if rising else order[0]
        check(f'{key}. a shot of the watch up close, before the menu page', bool(rising) and
              abs(sized[best] - width) <= SIZE_TOLERANCE,
              f'shot at {best} ms: screen {sized[best]:.3f} of the width, GLideN64 {width:.3f} '
              f'(sizes {" ".join("%.2f" % sized[t] for t in order)})')
        ours, view = dial(shots[best]), in_view(shots[best])
        shown = min(float((ring(*rr) & view).sum() / ring(*rr).sum()) for rr in RINGS + [TICK_BAND])
        check(f'{key}. the face in view', shown >= VIEW_SHARE,
              f'{shown:.2f} of the outermost ring inside the 16:9 view, at least {VIEW_SHARE}')
        if os.environ.get('GEVR_BEZEL_SHOTS'):   # to look at
            Path(os.environ['GEVR_BEZEL_SHOTS']).mkdir(parents=True, exist_ok=True)
            ours.save(Path(os.environ['GEVR_BEZEL_SHOTS']) / f'{key}.png')
            shots[best].save(Path(os.environ['GEVR_BEZEL_SHOTS']) / f'{key}_full.png')
        got, want = bright(ours, *TICK_BAND, view), bright(ref, *TICK_BAND, view)
        check(f'{key}. no doubled ticks', got <= want + BAND_TOLERANCE,
              f'{got:.3f} of the band outside the long ticks is white, GLideN64 {want:.3f} '
              f'(v0.6.4 with the pack: 0.07)')
        worst = max(RINGS, key=lambda rr: abs(bright(ours, *rr, view) - bright(ref, *rr, view)))
        diffs = ['%.2f/%.2f' % (bright(ours, *rr, view), bright(ref, *rr, view)) for rr in RINGS]
        check(f'{key}. the face as GLideN64 draws it, ring by ring (where our view shows it)',
              abs(bright(ours, *worst, view) - bright(ref, *worst, view)) <= PROFILE_TOLERANCE,
              f'bright share ours/GLideN64 from radius {RINGS[0][0]:.2f} out: {" ".join(diffs)}')
    print('watch bezel play: %s' % ('FAIL' if fails else 'ok'))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
