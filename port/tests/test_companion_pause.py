"""The Apple Watch's press pauses a mission, and the next press carries on
(owner 2026-12-06: "tapping again doesn't unpause"). GoldenEye locks the
controls while its watch is up (bondview2.c), the same lock that keeps the
press out of cutscenes, so the second press was refused. Now a paused game
(gevr_companion_game.c gevrCompanionGamePaused) lets it through (input.c
inputCompanionStart).

The hidden, muted PC game in Dam with the watch companion on and its relay on
loopback (GEVR_WATCH_RELAY), so this test plays the iPhone: it answers every
state the way the relay does, presses once the mission is under way, waits for
the PAUSED flag, presses again and waits for it to clear, with the game still
in the mission. Needs a PC build and the ROM, found as test_split_playtest.py
finds them.
"""
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

from test_boot_straight import logs, prepare
from test_split_playtest import find_build, find_rom

MAGIC = 0x43574547
PAUSED = 1 << 5
MODE_SOLO = 1


def fail(message, folder=None):
    print('FAIL:', message)
    if folder is not None:
        tail = [l for l in logs(folder).splitlines() if 'watch' in l or 'input' in l][-20:]
        print('\n'.join(tail))
    sys.exit(1)


relay = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
relay.bind(('127.0.0.1', 0))
relay.settimeout(0.2)
port = relay.getsockname()[1]

lock = threading.Lock()
states = []            # (time, mode, flags)
press = {'seq': 0}     # the watch's press count, resent with every answer, as the relay does
stop = threading.Event()


def phone():
    while not stop.is_set():
        try:
            p, addr = relay.recvfrom(2048)
        except socket.timeout:
            continue
        except OSError:
            return
        if len(p) < 12 or struct.unpack('<I', p[:4])[0] != MAGIC or p[4] != 1:
            continue
        if p[5] == 1:
            with lock:
                states.append((time.monotonic(), p[8], p[9]))
        seq = press['seq']
        relay.sendto(struct.pack('<IBBHBBBB', MAGIC, 1, 3, 1, 80, seq, 1 if seq else 0, 0), addr)


def wait_for(what, test, seconds, since):
    """the first state after since that passes test, within seconds"""
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        with lock:
            for s in states:
                if s[0] > since and test(s):
                    return s
        time.sleep(0.05)
    return None


build, rom = find_build(), find_rom()
if build is None or rom is None:
    fail('no PC build or no ROM')
folder = Path(tempfile.mkdtemp(prefix='gevr-companion-pause-'))
# the intro skipped with the pad's START; after that only the watch presses
script = '5000 pad start 100\n6500 pad start 100\n60000 quit\n'
cmd, env, flags = prepare(build, rom, folder, script, env_extra={'GEVR_WATCH_RELAY': f'127.0.0.1:{port}'})
(folder / 'goldeneye-vr.ini').write_text('[VR]\nFrameRate=60\nWatchCompanion=1\n')
cmd += ['--no-launcher', '--boot-stage', '33']
threading.Thread(target=phone, daemon=True).start()
started = time.monotonic()
with open(folder / 'out.txt', 'wb') as out:
    game = subprocess.Popen(cmd, cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags)
    try:
        # the mission under way: two seconds of unpaused mission states, past the intro
        playing = None
        end = time.monotonic() + 40
        while time.monotonic() < end and playing is None:
            with lock:
                run = [s for s in states if s[0] - started > 10 and s[1] == MODE_SOLO and not s[2] & PAUSED]
            if len(run) >= 2 and run[-1][0] - run[0][0] >= 2:
                playing = run[-1]
            time.sleep(0.1)
        if playing is None:
            fail(f'no mission states over the relay ({len(states)} states)', folder)

        t1 = time.monotonic()
        press['seq'] = 1
        paused = wait_for('paused', lambda s: s[1] == MODE_SOLO and s[2] & PAUSED, 5, t1)
        if paused is None:
            fail('the first press did not pause the mission', folder)
        # the watch all the way up (its zoom ends some 2 s in), as a player's second tap
        # comes: the controls locked then, the case that was refused
        time.sleep(5)

        t = time.monotonic()
        press['seq'] = 2
        going = wait_for('carrying on', lambda s: s[1] == MODE_SOLO and not s[2] & PAUSED, 6, t)
        if going is None:
            with lock:
                last = states[-1] if states else None
            fail(f'the second press did not carry on (last state {last})', folder)
        time.sleep(1.5)
        with lock:
            after = [s for s in states if s[0] > going[0]]
        if not after or any(s[2] & PAUSED or s[1] != MODE_SOLO for s in after[-5:]):
            fail(f'the mission did not stay under way after the second press: {after[-5:]}', folder)
        presses = [l for l in logs(folder).splitlines() if 'watch: press' in l]
        if not any('controls locked 1' in l and '-> START' in l for l in presses):
            fail(f'the second press did not come with the watch up and the controls locked: {presses}', folder)
        print(f'paused {paused[0] - t1:.1f} s after the press, carried on {going[0] - t:.1f} s after the next; '
              f'{len(states)} states')
    finally:
        stop.set()
        if game.poll() is None:
            game.kill()
        game.wait()
        relay.close()
print('PASS')
