"""Bean's models take no floor shade, as the release draws them (#441, owner 2026-12-21).

GoldenEye shades a prop, a guard and the player's held models by the floor tile
under them (propobj.c set_color_shading_from_tile: a darker tile, a darker
model). The XBLA release draws its HD models as texel times baked vertex colour
and never shades them by the floor (DAB ge-bean.md, "The release's lighting":
ambient 1, light colour 0 on every draw, the held gun included). With the shade
on top of Bean's baked colours, Dam's server-room chairs drew charcoal where the
release's are pale blue (owner's Xenia capture). A model Bean draws now takes
none (propobj.c gevrFloorShade); the N64 look and models Bean has nothing for
(GE-X's) keep GoldenEye's.

  a. class guard (source): every draw that hands a model the floor shade (a
     colour word built from a shadecol or the player's tileColor) goes through
     gevrFloorShade/gevrPlayerFloorShade, or is listed below with why not; and
     every port tint written into a shadecol is one propobj.c knows to keep
     (a CTF flag, a force-pull glow), so a new one has to be taught there;
  b. Bean on, Dam played on the hidden PC build: the floor shade is left off
     props, guards and the held gun (the game's "bean floor shade" lines), with
     a shade there to leave off (alpha over 0), and kept on none;
  c. Bean off (the N64 look): no Bean model, so nothing is left off;
  d. no crash in either.

Needs a PC build, the ROM and Bean's files (GEVR_BEAN_FILES, or the main
checkout's build/xbla-files), found as test_bean_split_fog.py finds them.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools'))
sys.path.insert(0, str(Path(__file__).resolve().parent))
import gevr_split_playtest as sp  # noqa: E402
from gevr_testcc import link_dir, unlink_dir  # noqa: E402
from test_oddjob_hats_play import bean_files  # noqa: E402
from test_split_playtest import find_build, find_rom  # noqa: E402

GAME = ROOT / 'src' / 'game'
SERVER_ROOM = 'at 14000 -642 1700 240'   # world x y z yaw: Dam's server room, the lamp's cone and chairs
WARPS = (14, 6, 6)                        # seconds: past the opening's locked hands, then again (a first warp lands early)
SHADE = re.compile(r'bean floor shade: left off (\d+) prop, (\d+) guard and (\d+) held draws '
                   r'\(alpha up to (\d+)\), kept on (\d+), (\d+) and (\d+)')

# (file, function): draws that keep GoldenEye's floor shade on purpose
FLOOR_SHADE_KEPT = {
    ('gun.c', 'gevrGexDrawItemHand'): "GE-X's hand: Bean has no model for it",
    ('gun.c', 'gevrGexDrawOffHand'): "GE-X's hand: Bean has no model for it",
    ('bondview2.c', 'gevrRenderGexWatch'): "GE-X's watch: Bean has no model for it",
    ('gunfire.c', 'gevrMrRenderHand'): 'mixed reality: the hand lit at least 190 in the real room, not shaded',
    ('bondview2.c', 'gevrMrRenderWatchArm'): 'mixed reality: the arm lit at least 190 in the real room, not shaded',
    ('gevr_forcepull.c', 'gevrPullHeldGlow'): "the force-pull glow's gold, not a floor shade",
    ('bondview2.c', 'bondview2DebugDumpObjects'): 'a log line',
}
# files that write a port tint into a shadecol, and the propobj.c check that keeps it on a Bean model
TINT_WRITERS = {'gevr_ctf.c': 'gevrCtfIsFlag', 'gevr_forcepull.c': 'gevrPullLit'}
# GoldenEye's own shade bookkeeping (where the shade is made and eased, not drawn)
SHADE_MAKERS = {'chr.c', 'propobj.c'}


def gevr_lines(text):
    """the lines the GEVR build compiles, with each one's function (a small #ifdef GEVR reader)"""
    stack, out, func = [], [], ''
    for n, line in enumerate(text.split('\n'), 1):
        s = line.strip()
        if s.startswith('#if'):
            gevr = s in ('#ifdef GEVR', '#if defined(GEVR)') or s.startswith('#ifndef GEVR')
            on = not s.startswith('#ifndef GEVR') if gevr else True
            stack.append([gevr, on])
            continue
        if s.startswith('#else') and stack:
            if stack[-1][0]:
                stack[-1][1] = not stack[-1][1]
            continue
        if s.startswith('#elif') and stack:
            continue
        if s.startswith('#endif') and stack:
            stack.pop()
            continue
        if not all(on for _, on in stack):
            continue
        m = re.match(r'^[A-Za-z_][\w\s\*]*?\b(\w+)\s*\([^;]*$', line)
        if m and not line.startswith((' ', '\t')) and m.group(1) not in ('if', 'while', 'for', 'switch'):
            func = m.group(1)
        out.append((n, func, line))
    return out


def class_guard(check):
    loose, tints = [], []
    for path in sorted(GAME.glob('*.c')):
        text = path.read_text(encoding='utf-8', errors='replace')
        for n, func, line in gevr_lines(text):
            code = line.split('//')[0]
            # a colour word built from a floor shade: tileColor.r/.a or a shadecol's channels read into a word
            if re.search(r'tileColor\.[rgba]\b', code) or re.search(r'shadecol\.(rgba\[\d\]|[rgb])\s*<<', code):
                if path.name in SHADE_MAKERS and func in ('set_color_shading_from_tile', 'update_color_shading'):
                    continue
                if (path.name, func) not in FLOOR_SHADE_KEPT:
                    loose.append(f'{path.name}:{n} {func}')
            # a write into a shadecol outside GoldenEye's own shade code
            if re.search(r'(->|\.)shadecol(\.(rgba\[[^\]]+\]|[rgba]))?\s*=[^=]', code) and path.name not in SHADE_MAKERS:
                if path.name not in TINT_WRITERS:
                    tints.append(f'{path.name}:{n} {func}')
    check('a. every floor shade a draw takes goes through gevrFloorShade (or is listed why not)', not loose,
          ', '.join(loose[:8]))
    check('a. every port tint in a shadecol is one propobj.c keeps on a Bean model', not tints, ', '.join(tints[:8]))
    prop = (GAME / 'propobj.c').read_text(encoding='utf-8', errors='replace')
    check("a. propobj.c's prop draw asks each tint writer", all(f in prop for f in TINT_WRITERS.values()))


def play(build, rom, folder, xbla):
    folder.mkdir(parents=True)
    (folder / 'data').mkdir()
    shutil.copy2(build / sp.EXE, folder / sp.RUN_EXE)
    for dll in build.glob('*.dll'):
        shutil.copy2(dll, folder / dll.name)
    shutil.copy2(rom, folder / 'data' / 'ge.z64')
    (folder / 'goldeneye.ini').write_text(f'[Video]\nDefaultWidth={sp.W}\nDefaultHeight={sp.H}\nDefaultFullscreen=0\n')
    (folder / 'script.txt').write_text('70000 quit\n')
    link = folder / 'texture-packs' / 'ge007-bean' / 'files'
    if xbla:
        link.parent.mkdir(parents=True)
        link_dir(xbla, link)
    env = dict(os.environ)
    for k in ('GEVR_FRIENDS_URL', 'GEVR_LOBBY_URL', 'GEVR_REPORTS_URL'):
        env[k] = 'http://127.0.0.1:9'
    env['GEVR_UPDATES_URL'] = 'http://127.0.0.1:9/u'
    env['GEVR_TEST_LOOPBACK'] = '1'
    env['SDL_AUDIODRIVER'] = 'dummy'
    flags = subprocess.CREATE_NO_WINDOW if os.name == 'nt' else 0

    def put(name, text):
        tmp = folder / (name + '.tmp')
        tmp.write_text(text)
        tmp.replace(folder / name)

    def own():
        try:
            return (folder / 'gevr.log').read_text(errors='replace')
        except OSError:
            return ''

    def drive(p):
        # invincible (Dam's guards shoot), then into the server room under the lamp (#441's own spot,
        # the floor dark there): the held gun has a floor shade to leave off, as the chairs do
        t0 = time.time()
        while p.poll() is None and time.time() - t0 < 120 and 'cheathook' not in own():
            put('gevr_cheat.txt', 'invincible')
            time.sleep(2)
        for wait in WARPS:
            time.sleep(wait)
            if p.poll() is not None:
                return
            put('gevr_warp.txt', SERVER_ROOM)

    try:
        with open(folder / 'out.txt', 'wb') as out:
            p = subprocess.Popen([str(folder / sp.RUN_EXE), '--portable', '--hidden', '--no-launcher',
                                  '--boot-stage', '33', '--input-script', 'script.txt'],
                                 cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags)
            threading.Thread(target=drive, args=(p,), daemon=True).start()
            try:
                code = p.wait(timeout=200)
            except subprocess.TimeoutExpired:
                p.kill()
                code = 'timeout'
    finally:
        if xbla:
            unlink_dir(link)   # the junction only, never the player's files behind it
    log = folder / 'gevr.log'
    return code, log.read_text(errors='replace') if log.exists() else ''


def main():
    failed = []

    def check(label, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + label + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(label)

    class_guard(check)
    build, rom, xbla = find_build(), find_rom(), bean_files()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    if not xbla:
        print("FAIL: needs Bean's files (GEVR_BEAN_FILES, or the main checkout's build/xbla-files)")
        return 1
    root = Path(tempfile.mkdtemp(prefix='gevr-bean-floor-shade-'))
    results = {}
    runs = {'bean': xbla, 'n64': None}
    threads = [threading.Thread(target=lambda k=k, x=x: results.__setitem__(k, play(build, rom, root / k, x)))
               for k, x in runs.items()]
    for t in threads:
        t.start()
    for t in threads:
        t.join()

    code, own = results['bean']
    lines = [tuple(int(v) for v in m) for m in SHADE.findall(own)]
    left = [sum(x[i] for x in lines) for i in range(3)]
    kept = [sum(x[4 + i] for x in lines) for i in range(3)]
    most = max((x[3] for x in lines), default=0)
    check('b. Bean on: Dam played, into the server room', 'peak gfx' in own and 'warphook: ' in own, f'exit {code}')
    check('b. the floor shade left off props, guards and the held gun',
          all(n > 0 for n in left), f'left off {left}')
    check('b. ... where there was one to leave off', most > 0, f'alpha up to {most}')
    check('b. ... and kept on none', kept == [0, 0, 0], f'kept on {kept}')
    check('d. Bean: no crash', code in (0, 1) and 'Fatal' not in own and 'BACKTRACE' not in own, f'exit {code}')

    code, own = results['n64']
    lines = [tuple(int(v) for v in m) for m in SHADE.findall(own)]
    check('c. Bean off: Dam played', 'peak gfx' in own and 'dyn: stage 33' in own, f'exit {code}')
    check('c. the N64 look: nothing left off (no Bean model)', not any(sum(x[:3]) for x in lines),
          f'{len(lines)} lines')
    check('d. N64: no crash', code in (0, 1) and 'Fatal' not in own and 'BACKTRACE' not in own, f'exit {code}')

    if failed:
        print(f'FAIL: {len(failed)} check(s) (logs in {root})')
        return 1
    shutil.rmtree(root, ignore_errors=True)
    print('PASS')
    return 0


if __name__ == '__main__':
    sys.exit(main())
