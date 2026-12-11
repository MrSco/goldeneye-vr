"""The boot's save check never holds the game up, and a slow one is not lost (docs/cloud-sync.md,
docs/in-game-launcher.md), played on the hidden PC build against a folder store.

v0.5.34's launcher showed a pending check, let the player go on, and offered Try again when it
timed out. The batch's boot waited about 3 s for it (an SDL_Delay loop) and then cancelled it,
though the sync gives it 8 s: a newer save that took longer to read was missed. Now the check
starts at boot, the title runs, the file select says it is checking, and the answer is the title's
notice when it comes:

  a. another device saves while this one's check is slow (6 s, GEVR_SYNC_SAVECHECK_SLOW_MS): the
     "your saves" notice comes up at the title, and the file select said it was checking;
  b. no answer in the sync's 8 s (the store slower still): the notice comes up to try again;
  c. a join tried while it looks (Join by Address to a closed port) fails back to the title: the
     check is kept through the connection attempt (only a session or a mission lets it go), and
     its answer still comes there (its time stretched: GEVR_SYNC_SAVECHECK_TIMEOUT_MS).

Needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM), and g++ for the other device
(port/tests/sync_native.cpp, as test_sync.py builds it).
"""
import os
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from test_split_playtest import find_build, find_rom
from test_boot_straight import prepare, logs
from test_mpfolder_restored import TO_ADDRESS

ROOT = Path(__file__).resolve().parents[2]
# START through the intros to the file select (menu 5), a picture there, then quit
TO_FILES = '\n'.join(['6000 pad start 100', '8000 pad start 100', '10000 pad start 100', '12000 pad start 100',
                      '14000 pad start 100', '15500 shot files', '30000 quit']) + '\n'
# START as fast as the intros take it: the file select while the check still looks
QUICKLY = '\n'.join([f'{t} pad start 80' for t in range(1500, 7600, 500)] + ['7700 shot checking', '25000 quit']) + '\n'


def build_device(temp):
    """the other device: the sync's own code, as test_sync.py builds it"""
    exe = Path(temp) / ('sync_device' + ('.exe' if os.name == 'nt' else ''))
    args = [shutil.which('g++') or 'g++', '-std=c++20', '-O1', '-Wall', '-Wno-unused-function',
            '-DGEVR_PC=1', '-DGEVR_SYNC_TEST=1', '-Iport/pc', '-Iport/include',
            'port/tests/sync_native.cpp', 'port/pc/gevr_sync_core.cpp', 'port/pc/gevr_sync.cpp', '-o', str(exe)]
    subprocess.run(args, cwd=ROOT, check=True)
    return exe


def device_push(exe, folder, store):
    env = dict(os.environ, GEVR_SYNC_DIR=str(store))
    env.pop('GEVR_SYNC_GAME_DIR', None)
    subprocess.run([str(exe), 'push', str(folder), 'quest'], env=env, check=True, capture_output=True)


def save(level):
    b = bytearray(2048)
    b[32 + 20] = level
    return bytes(b)


def play(build, rom, folder, store, slow_ms, while_checking=None, script=TO_FILES, timeout_ms=None):
    """the game against the store, its check slowed; while_checking runs once it has begun"""
    env = {'GEVR_SYNC_DIR': str(store), 'GEVR_SYNC_SAVECHECK_AGE_MS': '0', 'GEVR_SYNC_SAVECHECK_SLOW_MS': str(slow_ms)}
    if timeout_ms:
        env['GEVR_SYNC_SAVECHECK_TIMEOUT_MS'] = str(timeout_ms)
    cmd, env, flags = prepare(build, rom, folder, script, env_extra=env)
    vr = Path(folder) / 'vr_debug.txt'
    with open(Path(folder) / 'out.txt', 'wb') as out:
        game = subprocess.Popen(cmd, cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags)
        try:
            began = None
            deadline = time.time() + 120
            while game.poll() is None and time.time() < deadline:
                text = vr.read_text(errors='replace') if vr.exists() else ''
                if began is None and "notice: checking your other devices' saves" in text:
                    began = time.time()
                    if while_checking:
                        while_checking()
                time.sleep(0.1)
            if game.poll() is None:
                game.kill()
        finally:
            if game.poll() is None:
                game.kill()
            game.wait()
    return logs(folder)


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('SKIP: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 0
    temp = Path(tempfile.mkdtemp(prefix='gevr-savecheck-boot-'))
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    device = build_device(temp)
    other = temp / 'quest'
    store = temp / 'store'
    other.mkdir()
    store.mkdir()
    (other / 'eeprom.bin').write_bytes(save(1))
    old = time.time() - 3600
    os.utime(other / 'eeprom.bin', (old, old))
    device_push(device, other, store)

    def other_saves():
        (other / 'eeprom.bin').write_bytes(save(2))   # now: newer than what this launch took
        device_push(device, other, store)

    log = play(build, rom, temp / 'newer', store, 6000, other_saves)
    check('a. the check begins at boot, nothing waited for', "notice: checking your other devices' saves" in log)
    check('a. a newer save read after 3 s still raises the notice', 'notice: your saves' in log
          and 'save check: eeprom.bin from' in log and 'is newer' in log)
    check('a. not let go before it answered', 'notice: the save check let go' not in log)
    log = play(build, rom, temp / 'slow', store, 11000, script=QUICKLY)
    check('b. the file select says it is checking meanwhile',
          'title: info line "Checking your other devices\' saves..."' in log)
    check('b. no answer in 8 s: the notice offers to try again', 'notice: your saves' in log
          and 'save check: eeprom.bin' not in log)
    # c. the Online folder's Join by Address, a port nobody answers on, while the check looks (40 s)
    lines = TO_ADDRESS + ['25000 pad a 100', '26000 text 127.0.0.1:27999', '27000 key Return 100', '55000 quit']
    log = play(build, rom, temp / 'join', store, 60000, script='\n'.join(lines) + '\n', timeout_ms=40000)
    vr = (temp / 'join' / 'vr_debug.txt').read_text(errors='replace')
    joined, noticed = vr.find('online: join address 127.0.0.1:27999'), vr.find('notice: your saves')
    check('c. the join was tried while the check looked', 'Connecting to 127.0.0.1:27999' in log
          and 0 <= joined and (noticed < 0 or joined < noticed), f'join at {joined}, notice at {noticed}')
    check('c. a failed connection does not let the check go', 'notice: the save check let go' not in log)
    check('c. back at the title its answer still comes (Try again)', 'notice: your saves' in log)
    if failed:
        print(f'run folders kept: {temp}')
    else:
        shutil.rmtree(temp, ignore_errors=True)
    print('FAIL' if failed else 'PASS: the save check runs beside the title, and its answer is asked when it comes')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
