"""The frame watchdog says where the PC game's thread stopped.

Reports #65 to #68, #70 and #71 (v0.5.34, PC): runs that stopped with nothing
in the log after their last ordinary line. The watchdog (gevr_engine_shim.c)
logged "no retrace for 5 s" on the PC too, but its stack of the game thread
was the Quest's alone (a signal handler); on Windows it named nothing.

The hidden PC build plays the title with gevr_crashtest.txt saying "hang":
at its 300th frame the game thread stops for 9 s in gevrCrashTestHang
(gfx_pc.cpp), which logs its own address. Then:

- the watchdog logs the stall at 5 s, with the game thread's stack;
- one of the stack's lines is in gevrCrashTestHang (its address on Windows,
  its name where dladdr knows it);
- the stall's end is logged ("frames again after 9 s" or so), and the game
  plays on to its script's quit.

Needs a PC build and the ROM, found as test_split_playtest.py finds them.
"""
import re
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from test_boot_straight import logs, prepare
from test_online_folder import script
from test_split_playtest import find_build, find_rom

PLAY = ['30000 quit']


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    folder = Path(tempfile.mkdtemp(prefix='gevr-watchdog-')) / 'game'
    cmd, env, flags = prepare(build, rom, folder, script(PLAY), {'gevr_crashtest.txt': 'hang\n'})
    with open(folder / 'out.txt', 'wb') as out:
        p = subprocess.Popen(cmd, cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags)
        try:
            code = p.wait(timeout=90)
        except subprocess.TimeoutExpired:
            code = 'timeout'
        finally:
            if p.poll() is None:
                p.kill()
                p.wait()
    time.sleep(0.5)
    log = logs(folder)
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    check('the hang test is armed', 'crash test armed (gevr_crashtest.txt, hang)' in log)
    at = re.search(r'hang test: the game thread stops for 9 s in gevrCrashTestHang at (?:0x)?([0-9a-fA-F]+)', log)
    check('the game thread stops in gevrCrashTestHang', bool(at))
    check('the watchdog logs the stall', 'watchdog: no retrace for 5 s' in log)
    stack = re.findall(r'watchdog stack #(\d+) (\S+)(?: \(([^)]*)\))?', log)
    check('with the game thread\'s stack', len(stack) >= 3, f'{len(stack)} lines')
    hang = int(at.group(1), 16) if at else -1
    inside = [s for s in stack
              if 'gevrCrashTestHang' in s[1]
              or (s[1].startswith('0x') and 0 <= int(s[1], 16) - hang < 0x400)]
    check('one of its lines is in gevrCrashTestHang', bool(inside),
          '; '.join(' '.join(x for x in s if x) for s in stack[:12]))
    again = re.search(r'watchdog: frames again after (\d+) s', log)
    check('the stall\'s end is logged', bool(again) and 7 <= int(again.group(1)) <= 12,
          again.group(0) if again else 'none')
    check('the game plays on to its quit', code == 0, f'exit {code}')
    if failed:
        print(f'run folder kept: {folder.parent}')
        return 1
    print('test_pc_watchdog: passed')
    return 0


if __name__ == '__main__':
    sys.exit(main())
