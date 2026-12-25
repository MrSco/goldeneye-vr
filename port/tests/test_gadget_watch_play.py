# gevr_run_tests: timeout 2400
"""The gadget watches against GLideN64's, played: Dam on hidden, muted PC copies (issue #440).

Seven first-person models carry painter's sections (gevr_model.h): the Watch Laser and the
detonator (GwatchlaserZ, GtriggerZ: dial, bezel ring, ticks in one list, drawn in hand) and the
five watch gadgets no mission hands out (GwatchidentifierZ, GwatchcommunicatorZ,
GwatchgeigercounterZ, GwatchmagnetrepelZ, GwatchmagnetattractZ: they draw nothing in hand, on
the N64 too, and show only as the held item on the pause watch's screen). Before the fix the
depth test let the dial cut a notch into the in-hand watch's bezel and hid its red marker.

Each gadget is held from the start of Dam, in place of the PP7: for the emulator a copy of the
retail ROM whose Dam setup starts Bond with it (goldeneye-vr-tools emu/gliden64-ref/
patch_intro.py; the recompressed setup must fit its slot, which only 7-Zip's deflate manages),
here GEVR_TEST_START_ITEM, which gevr_setup.c puts in the same word as it reads the setup. The
game's own intro code hands it out either way, so both renderers draw the same lists.

THE REFERENCES ARE GLIDEN64 WITH ITS LOD EMULATION OFF (EnableLOD=False): mupen64plus 2.6.0,
GLideN64 a04081a, 2560x1920. GLideN64 as it runs blends a mipmapped texture toward its next
mip level when the model is small on screen, and a pack replaces only the first level, so its
in-hand watch shows no pack art at all; this renderer does not emulate mip levels (a separate
decision), and with LOD off the two draw the same picture. LOD off isolates draw order, which is
what these sections are about. data/gadget_watch_gliden64_lodoff, one file each:
  inhand_<gadget>_<pack>.png  the dial and bezel, centred on the dial, 1.45 dial radii each way
  pause_<gadget>_<pack>.png   the held item on the pause watch's screen, scaled by the screen
for the HD+AI pack (hdai) and no pack.

Checks, per gadget and pack:
  in hand (Laser, detonator): the dial is found in the shots; with the HD+AI pack the bezel's
    red marker shows as in GLideN64 (v0.6.4: none, the dial covered it); with no pack the
    bezel band is no brighter or darker than GLideN64's (no pack art, no lost ring)
  pause page (all seven): the item's picture, cell by cell, within a few hundredths of
    GLideN64's bright share

Needs a PC build (GEVR_PC_BUILD or tools/build_pc.py's), the ROM (GEVR_GE_ROM) and the HD+AI
pack (GEVR_HD_PACK); gevr_run_tests.py gives them all.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE))
from test_boot_straight import logs, prepare  # noqa: E402
from test_death_texture_memory import link, unlink  # noqa: E402
from test_split_playtest import find_build, find_rom  # noqa: E402

REFS = HERE / 'data' / 'gadget_watch_gliden64_lodoff'
GADGETS = ['WATCHLASER', 'TRIGGER', 'WATCHIDENTIFIER', 'WATCHCOMMUNICATOR', 'WATCHGEIGERCOUNTER',
           'WATCHMAGNETREPEL', 'WATCHMAGNETATTRACT']
IN_HAND = ('WATCHLASER', 'TRIGGER')
SCREEN = '[Video]\nDefaultWidth=2560\nDefaultHeight=1920\nDefaultFullscreen=0\n'
SKIP, PAUSE = 12000, 24000          # the intro skipped; START late enough for a cold pack index
HAND_SHOTS = list(range(15000, 19001, 200))
PAUSE_SHOTS = list(range(PAUSE + 300, PAUSE + 4000, 150))
HAND_SIZE, HAND_SCALE = 224, 1.45   # in-hand crop: pixels, dial radii each way
PAUSE_SIZE = 160                    # pause crop: pixels
RED_SHARE = 0.5                     # of GLideN64's red marker, at least
RING_TOLERANCE = 0.045              # bezel band bright share, no pack (the sway moves it about 0.02 each way)
CELL_TOLERANCE = 0.05               # pause item: mean difference of the cells' bright share
GRID = 6


# ---- the gadget Bond starts with ----

def item_ids():
    """ITEM_IDS by name (ITEM_UNARMED = 0)"""
    text = (ROOT / 'src/bondconstants.h').read_text(encoding='utf-8')
    body = text[text.index('typedef enum ITEM_IDS'):]
    body = body[body.index('{') + 1:body.index('}')]
    names = [re.sub(r'//.*', '', x).strip() for x in body.split(',')]
    names = [n for n in names if n and not n.startswith('ITEM_NOTHING')]
    return {n: i for i, n in enumerate(names)}


# ---- pictures ----

def dial(im):
    """the in-hand watch's black dial: (cx, cy, r) in pixels, or None. The largest compact
    near-black blob in the lower part of the view, ringed by the bright steel case."""
    import numpy as np
    a = np.asarray(im.convert('RGB')).astype(int)
    h, w = a.shape[:2]
    step = max(1, w // 640)
    full = a.max(2) < 11
    # the game's 16:9 view in the 4:3 window: the dial and its case are looked for there only.
    # The watch sways down to within 2 px (of 640) of the bottom bar: its black counted as case
    # (a busy run's 0 of 21 dials found), and touching the bar the dial would be part of its blob
    rows, cols = a.max(2).max(1) > 8, a.max(2).max(0) > 8
    view = np.outer(rows, cols)
    hh, ww = h // step, w // step
    m = full[:hh * step, :ww * step].reshape(hh, step, ww, step).mean((1, 3)) > 0.5
    vrows = rows[:hh * step].reshape(hh, step).all(1)
    m &= np.outer(vrows, cols[:ww * step].reshape(ww, step).all(1))
    bottom = int(np.nonzero(vrows)[0].max()) if vrows.any() else hh - 1   # a dial cut there is no dial
    m[:hh // 2] = False
    m[:, int(ww * 0.8):] = False
    seen = np.zeros_like(m)
    best = None
    for y0, x0 in zip(*np.nonzero(m)):
        if seen[y0, x0]:
            continue
        stack, pts = [(y0, x0)], []
        seen[y0, x0] = True
        while stack:
            y, x = stack.pop()
            pts.append((y, x))
            for yy, xx in ((y + 1, x), (y - 1, x), (y, x + 1), (y, x - 1)):
                if 0 <= yy < hh and 0 <= xx < ww and m[yy, xx] and not seen[yy, xx]:
                    seen[yy, xx] = True
                    stack.append((yy, xx))
        if len(pts) < 40:
            continue
        p = np.array(pts)
        bh, bw = int(np.ptp(p[:, 0])) + 1, int(np.ptp(p[:, 1])) + 1
        # how much of its box the blob spans row by row (a disc: 0.79): the pack's ticks and
        # numerals are holes in the black, which took the dark pixels' own share to 0.52
        span = sum(int(np.ptp(p[p[:, 0] == y, 1])) + 1 for y in np.unique(p[:, 0])) / (bh * bw)
        # cut by the view's bottom: a dial may graze it (the HD pack's black bezel joins the dial's
        # black, and the swaying hand took that blob to the last row: 18 of 21 shots missed, a
        # cut 2-5 of 38 wide), but one cut deeper is no dial (a chord a quarter of it wide)
        edge = p[p[:, 0] >= bottom]
        cut = len(edge) and int(np.ptp(edge[:, 1])) + 1 > 0.25 * bw
        if not (0.6 < bh / bw < 1.7 and span > 0.5 and not cut):
            continue
        cx, cy, r = (p[:, 1].mean() + 0.5) * step, (p[:, 0].mean() + 0.5) * step, (bh + bw) / 4 * step
        yy, xx = np.mgrid[0:h, 0:w]
        d = np.hypot(xx - cx, yy - cy)
        # the steel case: its brightest quarter. The thumb and the sleeve cover the lower case as
        # the hand sways, which took the ring's mean to 68 (the threshold was 70); round the dial
        # the quarter is 88-104, round the ground's shadows 62 at most (84 shots, 4 busy copies)
        if np.percentile(a.max(2)[(d > r * 1.12) & (d < r * 1.32) & view], 75) > 75 and (best is None or len(p) > best[0]):
            best = (len(p), cx, cy, r)
    return best[1:] if best else None


def hand_crop(im, found):
    from PIL import Image
    cx, cy, r = found
    h = r * HAND_SCALE
    return im.crop((int(cx - h), int(cy - h), int(cx + h), int(cy + h))).resize((HAND_SIZE, HAND_SIZE), Image.LANCZOS)


def hand_measure(crop):
    """(the red marker's pixels per dial area, x1000; the bezel band's bright share)"""
    import numpy as np
    a = np.asarray(crop.convert('RGB')).astype(int)
    n = a.shape[0]
    yy, xx = np.mgrid[0:n, 0:n]
    rr = np.hypot(xx - n / 2 + 0.5, yy - n / 2 + 0.5) / (n / 2 / HAND_SCALE)
    red = ((a[..., 0] > 140) & (a[..., 1] < 90) & (a[..., 2] < 90) & (rr < 1.35)).sum()
    red = float(red / (np.pi * (n / 2 / HAND_SCALE) ** 2) * 1000)
    band = (rr > 1.0) & (rr < 1.3)
    return red, float((a.mean(2)[band] > 170).mean())


def screen_box(a):
    r, g, b = a[..., 0], a[..., 1], a[..., 2]
    m = (g > 25) & (g < 140) & (g > 1.6 * r + 8) & (g > 1.6 * b + 8)
    import numpy as np
    ys, xs = np.nonzero(m)
    if len(xs) < 2000:
        return None
    x0, x1 = np.percentile(xs, [3, 97])
    y0, y1 = np.percentile(ys, [3, 97])
    return x0, y0, x1, y1


def pause_crop(im):
    """the held item in the middle of the pause watch's screen, scaled by the screen; None
    before the page is up"""
    import numpy as np
    from PIL import Image
    box = screen_box(np.asarray(im.convert('RGB')).astype(int))
    if box is None or box[2] - box[0] < 0.3 * im.width:
        return None
    x0, y0, x1, y1 = box
    w = x1 - x0
    cx, cy, h = (x0 + x1) / 2, y0 + (y1 - y0) * 0.47, w * 0.17
    return im.crop((int(cx - h), int(cy - h), int(cx + h), int(cy + h))).resize((PAUSE_SIZE, PAUSE_SIZE), Image.LANCZOS)


def cells(crop):
    """the bright share of each cell of a GRID x GRID split of the crop"""
    import numpy as np
    g = np.asarray(crop.convert('L')).astype(float) > 150
    n = g.shape[0] // GRID
    return np.array([[g[i * n:(i + 1) * n, j * n:(j + 1) * n].mean() for j in range(GRID)] for i in range(GRID)])


def has_item(crop):
    import numpy as np
    return float((np.asarray(crop.convert('L')) > 120).mean()) > 0.03


# ---- a run ----

def frames(at, n):
    """script lines that let n frames pass, however slow: pc_testinput.c runs commands of
    different times in different frames (a mouse let go again is nothing)"""
    return [f'{at + i} release\n' for i in range(n)]


def play(build, rom, gadget, item, pack_dir, pack_id):
    """{shot time: image} of one hidden copy holding gadget"""
    from PIL import Image
    folder = Path(tempfile.mkdtemp(prefix=f'gevr-gadget-{gadget.lower()}-'))
    at = folder / 'texture-packs' / (pack_id or 'none')
    hand = HAND_SHOTS if gadget in IN_HAND else []
    # START skips the intro once it reaches mode 3 (its last shot): a copy slowed by a cold pack
    # (Linux reading the HD pack off /mnt/c) got there after SKIP and the press went to mode 2.
    # The hand shots wait for play (mode 4) and then for the pack's pictures of what it draws
    # (pc_testinput.c packready): uploads are paced, and four copies on llvmpipe (each image
    # 10-50 ms of CPU) still had the watch's queued five seconds into play, so every shot showed
    # the cartridge's dial and no bezel art (0.00 red per mille, read as a lost ring)
    # A frame past 117 ms is one tick (gevr_engine_shim.c), so a CPU drawing five games at once
    # took over 90 s, a wait's limit, for the first shot's 480 ticks: START ends that shot, a few
    # frames in, and the last one. And at 2 frames a second the first hand shots, 2 s into play,
    # showed the level fading in and the hand still rising (a dark bezel, 0.006; 0.034-0.042 once
    # it is up): they wait for frames of play.
    script = ''.join(['1000 wait intro-mode: 0 -> 1\n'] + frames(1010, 10) + ['1100 pad start 100\n'] +
                     [f'{SKIP - 1} wait intro-mode: 0 -> 3\n', f'{SKIP} pad start 100\n',
                      f'{SKIP + 200} wait intro-mode: 0 -> 4\n', f'{SKIP + 1000} packready\n'] +
                     frames(SKIP + 1100, 120) +
                     [f'{t} shot s{t}\n' for t in hand] +
                     # the pause shots likewise wait for the watch to be all the way up (bondview2.c
                     # logs it) and its pictures in: fixed times after START caught none of the page
                     # with the machine loaded (Linux full suite 2026-12-20: 0 shots in three runs)
                     [f'{PAUSE} pad start 100\n', f'{PAUSE + 100} wait watch: open, game paused\n',
                      f'{PAUSE + 200} packready\n'] + [f'{t} shot s{t}\n' for t in PAUSE_SHOTS] +
                     [f'{PAUSE_SHOTS[-1] + 800} quit\n'])
    ini = '[VR]\nFrameRate=60\n' + (f'ActiveTexturePack={pack_id}\n' if pack_id else '')
    try:
        cmd, env, flags = prepare(build, rom, folder, script, {'goldeneye.ini': SCREEN, 'goldeneye-vr.ini': ini},
                                  {'GEVR_TEST_START_ITEM': str(item)})
        env['SDL_AUDIODRIVER'] = 'dummy'
        if pack_dir:
            link(pack_dir, at)
        quit_ok = False
        with open(folder / 'out.txt', 'wb') as out:
            try:
                subprocess.run(cmd + ['--no-launcher', '--boot-stage', '33'], cwd=folder, env=env, stdout=out,
                               stderr=subprocess.STDOUT, creationflags=flags, timeout=600)
                quit_ok = True
            except subprocess.TimeoutExpired:
                pass   # still running at the timeout: hung on its quit (checked below)
        shots = {}
        for t in hand + PAUSE_SHOTS:
            p = folder / 'shots' / f's{t}.bmp'
            if p.is_file():
                shots[t] = Image.open(p).convert('RGB')
        return shots, logs(folder), quit_ok
    finally:
        if pack_dir:
            unlink(at)   # first: a delete must never reach the pack
        shutil.rmtree(folder, ignore_errors=True)


def main():
    import numpy as np
    from PIL import Image
    build, rom_path, hd = find_build(), find_rom(), os.environ.get('GEVR_HD_PACK')
    if not build or not rom_path or not hd or not (Path(hd) / 'GOLDENEYE').is_dir():
        print('FAIL: needs a PC build, the ROM and the HD+AI pack (GEVR_PC_BUILD, GEVR_GE_ROM, GEVR_HD_PACK)')
        return 1
    ids = item_ids()
    runs = [(g, key, pack_dir, pack_id) for g in GADGETS
            for key, pack_dir, pack_id in (('hdai', hd, 'ge007-hd-ai'), ('nopack', None, None))]
    with ThreadPoolExecutor(3) as pool:
        results = list(pool.map(lambda r: play(build, rom_path, r[0], ids['ITEM_' + r[0]], r[2], r[3]), runs))
    fails = []
    save = os.environ.get('GEVR_GADGET_SHOTS')   # to look at
    if save:
        Path(save).mkdir(parents=True, exist_ok=True)

    def check(name, ok, detail):
        print(f'{"PASS" if ok else "FAIL"} {name}: {detail}', flush=True)
        if not ok:
            fails.append(name)

    for (gadget, key, _, _), (shots, log, quit_ok) in zip(runs, results):
        tag = f'{gadget.lower()} {key}'
        # Linux hung on quit with pack textures queued (a static condition variable the
        # loader waited on: test_static_condvars.py)
        check(f'{tag}: the copy quits by itself', quit_ok, 'exited' if quit_ok else 'still running 600 s on')
        want_shots = len(PAUSE_SHOTS) + (len(HAND_SHOTS) if gadget in IN_HAND else 0)
        check(f'{tag}: the copy ran', len(shots) >= 0.8 * want_shots,   # a busy machine may drop a shot
              f'{len(shots)} of {want_shots} shots' + ('' if shots else ': ' + log[-400:]))
        late = [line for line in log.splitlines() if 'input script:' in line and 'timed out' in line]
        check(f'{tag}: the script waited for the game (play, the pack\'s pictures)', not late,
              late[0] if late else 'every wait met')
        if gadget in IN_HAND:
            ref = Image.open(REFS / f'inhand_{gadget.lower()}_{key}.png').convert('RGB')
            ref_red, ref_ring = hand_measure(ref)
            got = [hand_crop(shots[t], d) for t in HAND_SHOTS if t in shots for d in [dial(shots[t])] if d]
            check(f'{tag}: the watch in hand', len(got) >= len(HAND_SHOTS) // 3,
                  f'its dial found in {len(got)} of {len(HAND_SHOTS)} shots')
            if got:
                red, ring = (float(np.median(v)) for v in zip(*(hand_measure(c) for c in got)))
                if save:
                    got[len(got) // 2].save(Path(save) / f'inhand_{gadget.lower()}_{key}.png')
                if key == 'hdai':
                    check(f'{tag}: the bezel\'s red marker, not under the dial', red >= RED_SHARE * ref_red,
                          f'{red:.2f} per mille of the dial, GLideN64 (LOD off) {ref_red:.2f} (v0.6.4: 0.00)')
                else:
                    check(f'{tag}: the bezel band as GLideN64 draws it', abs(ring - ref_ring) <= RING_TOLERANCE,
                          f'bright share {ring:.3f}, GLideN64 (LOD off) {ref_ring:.3f}')
        ref = Image.open(REFS / f'pause_{gadget.lower()}_{key}.png').convert('RGB')
        want = cells(ref)
        page = [c for t in PAUSE_SHOTS if t in shots for c in [pause_crop(shots[t])] if c is not None and has_item(c)]
        check(f'{tag}: the pause page shows the item', bool(page), f'{len(page)} shots with the item on the screen')
        if page:
            diffs = [float(np.abs(cells(c) - want).mean()) for c in page]
            best = int(np.argmin(diffs))
            if save:
                page[best].save(Path(save) / f'pause_{gadget.lower()}_{key}.png')
            check(f'{tag}: the item as GLideN64 draws it', diffs[best] <= CELL_TOLERANCE,
                  f'cells differ by {diffs[best]:.3f} on average (GLideN64 LOD off; worst shot {max(diffs):.3f})')
    print('gadget watch play: ' + ('FAIL' if fails else 'ok'))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
