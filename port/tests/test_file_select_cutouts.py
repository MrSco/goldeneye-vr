"""The file select's SELECT FILE, Copy and Erase pictures, drawn as the RDP samples them (owner report
2026-12-17: thin lines down the icons' edges, the title's letters cut off at the bottom).

Both were fast3d's texture rectangles (port/fast3d/gfx_pc.cpp, gfx_dp_texture_rectangle):

  a. every picture front.c draws with display_image_at_position runs t backwards (bondwalk2.c,
     step -1 from height - 1). The RDP takes a whole coordinate as that texel; GL put the
     rectangle's edges on texel edges, so the pictures drew a whole texel low: the top row lost,
     the bottom row (SELECT FILE's feet) doubled down over the rectangle's edge.
  b. the Copy and Erase icons wrap in s (assets/oddtextures.c). Upscaled, GL filters out to the
     rectangle's edges, half a native pixel past the RDP's last sample, and the wrap blended each
     icon's far edge into a column down its sides.

A hidden, muted PC copy goes title -> file select, Bean off (pillarboxed) at 1280x720 and
2560x1440 and Bean on (stretched across the window) at 1280x720, and its shots are checked:

  a. the title's bottom row is drawn once: the rows at the bottom of its rectangle that are the
     same as the last are no more than half a texel's worth, as many as at its top;
  b. each icon's first and last columns go on from the column beside them (no seam): the most
     any row differs is small, where the wrap made it 30 to 110 levels.

Needs a PC build (GEVR_PC_BUILD, tools/build_pc.py's default, or build/pc-*) and the retail ROM
(GEVR_GE_ROM); the Bean run needs the extracted XBLA files (GEVR_BEAN_FILES). gevr_run_tests.py
gives them.
"""
import math
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_boot_straight import prepare  # noqa: E402
from test_death_texture_memory import link, unlink  # noqa: E402
from test_house_holes import read_bmp  # noqa: E402
from test_split_playtest import find_build, find_rom  # noqa: E402

SCRIPT = ['6000 pad start 100', '8000 pad start 100', '10000 pad start 100', '12000 pad start 100',
          '13500 shot files', '14000 quit']
# front.c's file select, in its 440x330 screen: the title (IMG_SEL, 122x18) and the two icons
# (IMG_COPY and IMG_DEL, 32x28), each centred at its point
SCREEN = (440, 330)
TITLE = (110, 285, 122, 18)
ICONS = (('Copy', 225, 285, 32, 28), ('Erase', 335, 285, 32, 28))
SEAM = 12   # the most an edge column may differ from its neighbour (wrapped: 28 to 111)


def lum(p):
    return (p[0] + p[1] + p[2]) / 3


def mapping(w, h, bean):
    """screen point -> window pixel: pillarboxed 4:3, or stretched across the window under Bean"""
    sy = h / SCREEN[1]
    sx = w / SCREEN[0] if bean else sy
    ox = 0 if bean else (w - SCREEN[0] * sx) / 2
    return (lambda x: ox + x * sx), (lambda y: y * sy), sy


def inside(a, b):
    """the first and last window pixels whose centres lie between a and b"""
    return math.ceil(a - 0.5), math.ceil(b - 0.5) - 1


def title_bands(shot, bean):
    w, h, rows = shot
    X, Y, per = mapping(w, h, bean)
    cx, cy, tw, th = TITLE
    x0, x1 = inside(X(cx - tw / 2), X(cx + tw / 2))
    y0, y1 = inside(Y(cy - th / 2), Y(cy + th / 2))
    row = lambda y: [lum(rows[y][x]) for x in range(x0, x1 + 1)]

    def band(ys):
        """how many rows from the edge are the edge row itself"""
        edge, n = row(ys[0]), 1
        for y in ys[1:]:
            r = row(y)
            if sum(abs(p - q) for p, q in zip(r, edge)) / len(r) >= 3:
                break
            n += 1
        return n
    return band(list(range(y1, y0, -1))), band(list(range(y0, y1))), per


def seams(shot, bean):
    w, h, rows = shot
    X, Y, _ = mapping(w, h, bean)
    out = {}
    for name, cx, cy, iw, ih in ICONS:
        x0, x1 = inside(X(cx - iw / 2), X(cx + iw / 2))
        ys = range(int(Y(cy - ih / 2)) + 2, int(Y(cy + ih / 2)) - 2)
        out[name + ' left'] = max(abs(lum(rows[y][x0]) - lum(rows[y][x0 + 1])) for y in ys)
        out[name + ' right'] = max(abs(lum(rows[y][x1]) - lum(rows[y][x1 - 1])) for y in ys)
    return out


def play(build, rom, bean, xbla, size):
    folder = Path(tempfile.mkdtemp(prefix='gevr-file-select-cutouts-'))
    at = folder / 'texture-packs' / 'ge007-bean' / 'files'
    ini = '[VR]\nFrameRate=60\n' + ('XblaVisualsMode=1\nActiveTexturePack=ge007-bean\n' if bean else 'XblaVisualsMode=0\n')
    try:
        cmd, env, flags = prepare(build, rom, folder, '\n'.join(SCRIPT) + '\n', {'goldeneye-vr.ini': ini})
        (folder / 'goldeneye.ini').write_text(f'[Video]\nDefaultWidth={size[0]}\nDefaultHeight={size[1]}\n'
                                              'DefaultFullscreen=0\n')
        env['SDL_AUDIODRIVER'] = 'dummy'
        if bean:
            link(xbla, at)
        with open(folder / 'out.txt', 'wb') as out:
            try:
                subprocess.run(cmd, cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags,
                               timeout=150)
            except subprocess.TimeoutExpired:
                pass
    finally:
        if bean:
            unlink(at)   # first, always: a delete must never reach the XBLA files
    p = folder / 'shots' / 'files.bmp'
    return folder, read_bmp(p) if p.is_file() else None


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('SKIP: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 0
    xbla = os.environ.get('GEVR_BEAN_FILES')
    runs = [('Bean off 1280x720', False, (1280, 720)), ('Bean off 2560x1440', False, (2560, 1440))]
    if xbla and (Path(xbla) / 'new').is_dir():
        runs.append(('Bean on 1280x720', True, (1280, 720)))
    else:
        print('SKIP Bean on: needs the XBLA files (GEVR_BEAN_FILES)')
    fails, kept = 0, []

    def check(name, ok, detail):
        nonlocal fails
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {detail}")
        fails += 0 if ok else 1

    for label, bean, size in runs:
        folder, shot = play(build, rom, bean, xbla, size)
        if not shot:
            check(label, False, f'no shot of the file select in {folder}')
            kept.append(folder)
            continue
        bottom, top, per = title_bands(shot, bean)
        check(f'a. {label}, SELECT FILE', bottom <= per / 2 + 1 and bottom == top,
              f'its last row drawn over {bottom} window rows, its first over {top} '
              f'(a texel is {per:.2f} rows; doubled, 1.5 texels)')
        got = seams(shot, bean)
        check(f'b. {label}, Copy and Erase', max(got.values()) <= SEAM,
              ', '.join(f'{k} {v:.0f}' for k, v in got.items()) + f' (at most {SEAM})')
        if fails:
            kept.append(folder)
        else:
            shutil.rmtree(folder, ignore_errors=True)
    if kept:
        print('run folders kept: ' + ' '.join(str(k) for k in kept))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
