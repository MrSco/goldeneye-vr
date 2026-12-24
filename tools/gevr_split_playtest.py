"""Couch co-op split screen, played: two virtual pads in one hidden copy of the PC game (#391).
    python tools/gevr_split_playtest.py <folder with GoldenEyeVR.exe> [--rom ROM.z64] [--keep]

#391's bugs only showed with two players on one screen: one player's watch emptied
the other's world, player 2's watch read player 1's pad (it could not be moved or
closed), the watch was stretched across a half-height view, and every guard advanced
once per view (twice as fast). This plays one: the menus to Multiplayer > Co-op, both
pads join, Dam on Agent, then each player opens the watch, and checks:
  a. world: with player 1's watch up, player 2's view still draws the level, not
     just its sky, and the other way round;
  b. watch: player 2's START opens player 2's watch, its d-pad changes the page,
     and START again closes it (player 1's view never shows it);
  c. shape: the watch's health arc in a half view has the proportions it has on a
     single screen (a solo run on the same build), within 30 % (stretched, 170 % off);
  d. guards: each game tick advances every guard once, however many views draw
     it (the GEVR_TEST_TICKS hook: lv.c, chr.c);
  e. no crash;
  f. radar: in each half view the health and armour arcs are as wide for their
     height as the ring the game logs (#393: a third wider, as on a single screen);
     and its disc spans its picture evenly (it showed the whole left column and
     none of the right: a flat cut down the right side);
  g. walls: player 1's watch leaves player 2's view as it was (#399: its dial turned
     the depth test off, and player 2's level drew through its walls);
  h. text: the watch's text is as tall for its view as on a single screen (#399:
     laid out for the whole screen, twice too big in a half view);
  i. weapon: player 2 moves its watch's cursor from UNARMED one item down with one
     d-pad press, closes the watch on it (START), and holds the PP7, its body too
     (#399: a press stepped twice, and the body stayed unarmed);
  j. each player's own watch: player 2 turning its page leaves player 1's as it was;
  k. music: the watch's music plays while either watch is open and ends when the
     last one closes (#399: it played on in the level).
  l. body: player 1 stays standing in player 2's view while player 1's watch is open
     (#409: the body's ANIM_bond_watch has no root height and sank through the floor).
The window stays hidden, nothing goes online (127.0.0.1, GEVR_TEST_LOOPBACK), and the
run folders are made in a temp folder (kept with --keep or on a failure).
"""
import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

EXE = 'GoldenEyeVR.exe' if os.name == 'nt' else 'GoldenEyeVR'   # the Linux build has no .exe
# the run folder's copy: GEVR_PLAYTEST_EXE names it otherwise (a kill-by-name cleanup elsewhere)
RUN_EXE = os.environ.get('GEVR_PLAYTEST_EXE') or EXE
W, H = 1280, 720

# Each title START waits for its screen ("wait after menu=N", port/tests/test_boot_straight.py
# title_starts): the intros go by frames, and on a busy computer a press went to the one before.
# the menus to a couch co-op match of two on Dam (Agent): five STARTs past the intros,
# Multiplayer, Coop Campaign (Play: This Screen, as two devices are in), START, pad 2
# joins, START, Dam, Agent, the objectives, the briefing. Multiplayer and Coop Campaign by the
# pointer (a tap of Down goes as far as the frames take it, and a loaded machine stopped on Select
# Mission), which then waits over Dam's picture
TO_DAM = """0 axis leftx 0 1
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
14500 wait after menu=6 sched
15500 mouse 490 780
15800 mouse 491 781
17000 pad a 100
17500 wait multiplayer: folder open
18500 mouse 452 639
18800 mouse 453 640
20000 pad a 100
20500 wait folder: rows on page 8:
21000 mouse 200 250
21300 mouse 201 251
22000 pad start 100
25000 pad2 a 100
27000 pad start 100
30000 pad a 100
33000 pad a 100
36000 pad a 100
39000 pad start 100
51000 pad start 100
"""
# with the XBLA art the mode select's rows are higher up (test_online_folder.py BEAN_MULTIPLAYER)
TO_DAM_BEAN = TO_DAM.replace('mouse 490 780', 'mouse 490 479').replace('mouse 491 781', 'mouse 491 480')
COUCH = TO_DAM + """60000 shot both_playing
62000 pad start 100
65000 shot p1_watch
67000 pad start 100
70000 shot p1_closed
72000 pad2 start 100
75000 shot p2_watch
76000 pad2 dpright 80
78000 shot p2_next_page
79000 pad2 start 100
82000 shot p2_closed
84000 pad2 start 100
87000 pad2 dpright 80
89000 pad2 dpdown 40
91000 shot p2_pick
92000 pad2 start 100
98000 shot p2_armed
100000 pad start 100
102000 pad2 start 100
106000 shot both_watch
107000 pad2 dpright 80
109000 shot both_pages
110000 pad start 100
113000 pad2 start 100
119000 shot both_closed
121000 quit
"""
SOLO = """0 axis leftx 0 1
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
50000 pad start 100
53000 shot solo_watch
55000 quit
"""


def log(msg):
    print(msg, flush=True)


def run_copy(exe_dir, rom, folder, script, timeout):
    folder = Path(folder)
    if folder.exists():
        shutil.rmtree(folder)
    (folder / 'data').mkdir(parents=True)
    shutil.copy2(exe_dir / EXE, folder / RUN_EXE)
    for dll in exe_dir.glob('*.dll'):
        shutil.copy2(dll, folder / dll.name)
    shutil.copy2(rom, folder / 'data' / 'ge.z64')
    (folder / 'goldeneye.ini').write_text(f'[Video]\nDefaultWidth={W}\nDefaultHeight={H}\nDefaultFullscreen=0\n')
    (folder / 'script.txt').write_text(script)
    env = dict(os.environ)
    for k in ('GEVR_FRIENDS_URL', 'GEVR_LOBBY_URL', 'GEVR_REPORTS_URL'):
        env[k] = 'http://127.0.0.1:9'
    env['GEVR_UPDATES_URL'] = 'http://127.0.0.1:9/u'
    env['GEVR_TEST_LOOPBACK'] = '1'
    env['GEVR_TEST_TICKS'] = '1'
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


def suit_share(view):
    """the share of near-black pixels (Bond's suit) in the middle of a view, where player 1
    stands in front of player 2 (check l)"""
    W, H = view.size
    box = view.convert('RGB').crop((int(W * .35), int(H * .3), int(W * .65), H))
    px = list(box.get_flattened_data() if hasattr(box, 'get_flattened_data') else box.getdata())
    return sum(1 for r, g, b in px if max(r, g, b) < 28) / len(px)


def pane(img, which):
    """the top (player 1) or bottom (player 2) view of a two-player split"""
    w, h = img.size
    return img.crop((0, 0, w, h // 2)) if which == 1 else img.crop((0, h // 2, w, h))


def frac(img, test):
    small = img.resize((160, max(1, img.size[1] * 160 // img.size[0])))
    px = [small.getpixel((x, y)) for y in range(small.size[1]) for x in range(small.size[0])]
    return sum(1 for p in px if test(p)) / max(1, len(px))


def sky_only(img):
    """a view with no level in it: its lower half is the sky's blues, not the level's greys and browns"""
    w, h = img.size
    low = img.crop((0, h // 2, w, h))
    return frac(low, lambda p: p[2] > p[0] + 35 and p[2] > p[1] + 15) > 0.6


def green(p):
    return p[1] > p[0] + 40 and p[1] > p[2] + 40


def health_arc(p):
    """the watch's health segments, red to yellow (the armour's dark blues read less surely)"""
    r, g, b = p
    return r > 170 and b < 90 and g < 230


def text_height(img):
    """the watch's text (its bright green, not the face's dark green): its height over the view's"""
    w, h = img.size
    data = img.load()
    ys = [y for y in range(0, h, 2) for x in range(0, w, 2)
          if data[x, y][1] > 150 and data[x, y][1] > data[x, y][0] + 60 and data[x, y][1] > data[x, y][2] + 60]
    if len(ys) < 30:
        return None
    ys.sort()
    k = len(ys) // 50
    return (ys[-1 - k] - ys[k] + 1) / h


def changed(a, b):
    """the share of a view that differs between two shots"""
    from PIL import ImageChops
    return frac(ImageChops.difference(a, b).convert('L'), lambda p: p > 40)


def changed_blocks(a, b, cell=32, limit=20):
    """the share of a view's 32-pixel blocks whose mean colours differ: a view that turned a
    few pixels between the shots (a slow, busy PC) keeps its blocks, a region painted over
    changes them"""
    from PIL import Image, ImageChops
    sa = a.resize((a.size[0] // cell, a.size[1] // cell), Image.BOX)
    sb = b.resize((b.size[0] // cell, b.size[1] // cell), Image.BOX)
    return frac_all(ImageChops.difference(sa, sb), lambda p: max(p) > limit)


def frac_all(img, test):
    """frac without the resize: every pixel of an already small image"""
    w, h = img.size
    data = img.load()
    return sum(1 for y in range(h) for x in range(w) if test(data[x, y])) / max(1, w * h)


def arc_shape(img):
    """the health arc's width over its height, or None: stretched sideways it grows
    (before #391's fix a half view's was 2.7 times a single screen's)"""
    small = img.resize((img.size[0] // 2, img.size[1] // 2))
    w, h = small.size
    data = small.load()
    xs, ys = [], []
    for y in range(h):
        for x in range(w):
            if health_arc(data[x, y]):
                xs.append(x)
                ys.append(y)
    if len(xs) < 50:
        return None
    xs.sort()
    ys.sort()
    k = len(xs) // 50   # trim stray pixels
    return (xs[-1 - k] - xs[k] + 1) / (ys[-1 - k] - ys[k] + 1)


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
    work = Path(tempfile.mkdtemp(prefix='gevr-split-playtest-'))
    log(f'run folders in {work}')
    results = []

    def check(name, ok, detail=''):
        results.append((name, bool(ok)))
        log(f'{"PASS" if ok else "FAIL"} {name}{": " + detail if detail else ""}')

    couch, solo = work / 'couch', work / 'solo'
    code = run_copy(exe_dir, args.rom, couch, COUCH, 200)
    code_solo = run_copy(exe_dir, args.rom, solo, SOLO, 100)
    check('e. no crash', code == 0 and code_solo == 0, f'couch exit {code}, solo exit {code_solo}')

    names = ['both_playing', 'p1_watch', 'p1_closed', 'p2_watch', 'p2_next_page', 'p2_closed',
             'p2_pick', 'p2_armed', 'both_watch', 'both_pages', 'both_closed']
    s = {n: shot(couch, n) for n in names}
    missing = [n for n, im in s.items() if im is None]
    if missing:
        check('shots', False, 'missing ' + ', '.join(missing) + ' (the menus did not reach the match?)')
    else:
        check('a. both views draw the level', not sky_only(pane(s['both_playing'], 1)) and not sky_only(pane(s['both_playing'], 2)))
        check('a. player 1\'s watch: player 2 still sees the level', not sky_only(pane(s['p1_watch'], 2)))
        check('a. player 2\'s watch: player 1 still sees the level', not sky_only(pane(s['p2_watch'], 1)))
        g1, g2 = frac(pane(s['p1_watch'], 1), green), frac(pane(s['p1_watch'], 2), green)
        check('b. player 1\'s START: its own watch only', g1 > 0.008 and g2 < 0.002, f'green {g1:.3f} / {g2:.3f}')
        g1, g2 = frac(pane(s['p2_watch'], 1), green), frac(pane(s['p2_watch'], 2), green)
        check('b. player 2\'s START: its own watch only', g2 > 0.008 and g1 < 0.002, f'green {g1:.3f} / {g2:.3f}')
        from PIL import ImageChops
        diff = ImageChops.difference(pane(s['p2_watch'], 2), pane(s['p2_next_page'], 2)).convert('L')
        moved = frac(diff, lambda p: p > 40)
        check('b. player 2\'s d-pad moves its watch', moved > 0.02, f'{moved:.3f} of the view changed')
        g2 = frac(pane(s['p2_closed'], 2), green)
        check('b. player 2\'s START again closes it', g2 < 0.002, f'green {g2:.3f}')

        sw = shot(solo, 'solo_watch')
        r_split = arc_shape(pane(s['p1_watch'], 1))
        r_solo = arc_shape(sw) if sw is not None else None
        if r_split and r_solo:
            check('c. the watch keeps its shape in a half view', abs(r_split / r_solo - 1.0) < 0.30,
                  f'health arc width/height {r_split:.2f} split, {r_solo:.2f} solo')
        else:
            check('c. the watch keeps its shape in a half view', False, f'health arc not found (split {r_split}, solo {r_solo})')

        # by blocks, not pixels: under the full suite's load player 2's view turned a few pixels
        # between the shots, 0.023 of its pixels (the limit was 0.02) but 0.016 of its blocks;
        # without the fix 0.130 of the blocks (far rock painted over the near walls, player 1's body gone)
        moved = changed_blocks(pane(s['both_playing'], 2), pane(s['p1_watch'], 2))
        check("g. player 1's watch leaves player 2's walls solid", moved < 0.06,
              f"{moved:.3f} of player 2's view's blocks changed")
        # player 1 stands in front of player 2 at the start: with the watch open, the body plays
        # ANIM_bond_watch (#409), whose root has no height. Played as it was, the body sank through
        # the floor (0.28 of the region dark, the empty view's share; 0.47 standing, 0.52 with
        # the watch raised); g's limit, set for a busy PC's sway, let that pass (0.048-0.068)
        held, before = suit_share(pane(s['p1_watch'], 2)), suit_share(pane(s['both_playing'], 2))
        check("l. player 1 stands while their watch is open: player 2 still sees the body", held >= 0.85 * before,
              f"suit share {held:.3f} with the watch, {before:.3f} before (at least 0.85 of it)")

        t_split = text_height(pane(s['p1_watch'], 1))
        t_solo = text_height(sw) if sw is not None else None
        if t_split and t_solo:
            check("h. the watch's text fits a half view", abs(t_split / t_solo - 1.0) < 0.25,
                  f'text {t_split:.3f} of the view high split, {t_solo:.3f} solo')
        else:
            check("h. the watch's text fits a half view", False, f'text not found (split {t_split}, solo {t_solo})')

        p1_flip = changed(pane(s['both_watch'], 1), pane(s['both_pages'], 1))
        p2_flip = changed(pane(s['both_watch'], 2), pane(s['both_pages'], 2))
        check("j. player 2's page turn leaves player 1's watch", p2_flip > 0.02 and p1_flip < 0.01,
              f"player 2's view {p2_flip:.3f} changed, player 1's {p1_flip:.3f}")

    lines = (couch / 'gevr.log').read_text(encoding='utf-8', errors='replace').splitlines() if (couch / 'gevr.log').exists() else []
    ticks = [tuple(map(int, m.groups())) for m in (re.search(r'test-ticks: game (\d+) views (\d+) guard ticks (\d+) advanced (\d+)', l) for l in lines) if m]
    inmatch = [t for t in ticks if t[1] > 1 and t[2] > 0]
    if len(inmatch) < 2:
        check('d. guards advance once a tick', False, f'{len(inmatch)} split-screen samples in the log')
    else:
        # every sample covers 600 game ticks: a guard advanced once each, however many views drew it
        last = inmatch[-2:]
        ok = all(t[3] < t[2] and t[2] % t[3] == 0 and t[2] // t[3] >= 2 for t in last)
        check('d. guards advance once a tick', ok, ', '.join(f'{t[2]} ticks, {t[3]} advanced' for t in last))

    # f. the radar in a half view (#393): the health and armour arcs as wide for their height
    # as the ring the game logs, in both views (a third wider before, as on a single screen)
    ring = [m for m in (re.search(r'radar gauges: ring (\S+) x (\S+) canvas units', l) for l in lines) if m]
    if not ring or s.get('both_playing') is None:
        check('f. the radar keeps its shape in a half view', False, f'ring logged {bool(ring)}')
    else:
        want = float(ring[-1].group(1)) / float(ring[-1].group(2))
        for which in (1, 2):
            view = pane(s['both_playing'], which)
            w, h = view.size
            corner = view.crop((int(w * 0.77), 0, int(w * 0.975), int(h * 0.45)))   # the radar, clear of the scene's stripes
            xs, ys = [], []
            for y in range(corner.size[1]):
                for x in range(corner.size[0]):
                    r, g, b = corner.getpixel((x, y))
                    if (r > 150 and b < 90 and r - b > 90) or (b > r + 25 and b > g + 10 and b > 45):
                        xs.append(x)
                        ys.append(y)
            if not xs:
                check(f'f. the radar keeps its shape in a half view (player {which})', False, 'arcs not found')
                continue
            got = (max(xs) - min(xs) + 1) / (max(ys) - min(ys) + 1)
            check(f'f. the radar keeps its shape in a half view (player {which})', abs(got / want - 1.0) < 0.08,
                  f'arcs {got:.3f} wide for 1 high, the ring {want:.3f}')

    # f. the radar's disc spans its picture evenly: as much of the left column as the right
    # (it ran over texels 0..31 of 32, the right edge a flat cut down column 30)
    disc = [m for m in (re.search(r'radar disc: texels (\S+)\.\.(\S+) across', l) for l in lines) if m]
    if not disc:
        check('f. the radar disc is centred on its picture', False, 'not logged')
    else:
        lo, hi = float(disc[-1].group(1)), float(disc[-1].group(2))
        check('f. the radar disc is centred on its picture', abs(lo + hi - 32.0) < 0.1,
              f'texels {lo:.2f}..{hi:.2f} of 32')

    # i. and k.: the game's players line (GEVR_TEST_TICKS, lv.c): music, then each player's
    # right hand, what its body holds, its watch state (0 closed, 5 open)
    plays = []
    for l in lines:
        m = re.search(r'test-players: game (\d+) music (\d+)((?: p\d+ hand -?\d+ body -?\d+ watch \d+)+)', l)
        if m:
            ps = {int(a): (int(b), int(c), int(d)) for a, b, c, d in re.findall(r'p(\d+) hand (-?\d+) body (-?\d+) watch (\d+)', m.group(3))}
            plays.append((int(m.group(1)), int(m.group(2)), ps))
    p2 = [ps.get(1) for _, _, ps in plays if ps.get(1)]
    fist = any(h == 1 for h, _, _ in p2)
    end = p2[-1] if p2 else None
    check('i. player 2 picks the PP7 in its watch: hand and body hold it',
          fist and end is not None and end[0] == 5 and end[1] == 5,
          f'went unarmed {fist}, ends with hand {end[0] if end else None}, body {end[1] if end else None} (the PP7 is 5)')
    both_open = [mu for _, mu, ps in plays if len(ps) >= 2 and ps[0][2] == 5 and ps[1][2] == 5]
    last = plays[-1] if plays else None
    check('k. the watch music plays while a watch is open and ends with the last',
          bool(both_open) and all(mu == 3 for mu in both_open) and last is not None and last[1] != 3
          and all(p[2] == 0 for p in last[2].values()),
          f"music with both open {sorted(set(both_open))}, at the end {last[1] if last else None} (3 is the watch's)")

    failed = [n for n, ok in results if not ok]
    if failed or args.keep:
        log(f'run folders kept in {work}')
    else:
        shutil.rmtree(work, ignore_errors=True)
    log('FAILED: ' + ', '.join(failed) if failed else 'all checks passed')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
