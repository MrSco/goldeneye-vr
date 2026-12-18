"""The watch bezel's pack picture, played: Dam's pause watch on a hidden, muted PC copy (issue #440).

The HD packs' bezel picture (GOLDENEYE#5CF42670#4#1_all.png) is a whole bezel face; through
the cartridge's ring UVs half of it showed mirrored. With a pack picture the ring now takes
a flat mapping (port/src/gevr_bezel.c). Three runs, paused on Dam as the watch comes up:

  a. the HD pack's own bezel picture at the built-in pack's size (512x512), with marks painted
     on its own circle: cyan at 2, 4, 8 and 10 o'clock, magenta at 3. Each mark lands on
     screen once, at its angle round the face: 12 at the top, and not mirrored (magenta right,
     not left). The picture's triangle, its red dot, lands once at the angle it is painted
     at, 47 degrees clockwise from 12.
  b. the HD pack as it is (GEVR_HD_PACK): the ring is mapped flat for it.
  c. no pack: the ring keeps the cartridge's mapping.

The watch is up for a moment before the pause zooms in to its menu, and when depends on the
machine: a run takes a shot every 100 ms round it and checks the one where the marks show most.

Needs a PC build (GEVR_PC_BUILD or tools/build_pc.py's), the ROM (GEVR_GE_ROM) and the
HD pack (GEVR_HD_PACK, a GoldenEye-007-HD checkout); gevr_run_tests.py gives them all.
"""
import math
import os
import re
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
PACK_FILE = 'GOLDENEYE#5CF42670#4#1_all.png'
SKIP, PAUSE = 12000, 24000   # the intro skipped, then START: late enough for a cold pack index
SHOTS = list(range(PAUSE + 1000, PAUSE + 2800, 100))
SCRIPT = ''.join([f'{SKIP} pad start 100\n', f'{PAUSE} pad start 100\n'] +
                 [f'{t} shot s{t}\n' for t in SHOTS] + [f'{SHOTS[-1] + 800} quit\n'])
SCREEN = '[Video]\nDefaultWidth=1280\nDefaultHeight=960\nDefaultFullscreen=0\n'
# the marks: (angle clockwise from 12, colour, distance from the art's centre); the screen shows
# the watch with its top and bottom cut off, so they sit where it is in view
MARKS = [(60, 'cyan', 0.47), (120, 'cyan', 0.47), (240, 'cyan', 0.47), (300, 'cyan', 0.47), (90, 'magenta', 0.46)]
COLOURS = {'cyan': (0, 255, 255), 'magenta': (255, 0, 255)}
TRIANGLE = 47   # the art's triangle, degrees clockwise from 12 (its red dot)


def art_constants():
    """GEVR_BEZEL_ART_U/V/R from port/include/gevr_bezel.h"""
    text = (ROOT / 'port/include/gevr_bezel.h').read_text(encoding='utf-8')
    return [float(re.search(r'#define GEVR_BEZEL_ART_%s ([0-9.]+)f' % k, text).group(1)) for k in 'UVR']


def marked_picture(art, path):
    """the pack's picture at 512x512, MARKS painted on it round the art's centre (gevr_bezel.h)"""
    from PIL import Image, ImageDraw
    u0, v0, _ = art_constants()
    im = Image.open(art).convert('RGBA').resize((512, 512), Image.LANCZOS)
    d = ImageDraw.Draw(im)
    for angle, colour, r in MARKS:
        u = u0 + r * math.sin(math.radians(angle))
        v = v0 - r * math.cos(math.radians(angle))
        d.ellipse([(u - 0.035) * 512, (v - 0.035) * 512, (u + 0.035) * 512, (v + 0.035) * 512],
                  fill=COLOURS[colour] + (255,))
    path.parent.mkdir(parents=True, exist_ok=True)
    im.save(path)


def is_cyan(p):
    return p[1] > 80 and p[2] > 80 and 2 * p[0] < min(p[1], p[2])


def is_magenta(p):
    return p[0] > 80 and p[2] > 80 and 2 * p[1] < min(p[0], p[2])


def is_red(p):
    """the triangle's dot is pure red; the dial's red-orange segment inside the bezel has some green"""
    return p[0] > 150 and p[1] < 12 and p[2] < 12


def cyan_pixels(im):
    """cyan pixels in a quarter-size copy (a count to choose a shot by)"""
    small = im.resize((im.width // 4, im.height // 4))
    px = small.load()
    return sum(1 for y in range(small.height) for x in range(small.width) if is_cyan(px[x, y]))


def blobs(im, test, least=25):
    """connected pixel groups passing test, biggest first: (count, cx, cy)"""
    w, h = im.size
    px = im.load()
    seen = bytearray(w * h)
    out = []
    for y in range(h):
        for x in range(w):
            if seen[y * w + x] or not test(px[x, y]):
                continue
            stack, n, sx, sy = [(x, y)], 0, 0, 0
            seen[y * w + x] = 1
            while stack:
                cx, cy = stack.pop()
                n += 1
                sx += cx
                sy += cy
                for nx, ny in ((cx + 1, cy), (cx - 1, cy), (cx, cy + 1), (cx, cy - 1)):
                    if 0 <= nx < w and 0 <= ny < h and not seen[ny * w + nx] and test(px[nx, ny]):
                        seen[ny * w + nx] = 1
                        stack.append((nx, ny))
            if n >= least:
                out.append((n, sx / n, sy / n))
    return sorted(out, reverse=True)


def clockwise(centre, point):
    """degrees clockwise from screen-up"""
    return math.degrees(math.atan2(point[0] - centre[0], centre[1] - point[1])) % 360


def apart(a, b):
    d = abs(a - b) % 360
    return min(d, 360 - d)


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
    build, rom, hd = find_build(), find_rom(), os.environ.get('GEVR_HD_PACK')
    if not build or not rom or not hd or not (Path(hd) / 'GOLDENEYE').is_dir():
        print('FAIL: needs a PC build, the ROM and the HD pack (GEVR_PC_BUILD, GEVR_GE_ROM, GEVR_HD_PACK)')
        return 1
    art = next((Path(hd) / 'GOLDENEYE' / 'UI').rglob(PACK_FILE), None)
    fails = []

    def check(name, ok, detail):
        print(f'{"PASS" if ok else "FAIL"} {name}: {detail}', flush=True)
        if not ok:
            fails.append(name)

    def bezel_lines(log):
        return '; '.join(re.findall(r'bezel[ :][^\n]*', log)[:3]) or 'no bezel lines'

    check('the HD pack has the bezel picture', art is not None, str(art))
    if art is None:
        return 1

    # a. the pack's picture, marked
    temp = Path(tempfile.mkdtemp(prefix='gevr-bezel-pack-'))
    try:
        marked_picture(art, temp / 'GOLDENEYE' / 'UI' / 'Watch' / PACK_FILE)
        shots, log = play(build, rom, temp, 'ge007-hd')
    finally:
        shutil.rmtree(temp, ignore_errors=True)
    check('a. the ring is found', 'bezel Csuit_lf_handZ: 121 ring vertices' in log, bezel_lines(log))
    check('a. flat mapping with the pack', re.search(r"bezel: the pack's picture, mapped flat \([1-9]", log) is not None,
          bezel_lines(log))
    # the watch up: the shot where the marks show most (smaller as it rises, cut off once it zooms in)
    counts = {t: cyan_pixels(im) for t, im in shots.items()}
    check('a. shots of the paused watch', len(shots) == len(SHOTS) and max(counts.values(), default=0) > 100,
          f'{len(shots)} of {len(SHOTS)} shots; the most cyan pixels {max(counts.values(), default=0)}')
    if counts and max(counts.values()) > 0:
        best = max(counts, key=counts.get)
        im = shots[best]
        cyan, magenta = blobs(im, is_cyan), blobs(im, is_magenta)
        check('a. each mark once', len(magenta) == 1 and len(cyan) == 4,
              f'shot at {best} ms: {len(magenta)} magenta {[m[0] for m in magenta]}, '
              f'{len(cyan)} cyan {[c[0] for c in cyan]} (1 and 4)')
        if magenta and len(cyan) >= 4:
            # the centre: the four cyan marks lie symmetric round it
            centre = (sum(b[1] for b in cyan[:4]) / 4, sum(b[2] for b in cyan[:4]) / 4)
            radius = sum(math.dist(centre, b[1:]) for b in cyan[:4]) / 4
            got = sorted(clockwise(centre, b[1:]) for b in cyan[:4])
            check("a. the cyan marks at 2, 4, 8 and 10 o'clock (12 at the top)",
                  all(apart(g, w) <= 10 for g, w in zip(got, (60, 120, 240, 300))),
                  f'{["%.1f" % g for g in got]} degrees clockwise from up (want 60 120 240 300), '
                  f'centre ({centre[0]:.0f}, {centre[1]:.0f}), radius {radius:.0f} px')
            m = clockwise(centre, magenta[0][1:])
            check("a. the magenta mark at 3 o'clock, not 9 (not mirrored)", apart(m, 90) <= 10,
                  f'{m:.1f} degrees clockwise from up (want 90; mirrored it would be 270)')
            dots = [b for b in blobs(im, is_red, 15) if 0.95 * radius <= math.dist(centre, b[1:]) <= 1.3 * radius]
            angles = ['%.1f' % clockwise(centre, b[1:]) for b in dots]
            check("a. the picture's triangle once, at its painted angle",
                  len(dots) == 1 and apart(clockwise(centre, dots[0][1:]), TRIANGLE) <= 10,
                  f'{len(dots)} red dot(s) on the bezel at {angles} degrees (the art: {TRIANGLE})')
        if os.environ.get('GEVR_BEZEL_SHOTS'):   # to look at
            im.save(Path(os.environ['GEVR_BEZEL_SHOTS']) / 'a.png')

    # b. the HD pack as it is
    shots, log = play(build, rom, hd, 'ge007-hd-ai')
    check('b. flat mapping with the HD pack', re.search(r"bezel: the pack's picture, mapped flat \([1-9]", log) is not None,
          bezel_lines(log))

    # c. no pack
    shots, log = play(build, rom, None, None)
    check('c. the ring is found', 'bezel Csuit_lf_handZ: 121 ring vertices' in log, bezel_lines(log))
    check("c. the cartridge's mapping without a pack",
          "bezel: the cartridge's mapping" in log and 'mapped flat' not in log, bezel_lines(log))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
