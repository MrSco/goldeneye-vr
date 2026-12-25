"""Fit window, played: the hidden PC game on Dam in windows wider than 16:9.
    python tools/gevr_fit_playtest.py <folder with GoldenEyeVR.exe> [--rom ROM.z64] [--keep]

Screen shape's Fit window (port/include/gevr_screen_fit.h) gives a flat game's
window wider than 16:9 its own shape, up to 64:27. Three copies play into Dam:
  a. 16:9 in a 21:9 window (2560x1080): the picture is 16:9, with bars at the
     sides (as before Fit window);
  b. Fit window in the same window: the picture reaches both edges, and the
     game logs no crash;
  c. Fit window in a 32:9 window (3840x1080): the picture stops at 64:27
     (2560 wide), with bars at the sides.
The shots stay in the run folders (kept with --keep or on a failure) to look at
the edges for anything the game culls in view.
The window stays hidden and nothing goes online (127.0.0.1, GEVR_TEST_LOOPBACK).
"""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

EXE = 'GoldenEyeVR.exe' if os.name == 'nt' else 'GoldenEyeVR'   # the Linux build has no .exe
RUN_EXE = os.environ.get('GEVR_PLAYTEST_EXE') or EXE

# Each title START waits for its screen ("wait after menu=N", port/tests/test_boot_straight.py
# title_starts): the intros go by frames, and on a busy computer a press went to the one before.
# five STARTs past the intros, then the file, single player, Dam, Agent, the
# objectives and the briefing (tools/gevr_split_playtest.py's SOLO)
TO_DAM = """0 axis leftx 0 1
4500 wait after menu=1 sched
6000 pad start 100
6500 wait after menu=2 sched
8000 pad start 100
8500 wait after menu=3 sched
10000 pad start 100
10500 wait after menu=4 sched
12000 pad start 100
12500 wait after menu=5 sched
14000 pad start 100
16000 pad a 100
19000 pad a 100
22000 pad a 100
25000 pad a 100
28000 pad start 100
40000 pad start 100
50000 shot dam
51000 axis rightx 0.6 700
53000 shot dam_turned
55000 quit
"""

RUNS = (
    # name, window, ini lines, the picture's width expected
    ('wide_16x9', (2560, 1080), 'ScreenShape=1\nScreenFit=0\n', 1920),
    ('wide_fit', (2560, 1080), 'ScreenShape=1\nScreenFit=1\n', 2560),
    ('superwide_fit', (3840, 1080), 'ScreenShape=1\nScreenFit=1\n', 2560),
)


def log(msg):
    print(msg, flush=True)


def run_copy(exe_dir, rom, folder, size, vr_ini, timeout):
    folder = Path(folder)
    if folder.exists():
        shutil.rmtree(folder)
    (folder / 'data').mkdir(parents=True)
    shutil.copy2(exe_dir / EXE, folder / RUN_EXE)
    for dll in exe_dir.glob('*.dll'):
        shutil.copy2(dll, folder / dll.name)
    shutil.copy2(rom, folder / 'data' / 'ge.z64')
    w, h = size
    (folder / 'goldeneye.ini').write_text(f'[Video]\nDefaultWidth={w}\nDefaultHeight={h}\nDefaultFullscreen=0\n')
    (folder / 'goldeneye-vr.ini').write_text('[VR]\nFrameRate=60\n' + vr_ini)
    (folder / 'script.txt').write_text(TO_DAM)
    env = dict(os.environ)
    for k in ('GEVR_FRIENDS_URL', 'GEVR_LOBBY_URL', 'GEVR_REPORTS_URL'):
        env[k] = 'http://127.0.0.1:9'
    env['GEVR_UPDATES_URL'] = 'http://127.0.0.1:9/u'
    env['GEVR_TEST_LOOPBACK'] = '1'
    flags = subprocess.CREATE_NO_WINDOW if os.name == 'nt' else 0
    with open(folder / 'out.txt', 'wb') as out:
        p = subprocess.Popen([str(folder / RUN_EXE), '--portable', '--hidden', '--no-launcher', '--input-script', 'script.txt'],
                             cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags)
        try:
            code = p.wait(timeout=timeout)
        except subprocess.TimeoutExpired:
            p.kill()
            code = 'timeout'
    return code


def shot(folder, name):
    from PIL import Image
    path = Path(folder) / 'shots' / (name + '.bmp')
    return Image.open(path).convert('RGB') if path.exists() else None


def picture_width(img):
    """The lit columns' span across the middle rows: the picture inside any bars.
    A bar is black to the last pixel; Dam's darkest rock, at an edge, is not (2026-12-24)."""
    w, h = img.size
    px = img.load()
    rows = range(h // 4, 3 * h // 4, max(1, h // 64))

    def lit(x):
        return sum(1 for y in rows if sum(px[x, y]) > 0) > len(rows) // 8

    left = next((x for x in range(w) if lit(x)), w)
    right = next((x for x in range(w - 1, -1, -1) if lit(x)), -1)
    return max(0, right - left + 1), left, w - 1 - right


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('exe_dir')
    ap.add_argument('--rom', default=os.environ.get('GEVR_GE_ROM') or
                    str(Path.home() / 'Documents/other_projects/goldeneye-vr/007 - GoldenEye.z64'))
    ap.add_argument('--keep', action='store_true')
    ap.add_argument('--timeout', type=int, default=120)
    args = ap.parse_args()
    exe_dir, rom = Path(args.exe_dir), Path(args.rom)
    if not (exe_dir / EXE).exists() or not rom.exists():
        log(f'SKIP: needs {exe_dir / EXE} and the ROM ({rom})')
        return 0
    temp = Path(tempfile.mkdtemp(prefix='gevr-fit-'))
    failed = []

    def check(name, ok, detail=''):
        log(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''))
        if not ok:
            failed.append(name)

    for name, size, ini, want in RUNS:
        folder = temp / name
        code = run_copy(exe_dir, rom, folder, size, ini, args.timeout)
        check(f'{name}: the game ends cleanly', code == 0, f'exit {code}')
        for s in ('dam', 'dam_turned'):
            img = shot(folder, s)
            if img is None:
                check(f'{name}: {s} shot taken', False)
                continue
            got, lbar, rbar = picture_width(img)
            ok = abs(got - want) <= want * 0.02 and abs(lbar - rbar) <= 4
            check(f'{name}: {s} picture {want} wide, centred', ok, f'{got} wide, bars {lbar} and {rbar}')
    if failed or args.keep:
        log(f'run folders kept: {temp}')
    else:
        shutil.rmtree(temp, ignore_errors=True)
    log('FAIL' if failed else 'PASS: Fit window fills a 21:9 window, stops at 64:27, and 16:9 keeps its bars')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
