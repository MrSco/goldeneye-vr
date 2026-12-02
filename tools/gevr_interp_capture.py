"""Frames between game ticks, captured: a hidden copy of the PC game on a fast screen (docs/high-refresh.md).
    python tools/gevr_interp_capture.py <folder with GoldenEyeVR.exe> [--rom ROM.z64] [--keep]

The game ticks at 60 Hz; on a faster screen each refresh must show the world between
its last two game frames, guards and doors included, not only the camera. A copy
plays into Dam (Agent), stands still, wakes the guards with a shot, and keeps every
frame shown for a while (the input script's "burst": game frames and the frames
between them, with the alpha each showed). A second copy does the same with
GEVR_INTERP_OFF (only the camera moves between ticks, the #274 behaviour): the
control. Checks, on the pixels that move during the burst:
  a. frames between ticks are drawn (the screen runs faster than the game);
  b. what moves, moves on every refresh: no shown frame equals the one before it
     while something is moving (the control shows the repeats it would have);
  c. no snap: no step between two refreshes is far larger than the typical step
     (a pair blended wrong, or a frame shown out of order, jumps);
  d. the timeline climbs between game frames and stays in [-1, 1] (below 0: between
     the two frames before last, as the delay is longer than a tick at 144 Hz);
  e. no crash.
The window stays hidden and nothing goes online (127.0.0.1, GEVR_TEST_LOOPBACK);
the run folders are made in a temp folder (kept with --keep or on a failure).
"""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile
import threading
from pathlib import Path

EXE = 'GoldenEyeVR.exe'
W, H = 960, 540
HZ = 144
FRAMES = 96
ACTIVE = 4.0   # the blended area's mean change (grey levels) over a game frame that counts as moving

# the menus to Dam (Agent) on one screen, past the intro; armed guards are put in front
# of Bond (FILES, below), and two shots stir them
SCRIPT = """0 axis leftx 0 1
6000 pad start 100
8000 pad start 100
10000 pad start 100
12000 pad start 100
14000 pad start 100
16000 pad a 100
19000 pad a 100
22000 pad a 100
25000 pad a 100
28000 pad start 100
40000 pad start 100
46000 shot standing
46200 axis righttrigger 1 150
46700 axis righttrigger 1 150
47000 burst stirred {frames}
50500 burst falling {long}
58000 shot end
59000 quit
"""


# the test hooks (bondview2.c gevrCheatProbe, the warp probe) read their files in a level:
# written once Dam has begun. Bond stands on open road facing away, three armed guards are
# put in rows (they come behind a warp's facing: the ragdoll recipe), and he turns to face
# them; kept alive
FILES = [
    (42.0, 'gevr_warp.txt', 'at 20167 60 16893 270'),
    (43.0, 'gevr_cheat.txt', 'invincible spawn3 arm'),
    (44.5, 'gevr_warp.txt', 'at 20167 60 16893 90'),
    (50.6, 'gevr_cheat.txt', 'kill'),   # the guards still standing are thrown down (the second burst's mover)
]


def log(msg):
    print(msg, flush=True)


def run_copy(exe_dir, rom, folder, env_extra, timeout=120):
    folder = Path(folder)
    if folder.exists():
        shutil.rmtree(folder)
    (folder / 'data').mkdir(parents=True)
    shutil.copy2(exe_dir / EXE, folder / EXE)
    for dll in exe_dir.glob('*.dll'):
        shutil.copy2(dll, folder / dll.name)
    shutil.copy2(rom, folder / 'data' / 'ge.z64')
    # a hidden window's swap does not wait for the screen (Auto measures ~70 fps and steps
    # down to 60): the frame timer paces it at the screen's rate instead
    (folder / 'goldeneye.ini').write_text(f'[Video]\nDefaultWidth={W}\nDefaultHeight={H}\nDefaultFullscreen=0\nVSync=0\n')
    (folder / 'goldeneye-vr.ini').write_text(f'[VR]\nFrameRate={HZ}\n')
    (folder / 'script.txt').write_text(SCRIPT.format(frames=FRAMES, long=FRAMES * 2))
    env = dict(os.environ)
    for k in ('GEVR_FRIENDS_URL', 'GEVR_LOBBY_URL', 'GEVR_REPORTS_URL'):
        env[k] = 'http://127.0.0.1:9'
    env['GEVR_UPDATES_URL'] = 'http://127.0.0.1:9/u'
    env['GEVR_TEST_LOOPBACK'] = '1'
    env.update(env_extra)
    flags = subprocess.CREATE_NO_WINDOW if os.name == 'nt' else 0
    with open(folder / 'out.txt', 'wb') as out:
        p = subprocess.Popen([str(folder / EXE), '--portable', '--hidden', '--no-launcher', '--input-script', 'script.txt'],
                             cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags)
        timers = [threading.Timer(at, lambda n=name, t=text: (folder / n).write_text(t + '\n')) for at, name, text in FILES]
        for t in timers:
            t.start()
        try:
            code = p.wait(timeout=timeout)
        except subprocess.TimeoutExpired:
            p.kill()
            code = 'timeout'
        for t in timers:
            t.cancel()
    return code


def burst(folder, name):
    """the frames of a burst (numpy, grey) and its lines: frame, present_us, redraw, alpha, slots,
    matched, moving, shown_us (the timeline time it shows)"""
    import numpy as np
    from PIL import Image
    shots = Path(folder) / 'shots'
    txt = shots / (name + '.txt')
    if not txt.exists():
        return None, None
    rows = []
    for line in txt.read_text().splitlines():
        if line.startswith('#') or not line.strip():
            continue
        f = line.split()
        rows.append({'frame': int(f[0]), 'us': int(f[1]), 'redraw': int(f[2]), 'alpha': float(f[3]),
                     'slots': int(f[4]), 'matched': int(f[5]), 'moving': int(f[6]), 'shown': int(f[7])})
    frames = [np.asarray(Image.open(shots / f'{name}_{r["frame"]:03d}.bmp').convert('L'), dtype=np.float32) for r in rows]
    return frames, rows


def keep_box(shape):
    """the HUD and the gun are screen-fixed and step with the game: the bottom third and
    the edges are left out"""
    import numpy as np
    h, w = shape
    keep = np.zeros(shape, dtype=bool)
    keep[h // 10: h * 2 // 3, w // 10: w * 9 // 10] = True
    return keep


def motion(frames, rows):
    """per refresh: the mean change from the frame before, over what the frames between
    ticks move (the camera stands still, so that is what the blend moves; the dither
    noise and the gun change only with a game frame)"""
    import numpy as np
    mask = np.zeros(frames[0].shape, dtype=bool)
    for i in range(1, len(frames)):
        if rows[i]['redraw']:
            mask |= np.abs(frames[i] - frames[i - 1]) > 16
    mask &= keep_box(mask.shape)
    if mask.sum() < 300:
        return None, int(mask.sum())
    steps = [float(np.abs(frames[i] - frames[i - 1])[mask].mean()) for i in range(1, len(frames))]
    return steps, int(mask.sum())


def exact_repeats(frames, rows):
    """frames between ticks identical to the frame before (the control's: only the camera,
    which stands still, moves between ticks)"""
    import numpy as np
    keep = keep_box(frames[0].shape)
    return sum(1 for i in range(1, len(frames))
               if rows[i]['redraw'] and np.array_equal(frames[i][keep], frames[i - 1][keep]))


def analyse(frames, rows):
    import numpy as np
    steps, area = motion(frames, rows)
    redraws = sum(r['redraw'] for r in rows)
    out = {'redraws': redraws, 'frames': len(rows), 'area': area, 'exact': exact_repeats(frames, rows)}
    if steps is None:
        out['still'] = True
        return out
    # only the game frames in which something moves are judged (a guard's reaction ends
    # within the burst, and the dither noise is all a still frame changes): frame i belongs
    # to the game frame drawn at or before it, and a game frame moves when its frames and
    # the next game frame's together change the blended area by ACTIVE or more
    ticks = [i for i, r in enumerate(rows) if not r['redraw']]
    active = set()
    for a, b in zip(ticks, ticks[1:]):
        if sum(steps[i - 1] for i in range(a + 1, b + 1)) >= ACTIVE:
            active.update(range(a + 1, b + 1))
    out['active'] = len(active)
    judged = sorted(active)
    if not judged:
        out['still'] = True
        return out
    typical = float(np.median([steps[i - 1] for i in judged]))
    out['typical'] = typical
    out['repeats'] = sum(1 for i in judged if steps[i - 1] < 0.05 * max(typical, 1e-6))
    # a snap is a step far larger than the time it shows passing allows: the steps per
    # millisecond of the timeline each frame shows (the presents come unevenly here, and a
    # game frame takes longer to draw than a frame between, so not per present)
    rates = {i: steps[i - 1] / max((rows[i]['shown'] - rows[i - 1]['shown']) / 1000.0, 0.5) for i in judged}
    typical_rate = float(np.median(list(rates.values())))
    out['biggest'] = max(rates.values()) / typical_rate if typical_rate > 0 else 0.0
    out['steps'] = steps
    # alpha climbs between game frames
    bad_alpha = 0
    for a, b in zip(rows, rows[1:]):
        if not (-1.0 <= b['alpha'] <= 1.0):
            bad_alpha += 1
        if b['redraw'] and b['alpha'] + 1e-4 < a['alpha']:
            bad_alpha += 1
    out['bad_alpha'] = bad_alpha
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('exe_dir')
    ap.add_argument('--rom', default=str(Path(__file__).resolve().parents[1] / '007 - GoldenEye.z64'))
    ap.add_argument('--keep', action='store_true')
    args = ap.parse_args()
    exe_dir = Path(args.exe_dir)
    if not (exe_dir / EXE).is_file():
        sys.exit(f'no {EXE} in {exe_dir}')
    if not Path(args.rom).is_file():
        sys.exit(f'no ROM at {args.rom}')
    work = Path(tempfile.mkdtemp(prefix='gevr-interp-capture-'))
    log(f'run folders in {work}')
    results = []

    def check(name, ok, detail=''):
        results.append((name, bool(ok)))
        log(f'{"PASS" if ok else "FAIL"} {name}{": " + detail if detail else ""}')

    on, off = work / 'on', work / 'off'
    code_on = run_copy(exe_dir, args.rom, on, {})
    code_off = run_copy(exe_dir, args.rom, off, {'GEVR_INTERP_OFF': '1'})
    check('e. no crash', code_on == 0 and code_off == 0, f'exit {code_on} / control {code_off}')

    for name in ('stirred', 'falling'):
        frames, rows = burst(on, name)
        cframes, crows = burst(off, name)
        if frames is None or cframes is None:
            check(f'{name}: bursts', False, 'missing (the menus did not reach Dam?)')
            continue
        r, c = analyse(frames, rows), analyse(cframes, crows)
        log(f'{name}: {r.get("frames")} frames, {r["redraws"]} between ticks, blended area {r["area"]} px, '
            f'{r.get("active", 0)} frames while something moves; '
            f'control {c["redraws"]} between ticks, {c["exact"]} of them repeats')
        check(f'a. {name}: frames between ticks drawn', r['redraws'] >= r['frames'] // 3,
              f'{r["redraws"]} of {r["frames"]}')
        check(f'b. {name}: the control repeats (only the camera moves between its ticks)',
              c['exact'] >= c['redraws'] * 4 // 5, f'{c["exact"]} of {c["redraws"]}')
        if r.get('still'):
            check(f'{name}: something moves', False, f'the frames between ticks moved {r["area"]} px')
            continue
        check(f'b. {name}: moves on every refresh', r['repeats'] <= len(rows) // 24 and r['exact'] <= len(rows) // 24,
              f'{r["repeats"]} still frames, {r["exact"]} exact repeats')
        check(f'c. {name}: no snap', r['biggest'] < 4.0, f'largest step {r["biggest"]:.1f}x the typical')
        check(f'd. {name}: alpha climbs', r['bad_alpha'] == 0, f'{r["bad_alpha"]} out of order')

    failed = [n for n, ok in results if not ok]
    if failed or args.keep:
        log(f'kept {work}')
    else:
        shutil.rmtree(work, ignore_errors=True)
    log('FAILED: ' + ', '.join(failed) if failed else 'all passed')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
