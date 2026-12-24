"""Bean's fog per view in split screen (#433 review), played on the hidden PC build.

Dam's fog reaches further the further down the level a player is (the release's
environment tick, gevr_bean_world.c gevrBeanRoomFog: the player's z). The display
list plays after every view of the frame is built, so a renderer that read the
fog live took the last view's player for every screen. Each view now marks its
own (G_GEVR_BEAN_VIEW, bg.c), and the renderer logs the fog ends it played.

Couch co-op on Dam (tools/gevr_split_playtest.py's route), Bean on (the player's
own XBLA files, as test_oddjob_hats_play.py links them); one player is warped to
pad 20 (z 2478, past the release's 2782: its fog reaches 80000, the spawn's 15000):
  a. both views are marked, every frame;
  b. before the warp the two views' fog ends are the same;
  c. after it they are apart, one over three times the other (80000 / 15000);
  d. no crash.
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

WARP_AT = 66.0   # seconds after launch: in play, with views logged before it
SCRIPT = sp.TO_DAM_BEAN + '90000 quit\n'
VIEWS = re.compile(r'(\d\d:\d\d:\d\d) bean views: (\d+) this frame, fog ends (-?\d+) (-?\d+)')


def play(build, rom, folder, xbla):
    folder.mkdir(parents=True)
    (folder / 'data').mkdir()
    shutil.copy2(build / sp.EXE, folder / sp.RUN_EXE)
    for dll in build.glob('*.dll'):
        shutil.copy2(dll, folder / dll.name)
    shutil.copy2(rom, folder / 'data' / 'ge.z64')
    (folder / 'goldeneye.ini').write_text(f'[Video]\nDefaultWidth={sp.W}\nDefaultHeight={sp.H}\nDefaultFullscreen=0\n')
    (folder / 'script.txt').write_text(SCRIPT)
    link = folder / 'texture-packs' / 'ge007-bean' / 'files'
    link.parent.mkdir(parents=True)
    link_dir(xbla, link)
    env = dict(os.environ)
    for k in ('GEVR_FRIENDS_URL', 'GEVR_LOBBY_URL', 'GEVR_REPORTS_URL'):
        env[k] = 'http://127.0.0.1:9'
    env['GEVR_UPDATES_URL'] = 'http://127.0.0.1:9/u'
    env['GEVR_TEST_LOOPBACK'] = '1'
    flags = subprocess.CREATE_NO_WINDOW if os.name == 'nt' else 0
    warped = [0.0]

    def warp():
        time.sleep(WARP_AT)
        warped[0] = time.time()
        (folder / 'gevr_warp.txt').write_text('20')

    try:
        with open(folder / 'out.txt', 'wb') as out:
            p = subprocess.Popen([str(folder / sp.RUN_EXE), '--portable', '--hidden', '--no-launcher',
                                  '--input-script', 'script.txt'],
                                 cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags)
            threading.Thread(target=warp, daemon=True).start()
            try:
                code = p.wait(timeout=240)
            except subprocess.TimeoutExpired:
                p.kill()
                code = 'timeout'
    finally:
        unlink_dir(link)   # the junction only, never the player's files behind it
    return code


def main():
    build, rom, xbla = find_build(), find_rom(), bean_files()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    if not xbla:
        print("FAIL: needs Bean's files (GEVR_BEAN_FILES, or the main checkout's build/xbla-files)")
        return 1
    root = Path(tempfile.mkdtemp(prefix='gevr-bean-split-fog-'))
    folder = root / 'couch'
    code = play(build, rom, folder, xbla)
    log_path = folder / 'gevr.log'
    own = log_path.read_text(errors='replace') if log_path.exists() else ''
    failed = []

    def check(label, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + label + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(label)

    warp = re.search(r'(\d\d:\d\d:\d\d) warphook: pad 20 -> (-?\d+) (-?\d+) (-?\d+)', own)
    check('the warp to pad 20, past z 2782', warp and int(warp.group(4)) < 2782,
          warp.group(0) if warp else 'no warphook line')
    views = [(t, int(n), int(a), int(b)) for t, n, a, b in VIEWS.findall(own)]
    check('a. both views marked', views and all(n == 2 for _, n, _, _ in views), f'{len(views)} lines')
    at = warp.group(1) if warp else '99:99:99'
    before = [(a, b) for t, n, a, b in views if t < at]
    after = [(a, b) for t, n, a, b in views if t > at]
    check('b. before the warp, one fog for both', before and all(a == b and a > 0 for a, b in before), str(before[-3:]))
    apart = [(a, b) for a, b in after if a > 0 and b > 0 and max(a, b) > 3 * min(a, b)]
    check('c. after it, each its own player\'s', len(apart) >= 2, str(after[-3:]))
    check('d. no crash', code in (0, 1) and 'Fatal' not in own, f'exit {code}')
    if failed:
        print(f'FAIL: {len(failed)} check(s) (logs in {root})')
        return 1
    shutil.rmtree(root, ignore_errors=True)
    print('PASS')
    return 0


if __name__ == '__main__':
    sys.exit(main())
