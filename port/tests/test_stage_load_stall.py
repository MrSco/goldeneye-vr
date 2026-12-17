"""A stage load that ends with no retrace since the last tick still reaches its first frame.

The joining copy in the 0.6.3 release suite (test_mute_everyone_play, 2026-12-17) froze for good
right after lvlStageLoad: waitForNextFrame spun on osGetCount, which is the frame pump's retrace
clock plus at most 16 ms of real time inside the current frame (port/src/libultra.c). The wait does
not block, so the pump never ran, and when the last tick had taken its count late in a frame the
count could never get a frame ahead. The watchdog logged "no retrace" every 30 s, for ever.

GEVR_TEST_STALL_LOAD_WAIT=1 sets up that state on every stage load: 20 ms asleep (the 16 ms used
up), then the tick's count taken there. Before the first frame the clock is still real time, so the
boot's own load cannot hang; this boots Dam, plays 10 s (GEVR_TEST_TICKS), lets Bond die (the kill
cheat) and presses through to the folder: a load after frames, as the joining copy's lobby reload
was and checks that
the load goes on to its first frame and the game keeps drawing.
Needs a PC build (GEVR_PC_BUILD) and the ROM (GEVR_GE_ROM). About 40 seconds.
"""
import re
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from test_boot_straight import logs, prepare
from test_split_playtest import find_build, find_rom

DAM = 33
# the boot's presses, then A and START every 1.5 s from 15 s: through the death and the debrief
SCRIPT = '5000 pad start 100\n6500 pad start 100\n' + ''.join(
    f'{t} pad {b} 100\n' for t in range(15000, 60000, 1500) for b in ('a',)) + '90000 quit\n'


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    folder = Path(tempfile.mkdtemp(prefix='gevr-load-stall-'))
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    cmd, env, flags = prepare(build, rom, folder, SCRIPT,
                              env_extra={'GEVR_TEST_STALL_LOAD_WAIT': '1', 'GEVR_TEST_TICKS': '1'})
    cmd += ['--no-launcher', '--boot-stage', str(DAM)]
    game = subprocess.Popen(cmd, cwd=folder, env=env, stdout=open(folder / 'out.txt', 'wb'),
                            stderr=subprocess.STDOUT, creationflags=flags)
    played = re.compile(r'test-ticks: game (\d+)')

    def wait_for(done, secs):
        end = time.time() + secs
        while time.time() < end and game.poll() is None:
            text = logs(folder)
            if done(text) or 'watchdog: still no retrace' in text:
                return text
            time.sleep(0.5)
        return logs(folder)

    text = wait_for(lambda t: any(int(g) >= 600 for g in played.findall(t)), 60)
    games = [int(g) for g in played.findall(text)]
    check('Dam plays (game timer past 10 s)', any(g >= 600 for g in games), f'timer {max(games, default=0)}')
    stalls_before = text.count('stage: loading: test stall before the first frame')
    (folder / 'gevr_cheat.txt').write_text('kill 0 0\n')
    text = wait_for(lambda t: t.count('stage: loading: test stall before the first frame') > stalls_before
                    and t.count('stage: loading: first frame waited') >= t.count('test stall before the first frame'), 30)
    time.sleep(12)   # the watchdog speaks after 5 s without a retrace
    text = logs(folder)
    if game.poll() is None:
        game.kill()
        game.wait()

    stalls = text.count('stage: loading: test stall before the first frame')
    waited = text.count('stage: loading: first frame waited')
    went_on = text.count('frame wait: no retrace since the last tick')
    check('the stall was set up on the load after the death', stalls > stalls_before >= 1, f'{stalls} loads')
    check('the frame wait went on without a retrace', went_on >= 1, f'{went_on} times')
    check('every stalled load reached its first frame', waited >= stalls, f'{waited} of {stalls}')
    check('no retrace stall', 'watchdog: no retrace' not in text)
    if failed:
        print(f'FAIL: {len(failed)} check(s) (logs in {folder})')
        return 1
    print('PASS: a stage load with no retrace since the last tick reaches its first frame')
    return 0


if __name__ == '__main__':
    sys.exit(main())
