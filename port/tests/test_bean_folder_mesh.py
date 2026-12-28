"""The release's own briefing folder under Bean (gevr_bean_foldermesh.inc.h, DAB geFolderBeanBuild), played.

With the XBLA look on, every list node of GoldenEye's folder model (PwalletbondZ) draws the
release's own walletbond triangles in its place; with it off, or on the file select's four
folders (a screen the release does not have), GoldenEye's own model draws (#435). A hidden,
muted PC copy with the player's XBLA files goes title -> file select -> mode select -> mission
select twice, Bean on and Bean off, and its shots and log are checked:

  a. Bean on: the build lays a list on all 46 of GoldenEye's list nodes, and corrects the
     release's known vertex faults (the white shadows, the black strip)
  b. Bean on: mode select shows the release's back cover and spine left of the page, which
     GoldenEye's folder never had (dark there), stretched across the 16:9 window as the
     release draws it; Bean off: GoldenEye's cloth (lighter), pillarboxed
  c. Bean on: the file select's folders do not draw the release's desk over the screen's
     background between them (the grey gun barrel stays grey)
  d. Bean on: mission select's open mission (Dam) is lit and the locked ones dark: the
     release's slides take GoldenEye's colours (front.c, gevrBeanFolderColourSlides)
  e. Bean on: back on mode select and down to a page on the blank sheet (cheats or
     achievements), the paper and its edge by the tabs are the main menu's to a few levels
     a channel: the release's blank sheet is another picture, lighter and tinted yellow,
     with a white band between it and the tabs (owner, 2026-12-17: every page's background
     the same)

Needs a PC build (GEVR_PC_BUILD, tools/build_pc.py's default, or build/pc-*), the retail ROM
(GEVR_GE_ROM) and the extracted XBLA files (GEVR_BEAN_FILES); gevr_run_tests.py gives them.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_boot_straight import logs, prepare, title_starts  # noqa: E402
from test_death_texture_memory import link, unlink  # noqa: E402
from test_house_holes import read_bmp  # noqa: E402
from test_split_playtest import find_build, find_rom  # noqa: E402

# Back on mode select the d-pad moves GoldenEye's own crosshair, by the time it is held: down to the last row
# (Achievements), where it stops. Two 100 ms taps for the third were short of it on a busy machine (2026-12-27).
# title -> file select (a) -> mode select (b) -> mission select (c), test_online_folder's presses
SCRIPT = title_starts(4) + ['12500 wait after menu=5 sched', '13500 shot files', '14000 pad start 100',
          '14500 wait after menu=6 sched', '16500 shot mode', '18000 pad a 100', '20500 shot missions',
          '21000 pad b 100', '23000 pad dpdown 2000', '25500 pad a 100',
          '26000 wait after menu=27 sched', '28000 shot blank',
          '29000 quit']
WIDTH, HEIGHT = 1280, 720
# Points in fractions of the 16:9 window. GoldenEye's folder is pillarboxed in it; the
# release's is stretched across it, as the release draws it (front.c gevrBeanFolderStretched)
SPINE = (0.0225, 0.5)         # mode select, Bean on: left of the page, the release's spine
CLOTH = (0.152, 0.5)          # mode select, Bean off: left of the page, GoldenEye's cloth
GAP = (0.5, 0.139)            # file select: between the two top folders (GoldenEye's, pillarboxed)
DAM, LOCKED = (0.1667, 0.1875), (0.3227, 0.1875)   # mission select, Bean on: the first two slides
# Bean on: the page's edge between it and the tabs, then bare paper under no row, stamp or crest
SHEET = [(0.8852, 0.4), (0.8852, 0.625), (0.8852, 0.85), (0.87, 0.75), (0.8, 0.9), (0.5, 0.95), (0.2, 0.95)]
SHEET_LEVELS = 8              # a channel; the blank sheet's own picture was 11-15 lighter


def patch(shot, at, r=3):
    """the mean colour of a small square of a shot at a point given in fractions"""
    w, h, rows = shot
    cx, cy = int(at[0] * w), int(at[1] * h)
    px = [rows[y][x] for y in range(cy - r, cy + r + 1) for x in range(cx - r, cx + r + 1)]
    return tuple(sum(p[k] for p in px) // len(px) for k in range(3))


def play(build, rom, bean, xbla):
    folder = Path(tempfile.mkdtemp(prefix='gevr-bean-folder-mesh-'))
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
                               timeout=150)
            except subprocess.TimeoutExpired:
                pass
    finally:
        unlink(at)   # first, always: a delete must never reach the XBLA files
    shots = {}
    for name in ('files', 'mode', 'missions', 'blank'):
        p = folder / 'shots' / f'{name}.bmp'
        shots[name] = read_bmp(p) if p.is_file() else None
    return folder, logs(folder), shots


def main():
    build, rom = find_build(), find_rom()
    xbla = os.environ.get('GEVR_BEAN_FILES')
    if not build or not rom or not xbla or not (Path(xbla) / 'new/prop/walletbond').is_dir():
        print('SKIP: needs a PC build, the ROM and the XBLA files (GEVR_PC_BUILD, GEVR_GE_ROM, GEVR_BEAN_FILES)')
        return 0
    fails = 0

    def check(name, ok, detail):
        nonlocal fails
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {detail}")
        fails += 0 if ok else 1

    on_dir, on_log, on = play(build, rom, True, xbla)
    off_dir, off_log, off = play(build, rom, False, xbla)
    built = re.search(r"the release's own folder, (\d+) triangles on (\d+) of GoldenEye's (\d+) nodes .*?(\d+) of its "
                      r"vertices corrected", on_log)
    check('a. built', bool(built) and built.group(2) == built.group(3) == '46' and int(built.group(4)) >= 19,
          built.group(0) if built else 'no build line in the log')
    if all(on.values()) and off['mode']:
        spine_on, spine_off = patch(on['mode'], SPINE), patch(off['mode'], CLOTH)
        check('b. spine, Bean on', sum(spine_on) < 150, f'{spine_on} (the release\'s spine: dark)')
        check('b. cloth, Bean off', sum(spine_off) > 180, f'{spine_off} (GoldenEye\'s cloth: lighter)')
        gap = patch(on['files'], GAP)
        check('c. file select', max(gap) - min(gap) < 10 and sum(gap) < 180,
              f'{gap} (the grey background between the folders, no olive desk)')
        dam, locked = patch(on['missions'], DAM), patch(on['missions'], LOCKED)
        check('d. slides', sum(dam) > sum(locked) + 60, f'Dam {dam}, locked {locked}')
        sheet = [(at, patch(on['blank'], at, 2), patch(on['mode'], at, 2)) for at in SHEET]
        off = [(at, b, m) for at, b, m in sheet if max(abs(x - y) for x, y in zip(b, m)) > SHEET_LEVELS]
        check('e. blank sheet', not off,
              f'blank sheet vs main menu at {len(SHEET)} points: ' +
              (f'off at {off}' if off else f'within {SHEET_LEVELS} levels (the same paper, no band)'))
    else:
        check('shots', False, f"missing: Bean on {[k for k, v in on.items() if not v]}, Bean off mode {bool(off['mode'])}")
    if fails:
        print(f'run folders kept: {on_dir} {off_dir}')
    else:
        shutil.rmtree(on_dir, ignore_errors=True)
        shutil.rmtree(off_dir, ignore_errors=True)
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
