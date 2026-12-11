"""A spectator joining a lost Horde run sees the world as it stopped (owner 2026-12-09: "If I join
as a spectator on PC to the quest that had just died and hasn't restarted yet, the diorama spectator
view is just a black void. It draws the map after the host starts the game again... we should be
able to see it the same way"), played on two hidden PC copies.

Copy A hosts Horde (plain Facility, then Your House from the fixture scan, as test_house_horde.py),
starts the wave and takes fatal hits until every player is down (the run lost: mpmenu.c
checkGamePaused holds the world still). Copy B then joins as a spectator (the gevr_net.txt hook
"spectate 127.0.0.1"), loads the stage into that stopped world, closes the defeat's pause window
(Resume) and shoots its flat Diorama:

  - B watches, from the Diorama;
  - the shot is not a black void: the level is drawn round the dead host;
  - in Your House, the level is drawn round the house that stands in it, not the house alone.

Needs a PC build and the ROM, found as test_split_playtest.py finds them.
"""
# gevr_run_tests: hosts on the game's port
import re
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from PIL import Image

from test_boot_straight import logs, prepare
from test_house_horde import RESUME
from test_split_playtest import find_build, find_rom

ROOT = Path(__file__).resolve().parents[2]
# the pause window's Resume, bottom left (gevr_pause_widgets.h), window thousandths
CLOSE = '0 point 110 925\n500 point 113 929\n1000 click 80\n'


def lit_share(path):
    """the share of the frame's middle (past the overlay's corners and foot) that is not black"""
    img = Image.open(path).convert('RGB')
    w, h = img.size
    box = img.crop((int(w * 0.1), int(h * 0.2), int(w * 0.9), int(h * 0.85)))
    px = list(box.getdata())
    return sum(1 for p in px if max(p) > 40) / max(1, len(px))


def run(build, rom, folder, house):
    folder = Path(folder)
    host, watcher = folder / 'host', folder / 'watcher'
    cmd, env, flags = prepare(build, rom, host, '0 axis leftx 0 1\n300000 quit\n', {'gevr_net.txt': 'host horde\n'})
    (host / 'goldeneye-vr.ini').write_text(
        '[VR]\nFrameRate=60\nHordeStage=34\nHordeHouse=%d\nHouseWarned=1\nHordeStartWave=1\n' % (1 if house else 0))
    if house:
        cmd += ['--house', str(ROOT / 'port/tests/house_fixture.txt')]
    wcmd, wenv, wflags = prepare(build, rom, watcher, '0 axis leftx 0 1\n300000 quit\n')
    shot, share, wlog = watcher / 'shots' / 'dead.bmp', None, ''
    with open(host / 'out.txt', 'wb') as out, open(watcher / 'out.txt', 'wb') as wout:
        game = subprocess.Popen(cmd, cwd=host, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags)
        other = None
        start, step, at, sent, failed = time.time(), 0, 0.0, 0.0, 0
        try:
            while game.poll() is None and time.time() - start < 240:
                text = logs(host)
                if step == 0 and text.count('nethook: host failed') > failed:
                    failed = text.count('nethook: host failed')
                    time.sleep(5)
                    (host / 'gevr_net.txt').write_bytes(b'host horde\n')
                elif step == 0 and re.search(r'horde: \d+ reachable station pads', text):
                    time.sleep(2)
                    (host / 'gevr_net.txt').write_bytes(b'wave\n')
                    step = 1
                elif step == 1 and 'nethook: start wave' in text:
                    (host / 'gevr_script.txt').write_bytes(RESUME.encode())
                    step, at = 2, time.time()
                elif step == 2 and time.time() - at > 12:
                    (host / 'gevr_cheat.txt').write_bytes(b'hurt400\n')
                    step, at, sent = 3, time.time(), time.time()
                elif step == 3 and 'every player is down' not in text and time.time() - sent > 2:
                    (host / 'gevr_cheat.txt').write_bytes(b'hurt400\n')
                    sent = time.time()
                    if time.time() - at > 25:
                        break
                # the run lost: the world stopped; B joins it to watch
                elif step == 3 and 'pause window opens' in text:
                    time.sleep(2)
                    (watcher / 'gevr_net.txt').write_text('spectate 127.0.0.1\n')
                    other = subprocess.Popen(wcmd, cwd=watcher, env=wenv, stdout=wout, stderr=subprocess.STDOUT,
                                             creationflags=wflags)
                    step, at = 4, time.time()
                # the defeat's pause window opens for B too: its Resume, then the shot
                elif step == 4 and 'spectator: watching' in logs(watcher):
                    time.sleep(4)
                    (watcher / 'gevr_script.txt').write_text(CLOSE)
                    step, at = 5, time.time()
                elif step == 4 and time.time() - at > 60:
                    break
                elif step == 5 and time.time() - at > 5:
                    (watcher / 'gevr_cheat.txt').write_text('fade\n')   # the screen's fade, logged
                    (watcher / 'gevr_script.txt').write_text('0 shot dead\n')
                    step, at = 6, time.time()
                elif step == 6 and (shot.exists() or time.time() - at > 15):
                    time.sleep(1)
                    break
                time.sleep(0.5)
        finally:
            for p in (game, other):
                if p is not None:
                    p.kill()
                    p.wait()
    if shot.exists():
        share = lit_share(shot)
    return logs(host), logs(watcher), shot, share


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('SKIP: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 0
    temp = Path(tempfile.mkdtemp(prefix='gevr-horde-defeat-spec-'))
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    for house in (False, True):
        where = 'Your House' if house else 'Facility'
        hlog, wlog, shot, share = run(build, rom, temp / ('house' if house else 'plain'), house)
        check(f'{where}: the run is lost', 'every player is down: the mission has failed' in hlog)
        check(f'{where}: the spectator watches from the Diorama', 'spectator: watching, from the Diorama' in wlog)
        fade = re.findall(r'cheathook: fade [^\n]*', wlog)
        # the Diorama frames the level small on black (Your House alone: ~2% lit); the void was 0%
        check(f'{where}: the stopped world is drawn, not a black void', share is not None and share > 0.01,
              ('no shot' if share is None else f'{share:.1%} of the middle lit') + (f'; {fade[-1]}' if fade else ''))
        if house:
            # the house stands in the level (step 10): the table draws the level's floor round it
            # (owner 2026-12-09: "should it frame it like it actual sits... in the map level
            # geometry?"); the house alone on black was 2% to 6% lit, the level round it ~45%
            check('Your House: the level is drawn round the house, not the house alone',
                  share is not None and share > 0.2, 'no shot' if share is None else f'{share:.1%} of the middle lit')
    if failed:
        print('FAIL: ' + ', '.join(failed) + f' (logs and shots in {temp})')
        return 1
    shutil.rmtree(temp, ignore_errors=True)
    print('PASS: a spectator joining a lost Horde run sees the stopped world')
    return 0


if __name__ == '__main__':
    sys.exit(main())
