"""A lost Horde run opens its pause window (owner 2026-12-06, solo Horde in the house: "the message
just saying i died... but no obvious way to restart or do anything to continue... i had to know
to open pause menu to get out"), played on the hidden PC build.

One player hosts Horde in the fixture house (as test_house_horde.py: HordeHouse=1, --house,
START WAVE from the gevr_net.txt hook, the setup break's window closed with Resume). Once the wave
runs, the player takes a fatal hit (the gevr_cheat.txt hook "hurt400"):

  - the player is down, with no "A TEAMMATE BESIDE YOU REVIVES YOU" (no one else plays);
  - every player down ends the run (net_coop.c netCoopReviveTick -> gevrHordeDefeat);
  - the pause window opens by itself (mpmenu.c gevrMpOptionsHordeAutoTick, once per defeat);
  - its Retry Horde (the host's, focused) starts the run again: the stage loads anew.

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

from test_boot_straight import logs, prepare
from test_house_horde import RESUME
from test_split_playtest import find_build, find_rom

ROOT = Path(__file__).resolve().parents[2]
# the pause window's Retry Horde (gevr_pause_widgets.h: 600..930 x 886..938, canvas units)
RETRY = '1000 point 760 905\n1500 point 763 911\n2000 click 80\n'


def play(build, rom, folder):
    cmd, env, flags = prepare(build, rom, folder, '0 axis leftx 0 1\n300000 quit\n', {'gevr_net.txt': 'host horde\n'})
    (Path(folder) / 'goldeneye-vr.ini').write_text(
        '[VR]\nFrameRate=60\nHordeStage=34\nHordeHouse=1\nHouseWarned=1\nHordeStartWave=1\n')
    cmd += ['--house', str(ROOT / 'port/tests/house_fixture.txt')]
    hook = Path(folder) / 'gevr_net.txt'
    with open(Path(folder) / 'out.txt', 'wb') as out:
        game = subprocess.Popen(cmd, cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags)
        start, step, at, sent, failed, loads = time.time(), 0, 0.0, 0.0, 0, 0
        try:
            while game.poll() is None and time.time() - start < 200:
                text = logs(folder)
                if step == 0 and text.count('nethook: host failed') > failed:
                    failed = text.count('nethook: host failed')
                    time.sleep(5)
                    hook.write_bytes(b'host horde\n')
                elif step == 0 and re.search(r'horde: \d+ reachable station pads', text):
                    time.sleep(2)
                    hook.write_bytes(b'wave\n')
                    step = 1
                elif step == 1 and 'nethook: start wave' in text:
                    (Path(folder) / 'gevr_script.txt').write_bytes(RESUME.encode())
                    step, at = 2, time.time()
                # the countdown ends and the wave runs: the fatal hit
                elif step == 2 and time.time() - at > 12:
                    (Path(folder) / 'gevr_cheat.txt').write_bytes(b'hurt400\n')
                    step, at, sent = 3, time.time(), time.time()
                # a hit lands only out of the last one's flash (record_damage_kills): again until down
                elif step == 3 and 'every player is down' not in text and time.time() - sent > 2:
                    (Path(folder) / 'gevr_cheat.txt').write_bytes(b'hurt400\n')
                    sent = time.time()
                    if time.time() - at > 20:
                        break
                elif step == 3 and 'pause window opens' in text:
                    time.sleep(2)
                    loads = text.count('stage: switching to')
                    (Path(folder) / 'gevr_script.txt').write_bytes(RETRY.encode())
                    step, at = 4, time.time()
                elif step == 3 and time.time() - at > 20:
                    break
                elif step == 4 and (text.count('stage: switching to') > loads or time.time() - at > 30):
                    time.sleep(3)
                    break
                time.sleep(0.5)
        finally:
            game.kill()
            game.wait()
    return logs(folder), loads


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('SKIP: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 0
    temp = Path(tempfile.mkdtemp(prefix='gevr-horde-defeat-'))
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    log, loads = play(build, rom, temp / 'run')
    check('the wave starts', 'nethook: start wave' in log)
    check('the hit lands', 'cheathook:' in log and 'hurt' in log)
    check('the run is lost: every player down', 'every player is down: the mission has failed' in log)
    check('the pause window opens by itself', "horde: defeat: slot 0's pause window opens" in log)
    check('alone, no teammate is promised', 'A TEAMMATE BESIDE YOU REVIVES YOU' not in log)
    after = log.count('stage: switching to')
    check('Retry Horde loads the run again', loads > 0 and after > loads, f'{loads} -> {after} loads')
    if failed:
        print('FAIL: ' + ', '.join(failed) + f' (logs in {temp})')
        return 1
    shutil.rmtree(temp, ignore_errors=True)
    print('PASS')
    return 0


if __name__ == '__main__':
    sys.exit(main())
