"""The front end's pictures drawn whole, with no stray row or column of the picture's far edge, played.

GoldenEye draws its menu pictures (the crosshair cursor, the file select's Copy and Erase icons,
SELECT FILE, the stage photos, the HUD's sight and ammunition) turned over, as texture rectangles
with a negative step (bondwalk2.c draw_textured_rectangle, flipY). The renderer had them a whole
texel over (gfx_pc.cpp gfx_dp_texture_rectangle): the last row read the texel before the first,
which the crosshair's wrap made its top row, a red sliver under the cursor (owner, 2026-12-17).
And a rectangle sampled between the RDP's samples blended the opposite edge of a wrapped picture
into its sides: a grey line down the Erase icon's right edge, past the eraser.

A hidden, muted PC copy goes title -> file select at 1920x1080, Bean on and Bean off, and
its shot is checked:

  a. the crosshair: below the tip of its lower arm, after the arm's edge fades, no row of red
     (the sliver)
  b. the Erase icon: under the eraser, inside the icon, no column lighter than both its
     neighbours (the far edge's line)

Needs a PC build (GEVR_PC_BUILD, tools/build_pc.py's default, or build/pc-*), the retail ROM
(GEVR_GE_ROM) and the extracted XBLA files (GEVR_BEAN_FILES); gevr_run_tests.py gives them.
"""
import os
import shutil
import statistics
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_boot_straight import prepare  # noqa: E402
from test_death_texture_memory import link, unlink  # noqa: E402
from test_house_holes import read_bmp  # noqa: E402
from test_split_playtest import find_build, find_rom  # noqa: E402

# title -> file select, the crosshair where the file select puts it (test_bean_folder_mesh's presses)
SCRIPT = ['6000 pad start 100', '8000 pad start 100', '10000 pad start 100', '13500 shot files', '14000 quit']
# large enough that a texel is several pixels: the sliver and the line are whole rows and columns
WIDTH, HEIGHT = 1920, 1080


def redness(p):
    return p[0] - (p[1] + p[2]) // 2


def sliver(shot):
    """the crosshair's lower arm and the rows under its tip: (detail, a red row after a quiet one)"""
    w, h, rows = shot
    red = [(x, y) for y in range(int(h * 0.8)) for x in range(w)
           if rows[y][x][0] > 170 and rows[y][x][1] < 70 and rows[y][x][2] < 70]
    if not red:
        return 'no crosshair in the shot', True
    x0, x1 = min(p[0] for p in red), max(p[0] for p in red)
    y1 = max(p[1] for p in red)
    tip = [x for x in range(x0, x1 + 1) if redness(rows[y1][x]) > 100]   # the arm's columns at its tip
    band = range(y1 + 1, y1 + 1 + max(8, (x1 - x0) * 15 // 100))
    mean = {y: sum(redness(rows[y][x]) for x in tip) / len(tip) for y in band}
    floor = statistics.median(mean.values())
    after = [y for y in band if any(mean[q] <= floor + 3 for q in range(band.start, y))]   # past the arm's fading edge
    worst = max(after, key=lambda y: mean[y]) if after else None
    if worst is None:
        return f'the arm under row {y1} never fades into the background', True
    return f'tip row {y1}; past its edge, row {worst} is red {mean[worst]:.0f} against the background\'s {floor:.0f}', \
        mean[worst] > floor + 5


def edge_line(shot):
    """the Erase icon's right side under the eraser: (detail, a column lighter than both neighbours)"""
    w, h, rows = shot
    blue = [(x, y) for y in range(int(h * 0.75), h) for x in range(w // 2, w)
            if rows[y][x][2] > 180 and rows[y][x][0] < 60]
    if not blue:
        return 'no eraser in the shot', True
    x1, y1 = max(p[0] for p in blue), max(p[1] for p in blue)
    band = range(y1 + 2, y1 + 2 + h * 30 // 1080)
    col = {x: sum(sum(rows[y][x]) for y in band) / len(band) for x in range(x1 - 6, x1 + 16)}
    ridge, at = max((col[x] - max(col[x - 1], col[x + 1]), x) for x in range(x1 - 5, x1 + 15))
    return f'column {at} (the eraser ends at {x1}) stands {ridge:.0f} over its neighbours', ridge > 15


def play(build, rom, bean, xbla):
    folder = Path(tempfile.mkdtemp(prefix='gevr-picture-edges-'))
    at = folder / 'texture-packs' / 'ge007-bean' / 'files'
    ini = '[VR]\nFrameRate=60\n' + ('XblaVisualsMode=1\nActiveTexturePack=ge007-bean\n' if bean else 'XblaVisualsMode=0\n')
    try:
        cmd, env, flags = prepare(build, rom, folder, '\n'.join(SCRIPT) + '\n', {'goldeneye-vr.ini': ini})
        (folder / 'goldeneye.ini').write_text(f'[Video]\nDefaultWidth={WIDTH}\nDefaultHeight={HEIGHT}\nDefaultFullscreen=0\n')
        env['SDL_AUDIODRIVER'] = 'dummy'
        link(xbla, at)
        with open(folder / 'out.txt', 'wb') as out:
            try:
                subprocess.run(cmd, cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags,
                               timeout=120)
            except subprocess.TimeoutExpired:
                pass
    finally:
        unlink(at)   # first, always: a delete must never reach the XBLA files
    p = folder / 'shots' / 'files.bmp'
    return folder, read_bmp(p) if p.is_file() else None


def main():
    build, rom = find_build(), find_rom()
    xbla = os.environ.get('GEVR_BEAN_FILES')
    if not build or not rom or not xbla or not (Path(xbla) / 'texture').is_dir():
        print('SKIP: needs a PC build, the ROM and the XBLA files (GEVR_PC_BUILD, GEVR_GE_ROM, GEVR_BEAN_FILES)')
        return 0
    fails = 0
    kept = []
    for bean in (True, False):
        look = 'Bean on' if bean else 'Bean off'
        folder, shot = play(build, rom, bean, xbla)
        bad = 0
        if not shot:
            print(f'FAIL {look}: no file select shot')
            bad = 1
        else:
            for name, check in (('a. crosshair', sliver), ('b. Erase icon', edge_line)):
                detail, wrong = check(shot)
                print(f"{'FAIL' if wrong else 'ok  '} {name}, {look}: {detail}")
                bad += wrong
        if bad:
            kept.append(str(folder))
        else:
            shutil.rmtree(folder, ignore_errors=True)
        fails += bad
    if kept:
        print('run folders kept:', ' '.join(kept))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
