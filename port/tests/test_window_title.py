"""The window's title names the lobby online (GE32's "lobby - 2/8 - mode - map - starting in 10 s"),
played on the hidden PC build.

Practice with three bots on Bunker II: at the title the window says "GoldenEye VR" and its frame
rate; in the match "GoldenEye VR practice - 4/N - Normal - Bunker II" (GE32's, nothing more in play), then the frame
rate as before (tools/gevr_coop_playtest.py reads it). The log's "window: title:" lines follow
the lobby part (net_core.c netLobbyTitleText, flat_window.cpp); on Windows the window's own
title is read too. The browser tab's is tools/webtest/touch_playtest.mjs's last check.

Needs a PC build and the ROM, found as test_split_playtest.py finds them.
Nothing goes online (127.0.0.1, GEVR_TEST_LOOPBACK).
"""
import os
import re
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from test_boot_straight import logs, prepare
from test_online_folder import FIRST, TO_MULTIPLAYER, script
from test_split_playtest import find_build, find_rom

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools'))

PLAY = TO_MULTIPLAYER + [f'18500 mouse 290 {FIRST["practice"]}', f'18800 mouse 291 {FIRST["practice"] + 1}',
                         '19500 pad a 100', '22500 pad start 100', '45000 quit']
INI = '[VR]\nFrameRate=60\nMpScenario=0\nMpBotCount=3\nMpBotDifficulty=1\nMpStage=27\nMpLength=1\n'
IN_PLAY = re.compile(r'^GoldenEye VR practice - 4/\d - Normal - Bunker II($| - \d+ FPS)')


def window_title(pid):
    if os.name != 'nt':
        return None
    from gevr_coop_playtest import window_title as read
    return read(pid)


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    folder = Path(tempfile.mkdtemp(prefix='gevr-title-')) / 'host'
    cmd, env, flags = prepare(build, rom, folder, script(PLAY), {'goldeneye-vr.ini': INI})
    titles = []
    with open(folder / 'out.txt', 'wb') as out:
        p = subprocess.Popen(cmd, cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags)
        try:
            end = time.time() + 80
            while time.time() < end and p.poll() is None:
                t = window_title(p.pid)
                if t and (not titles or titles[-1] != t):
                    titles.append(t)
                time.sleep(0.25)
            code = p.wait(timeout=max(1, end - time.time()))
        except subprocess.TimeoutExpired:
            code = 'timeout'
        finally:
            if p.poll() is None:
                p.kill()
                p.wait()
    gevr = logs(folder)
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    check('Practice is played', 'round: loaded, into play' in gevr, f'exit {code}')
    logged = re.findall(r'window: title: (.+)', gevr)
    check('offline the title is the game\'s name', bool(logged) and logged[0].strip() == 'GoldenEye VR', str(logged[:3]))
    check('in the match it names the lobby: players, mode, map, where',
          any(IN_PLAY.match(t.strip()) for t in logged) and any(t.endswith(' - warmup') for t in logged), str(logged))
    if os.name == 'nt':
        check('the window\'s own title: the name and frame rate at the title',
              any(re.match(r'^GoldenEye VR - \d+ FPS', t) for t in titles), str(titles[:3]))
        check('the window\'s own title: the lobby, then the frame rate',
              any(IN_PLAY.match(t) and re.search(r' - \d+ FPS', t) for t in titles), str(titles[-3:]))
    print('PASS' if not failed else 'FAIL: ' + ', '.join(failed) + f' (log in {folder})')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
