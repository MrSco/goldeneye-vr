"""A player put inside a guard is pushed out, then the guard is solid again (owner, 2026-12-21).

Guards are solid as on the cartridge: a player never walks into one and a guard never walks into
a player (stan.c). But a player put inside one - a spawn, a teleport, a co-op guest's copy of a
guard corrected onto him (net_coop.c) - was stuck for good: from inside every move crosses the
guard's collision diamond, and nothing but objects and doors had a way out. Now the player is
pushed out as players push out of each other (bondview2.c gevrChrBumpOut), and stan.c lets his
own moves out of the overlap through (gevrInsideObjProp), never into one.

Dam on a hidden, muted PC copy, Bond invincible, put inside the nearest guard (gevr_warp.txt
"inguard": a few units off the guard's centre, no spawn test to move him clear):

  a. the game puts him there (the hook's line) and says he is inside a guard, pushed out;
  b. he is out of the guard within OUT_S seconds, without a stick touched;
  c. no crash.

Needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM); gevr_run_tests.py gives them.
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
from test_split_playtest import find_build, find_rom  # noqa: E402

OUT_S = 6.0                                    # seconds to be out of the guard
PUT = re.compile(r'warphook: inguard chr (-?\d+) at (-?\d+) (-?\d+), Bond (-?\d+) (-?\d+) \(tick (\d+)\)')
INSIDE = re.compile(r'move: player 0 inside a guard at')
OUT = re.compile(r'move: player 0 out of the guard at (-?\d+),(-?\d+) \(tick (\d+)\)')


def play(build, rom, folder):
    folder.mkdir(parents=True)
    (folder / 'data').mkdir()
    shutil.copy2(build / sp.EXE, folder / sp.RUN_EXE)
    for dll in build.glob('*.dll'):
        shutil.copy2(dll, folder / dll.name)
    shutil.copy2(rom, folder / 'data' / 'ge.z64')
    (folder / 'goldeneye.ini').write_text(f'[Video]\nDefaultWidth={sp.W}\nDefaultHeight={sp.H}\nDefaultFullscreen=0\n')
    (folder / 'script.txt').write_text('60000 quit\n')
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
        # invincible (Dam's guards shoot), past the opening's locked hands, then into a guard
        t0 = time.time()
        while p.poll() is None and time.time() - t0 < 120 and 'cheathook' not in own():
            put('gevr_cheat.txt', 'invincible')
            time.sleep(2)
        # play begins at the opening's end (intro-mode 0 -> 4); a warp before it is undone
        while p.poll() is None and time.time() - t0 < 120 and 'intro-mode: 0 -> 4' not in own():
            time.sleep(1)
        time.sleep(3)
        while p.poll() is None and time.time() - t0 < 160 and 'warphook: inguard' not in own():
            put('gevr_warp.txt', 'inguard')
            time.sleep(3)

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
    return code, own()


def main():
    failed = []

    def check(label, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + label + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(label)

    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    root = Path(tempfile.mkdtemp(prefix='gevr-guard-bump-'))
    code, log = play(build, rom, root / 'dam')

    put = PUT.search(log)
    check('a. Bond put inside a guard', put is not None, f'exit {code}')
    after = log[put.end():] if put else ''
    check('a. ... and the game says he is inside it, pushed out', INSIDE.search(after) is not None)
    out = OUT.search(after)
    if put and out:
        seconds = (int(out.group(3)) - int(put.group(6))) / 60.0
        check(f'b. out of the guard within {OUT_S:.0f} s', seconds <= OUT_S, f'{seconds:.1f} s')
    else:
        check(f'b. out of the guard within {OUT_S:.0f} s', False, 'never out')
    check('c. no crash', code in (0, 1) and 'Fatal' not in log and 'BACKTRACE' not in log, f'exit {code}')

    if failed:
        print(f'FAIL: {len(failed)} check(s) (logs in {root})')
        return 1
    shutil.rmtree(root, ignore_errors=True)
    print('PASS')
    return 0


if __name__ == '__main__':
    sys.exit(main())
