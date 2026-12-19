"""Frames between game ticks, captured: a hidden copy of the PC game on a fast screen (docs/high-refresh.md).
    python tools/gevr_interp_capture.py <folder with GoldenEyeVR.exe> [--rom ROM.z64] [--split] [--bean DIR] [--staged] [--keep]

The game ticks at 60 Hz; on a faster screen each refresh must show the world between
its last two game frames, guards and doors included, not only the camera. A copy
plays into Dam (Agent), stands still, wakes the guards with a shot (then throws them
down, then sets off two grenade blasts: fire, smoke and debris, then looks down and
fires at the road: sparks and debris shot after shot), and keeps every
frame shown for a while (the input script's "burst": game frames and the frames
between them, with the alpha each showed). A second copy does the same with
GEVR_INTERP_OFF (only the camera moves between ticks, the #274 behaviour): the
control. Checks, on the pixels that move during the burst:
  a. frames between ticks are drawn (the screen runs faster than the game);
  b. what moves, moves on every refresh: no shown frame equals the one before it
     while something is moving (the control shows the repeats it would have);
  c. no snap: no step between two refreshes is far larger than the steps around it
     (a pair blended wrong, or a frame shown out of order, jumps). In the blasts and
     the sustained fire (sparks and debris whose pool slots are taken again shot after
     shot) new flames and sparks appear whole on game frames, so there only the
     refreshes between ticks are judged: a new spark slid from the last one's hole
     would snap there;
  d. the timeline climbs between game frames and stays in [-1, 1] (below 0: between
     the two frames before last, as the delay is longer than a tick at 144 Hz);
  e. no crash;
  f. no more draws: the draws each frame keeps (after joining; each replay issues
     them) average no more than the control's over the burst, within 5 % and 2 (the
     two copies' frames differ a little): interpolating must not keep draws apart
     (review of PR #394; the headset's count, Show stats, says the same per replay).
     Not in --split, whose control never replays and so keeps no whole frame.
The window stays hidden and nothing goes online (127.0.0.1, GEVR_TEST_LOOPBACK);
the run folders are made in a temp folder (kept with --keep or on a failure).

--split: couch co-op on Dam, two pads, two views (one above the other). No view is the
mouse's, so each view's camera moves between ticks as the interpolator has it: both
players turn, then walk, and every check above is made on each view on its own. The
control (GEVR_INTERP_OFF) draws nothing between ticks in split screen.

--staged: both copies draw through the staged vertex ring (GEVR_GL_STAGED=1), as
the web build and the ANGLE builds (iPhone, Apple TV, Vision Pro) do.

--bean DIR: the XBLA art (Project Bean: GPU-skinned guards, whose bones are blended with
their bodies) from DIR, the extracted XBLA files (the main checkout's build/xbla-files),
linked into each run folder for the run only.
"""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile
import threading
from pathlib import Path

EXE = 'GoldenEyeVR.exe' if os.name == 'nt' else 'GoldenEyeVR'   # the Linux build has no .exe
W, H = 960, 540
HZ = 144
FRAMES = 96
ACTIVE = 4.0   # the blended area's mean change (grey levels) over a game frame that counts as moving

# Each title START waits for its screen ("wait after menu=N", port/tests/test_boot_straight.py
# title_starts): the intros go by frames, and on a busy computer a press went to the one before.
# the menus to Dam (Agent) on one screen, past the intro; armed guards are put in front
# of Bond (FILES, below), and two shots stir them
SCRIPT = """0 axis leftx 0 1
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
46000 shot standing
46200 axis righttrigger 1 150
46700 axis righttrigger 1 150
47000 burst stirred {frames}
50500 burst falling {long}
54000 burst boom {frames}
55600 axis righty 1 450
56300 axis righttrigger 1 80
56500 axis righttrigger 1 80
56600 burst firing {frames}
56700 axis righttrigger 1 80
56900 axis righttrigger 1 80
57100 axis righttrigger 1 80
57300 axis righttrigger 1 80
57500 axis righttrigger 1 80
58500 shot end
59500 quit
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
    (53.6, 'gevr_cheat.txt', 'boom2'),  # two grenade blasts ahead: fire, smoke, debris (the third burst's)
]


# couch co-op of two on Dam (Agent), as tools/gevr_split_playtest.py plays it; then both
# players turn (player 1 right, player 2 left), then back away (from the walls they
# face) turning the other way
SPLIT_SCRIPT = """0 axis leftx 0 1
0 axis2 leftx 0 1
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
16000 pad dpdown 60
17000 pad a 100
20000 pad dpdown 60
22000 pad a 100
25000 pad2 a 100
27000 pad start 100
30000 pad a 100
33000 pad a 100
36000 pad a 100
39000 pad start 100
51000 pad start 100
58000 shot both_playing
60000 axis rightx 0.45 3500
60000 axis2 rightx -0.45 3500
61000 burst turning {frames}
64500 axis lefty 1 4000
64500 axis2 lefty 1 4000
64500 axis rightx -0.3 4000
64500 axis2 rightx 0.3 4000
65500 burst walking {frames}
70000 quit
"""


def log(msg):
    print(msg, flush=True)


def bean_link(folder):
    return Path(folder) / 'texture-packs' / 'ge007-bean' / 'files'


def bean_unlink(folder):
    """the XBLA files' link out of a run folder (never followed into the files)"""
    link = bean_link(folder)
    if os.path.lexists(link) or link.is_dir():
        if os.name == 'nt':
            subprocess.run(['cmd', '/c', 'rmdir', str(link)], check=True)
        else:
            os.unlink(link)


def run_copy(exe_dir, rom, folder, env_extra, timeout=120, split=False, bean=None):
    folder = Path(folder)
    if folder.exists():
        bean_unlink(folder)
        shutil.rmtree(folder)
    (folder / 'data').mkdir(parents=True)
    shutil.copy2(exe_dir / EXE, folder / EXE)
    for dll in exe_dir.glob('*.dll'):
        shutil.copy2(dll, folder / dll.name)
    shutil.copy2(rom, folder / 'data' / 'ge.z64')
    # a hidden window's swap does not wait for the screen (Auto measures ~70 fps and steps
    # down to 60): the frame timer paces it at the screen's rate instead
    (folder / 'goldeneye.ini').write_text(f'[Video]\nDefaultWidth={W}\nDefaultHeight={H}\nDefaultFullscreen=0\nVSync=0\n')
    (folder / 'goldeneye-vr.ini').write_text(f'[VR]\nFrameRate={HZ}\n' + ('XblaVisualsMode=1\n' if bean else ''))
    if bean:
        bean_link(folder).parent.mkdir(parents=True)
        if os.name == 'nt':
            subprocess.run(['cmd', '/c', 'mklink', '/J', str(bean_link(folder)), str(Path(bean).resolve())],
                           check=True, stdout=subprocess.DEVNULL)
        else:
            os.symlink(Path(bean).resolve(), bean_link(folder))
    (folder / 'script.txt').write_text((SPLIT_SCRIPT if split else SCRIPT).format(frames=FRAMES, long=FRAMES * 2))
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
        timers = [threading.Timer(at, lambda n=name, t=text: (folder / n).write_text(t + '\n'))
                  for at, name, text in ([] if split else FILES)]
        for t in timers:
            t.start()
        try:
            code = p.wait(timeout=timeout)
        except subprocess.TimeoutExpired:
            p.kill()
            code = 'timeout'
        for t in timers:
            t.cancel()
    bean_unlink(folder)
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
                     'slots': int(f[4]), 'matched': int(f[5]), 'moving': int(f[6]), 'shown': int(f[7]),
                     'draws': int(f[8]) if len(f) > 8 else None})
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


def exact_repeats(frames, rows, among=None):
    """frames between ticks identical to the frame before (the control's: only the camera,
    which stands still, moves between ticks); among: only these frames"""
    import numpy as np
    keep = keep_box(frames[0].shape)
    return sum(1 for i in range(1, len(frames))
               if rows[i]['redraw'] and (among is None or i in among)
               and np.array_equal(frames[i][keep], frames[i - 1][keep]))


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
    # exact repeats while something moves (a burst whose motion ends early stands still
    # after it, rightly)
    out['exact_active'] = exact_repeats(frames, rows, active)
    # a snap is a step far larger than the time it shows passing allows: the steps per
    # millisecond of the timeline each frame shows (the presents come unevenly here, and a
    # game frame takes longer to draw than a frame between, so not per present), against
    # the frames around it: what moves speeds up and slows down over a burst (guards
    # stirring, then standing), a snap is a step its neighbours do not take, nor the
    # step before it (motion that stops after speeding up leaves still frames around
    # its last step: the median alone took that for a snap)
    rates = {i: steps[i - 1] / max((rows[i]['shown'] - rows[i - 1]['shown']) / 1000.0, 0.5) for i in judged}
    biggest = biggest_between = 0.0
    for i, rate in rates.items():
        near = [v for j, v in rates.items() if j != i and abs(j - i) <= 6]
        local = float(np.median(near)) if near else rate
        local = max(local, rates.get(i - 1, 0.0))
        if local > 0:
            biggest = max(biggest, rate / local)
            if rows[i]['redraw']:
                biggest_between = max(biggest_between, rate / local)
    out['biggest'] = biggest
    out['biggest_between'] = biggest_between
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
    ap.add_argument('--split', action='store_true', help='couch co-op, two views')
    ap.add_argument('--bean', help='the extracted XBLA files (build/xbla-files): Bean art')
    ap.add_argument('--staged', action='store_true', help='the staged vertex ring (web, ANGLE)')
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
    if args.bean and not (Path(args.bean) / 'original').is_dir():
        sys.exit(f'no XBLA files in {args.bean}')
    ring = {'GEVR_GL_STAGED': '1'} if args.staged else {}
    code_on = run_copy(exe_dir, args.rom, on, dict(ring), split=args.split, bean=args.bean)
    code_off = run_copy(exe_dir, args.rom, off, {'GEVR_INTERP_OFF': '1', **ring}, split=args.split, bean=args.bean)
    check('e. no crash', code_on == 0 and code_off == 0, f'exit {code_on} / control {code_off}')

    # each view on its own (split screen: player 1 above, player 2 below)
    views = [('top', 0, 2), ('bottom', 1, 2)] if args.split else [('', 0, 1)]
    for name in (('turning', 'walking') if args.split else ('stirred', 'falling', 'boom', 'firing')):
        frames, rows = burst(on, name)
        cframes, crows = burst(off, name)
        if frames is None or cframes is None:
            check(f'{name}: bursts', False, 'missing (the menus did not reach Dam?)')
            continue
        # f. the draws each frame keeps (what every replay of it issues), against the
        # control's over the same burst: tags must not keep apart draws the control joins
        draws = [r['draws'] for r in rows if r['draws'] is not None]
        cdraws = [r['draws'] for r in crows if r['draws'] is not None]
        if not draws or not cdraws:
            check(f'f. {name}: draws logged', False, 'no draws column (a build before it?)')
        elif args.split:
            # the split control never replays, so it keeps one view's draws on some
            # frames and both on others: no baseline (the join rule is the same per view)
            log(f'f. {name}: {sum(draws) / len(draws):.1f} draws a frame (both views); '
                f'the control keeps {min(cdraws)}..{max(cdraws)}, not judged')
        else:
            mean, cmean = sum(draws) / len(draws), sum(cdraws) / len(cdraws)
            check(f'f. {name}: no more draws than the control', mean <= cmean * 1.05 + 2,
                  f'{mean:.1f} a frame, control {cmean:.1f}')
        for label, part, parts in views:
            h = frames[0].shape[0]
            vf = [f[h * part // parts: h * (part + 1) // parts] for f in frames]
            cf = [f[h * part // parts: h * (part + 1) // parts] for f in cframes]
            name_v = f'{name} {label}'.strip()
            r, c = analyse(vf, rows), analyse(cf, crows)
            log(f'{name_v}: {r.get("frames")} frames, {r["redraws"]} between ticks, blended area {r["area"]} px, '
                f'{r.get("active", 0)} frames while something moves; '
                f'control {c["redraws"]} between ticks, {c["exact"]} of them repeats')
            check(f'a. {name_v}: frames between ticks drawn', r['redraws'] >= r['frames'] // 3,
                  f'{r["redraws"]} of {r["frames"]}')
            if args.split:
                check(f'b. {name_v}: the control draws nothing between ticks (split screen stays at 60)',
                      c['redraws'] == 0 or c['exact'] >= c['redraws'] * 4 // 5, f'{c["redraws"]} between ticks')
            else:
                check(f'b. {name_v}: the control repeats (only the camera moves between its ticks)',
                      c['exact'] >= c['redraws'] * 4 // 5, f'{c["exact"]} of {c["redraws"]}')
            if r.get('still'):
                check(f'{name_v}: something moves', False, f'the frames between ticks moved {r["area"]} px')
                continue
            check(f'b. {name_v}: moves on every refresh', r['repeats'] <= len(rows) // 24 and r['exact_active'] <= len(rows) // 24,
                  f'{r["repeats"]} still frames, {r["exact_active"]} exact repeats while moving')
            if name in ('boom', 'firing'):
                # new flames and sparks appear on game frames, whole: judged between ticks
                log(f'c. {name_v}: largest step {r["biggest"]:.1f}x the steps around it, at any frame')
                check(f'c. {name_v}: no snap between ticks', r['biggest_between'] < 4.0,
                      f'largest step between ticks {r["biggest_between"]:.1f}x the steps around it')
            else:
                check(f'c. {name_v}: no snap', r['biggest'] < 4.0, f'largest step {r["biggest"]:.1f}x the steps around it')
            check(f'd. {name_v}: alpha climbs', r['bad_alpha'] == 0, f'{r["bad_alpha"]} out of order')

    failed = [n for n, ok in results if not ok]
    if failed or args.keep:
        log(f'kept {work}')
    else:
        shutil.rmtree(work, ignore_errors=True)
    log('FAILED: ' + ', '.join(failed) if failed else 'all passed')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
