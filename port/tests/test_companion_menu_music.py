"""The Apple Watch gets GoldenEye's watch theme from a game at its menus
(owner 2026-12-11: "it really should grab everything it needs from game as
soon as its launched... not wait until iphone app starts a mission"; the
v0.6.0 watch asked only in a level, and the theme takes a minute or so to
render, so a short mission never brought it and the speaker never showed).
The menus' idle state carries the theme's hash (gevrCompanionMenuFrame), the
watch asks with it, and the title's draw renders and sends the theme as a
level's HUD does (docs/apple-watch.md).

The hidden, muted PC game left at its menus with the watch companion on and
its relay on loopback (GEVR_WATCH_RELAY); this test plays the iPhone and the
watch:

1. The game at its menus says so (idle states), with one nonzero musicHash.
2. Asked for there, the theme comes back whole (every part of one hash, the
   GEWM header, 11025 Hz, the byte count the header's samples need, and the
   state's musicHash in the header's bytes 6-7).
3. The game is still at its menus after, and its idle states kept coming
   while it rendered.

Needs a PC build and the ROM, found as test_split_playtest.py finds them.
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
MODE_IDLE = 0
CMD_MODEL = 5
MODEL_MUSIC = 0xFD
KIND_STATE, KIND_MODEL = 1, 6
MUSIC_HASH_AT = 188
MODEL_HEAD = 16


def fail(message, folder=None):
    print('FAIL:', message)
    if folder is not None:
        tail = [l for l in logs(folder).splitlines() if 'watch' in l][-20:]
        print('\n'.join(tail))
    sys.exit(1)


relay = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
relay.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 4 << 20)
relay.bind(('127.0.0.1', 0))
relay.settimeout(0.2)
port = relay.getsockname()[1]

lock = threading.Lock()
states = []            # (time, mode, musicHash)
parts = {}             # (hash, parts) -> {part: data}
bad = []
press = {'seq': 0, 'command': 0, 'arg': 0, 'item': 0}
stop = threading.Event()


def phone():
    while not stop.is_set():
        try:
            p, addr = relay.recvfrom(65536)
        except socket.timeout:
            continue
        except OSError:
            return
        if len(p) < 12 or struct.unpack('<I', p[:4])[0] != MAGIC or p[4] != 1:
            continue
        with lock:
            if p[5] == KIND_STATE and len(p) >= MUSIC_HASH_AT + 2:
                states.append((time.monotonic(), p[8], struct.unpack_from('<H', p, MUSIC_HASH_AT)[0]))
            elif p[5] == KIND_MODEL and p[8] == MODEL_MUSIC:
                part, count = p[9], p[10]
                hash_, size = struct.unpack_from('<HH', p, 12)
                if len(p) != MODEL_HEAD + size:
                    bad.append(f'part {part}: {len(p)} bytes for {size}')
                parts.setdefault((hash_, count), {})[part] = p[MODEL_HEAD:]
            c = dict(press)
        relay.sendto(struct.pack('<IBBHBBBBB', MAGIC, 1, 3, 1, 80, c['seq'], c['command'], c['arg'], c['item']), addr)


def send(command, arg=0, item=0):
    with lock:
        press.update(seq=(press['seq'] + 1) & 0xFF, command=command, arg=arg, item=item)
    return time.monotonic()


def whole():
    with lock:
        for (h, count), got in parts.items():
            if len(got) == count:
                return b''.join(got[i] for i in range(count))
    return None


build, rom = find_build(), find_rom()
if build is None or rom is None:
    fail('no PC build or no ROM')
folder = Path(tempfile.mkdtemp(prefix='gevr-companion-menu-music-'))
script = '240000 quit\n'
cmd, env, flags = prepare(build, rom, folder, script, env_extra={'GEVR_WATCH_RELAY': f'127.0.0.1:{port}'})
(folder / 'goldeneye-vr.ini').write_text('[VR]\nFrameRate=60\nWatchCompanion=1\n')
cmd += ['--no-launcher']
threading.Thread(target=phone, daemon=True).start()
started = time.monotonic()
with open(folder / 'out.txt', 'wb') as out:
    game = subprocess.Popen(cmd, cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags)
    try:
        # ---- 1. the menus' idle states, with the theme's hash
        idle = []
        end = time.monotonic() + 60
        while time.monotonic() < end:
            with lock:
                idle = [s for s in states if s[1] == MODE_IDLE and s[2] != 0]
            if len(idle) >= 3:
                break
            time.sleep(0.2)
        with lock:
            seen = sorted({(s[1], s[2]) for s in states})
        if len(idle) < 3:
            fail(f'no idle states carrying a musicHash within 60 s (mode, hash seen: {seen})', folder)
        hashes = {s[2] for s in idle}
        if len(hashes) != 1:
            fail(f'the menus\' musicHash is {sorted(hashes)}, not one hash', folder)
        menu_hash = hashes.pop()

        # ---- 2. asked for at the menus: the theme, rendered and sent
        t = send(CMD_MODEL, 0, MODEL_MUSIC)
        data = None
        end = time.monotonic() + 150
        while time.monotonic() < end and data is None:
            data = whole()
            time.sleep(0.2)
        took = time.monotonic() - t
        if data is None:
            fail(f'the music did not come within 150 s at the menus ({ {k: len(v) for k, v in parts.items()} })', folder)
        if bad:
            fail(f'parts of the wrong size: {bad}', folder)
        magic, fmt, (rate, intro, loop) = data[:4], data[4], struct.unpack_from('<III', data, 8)
        if magic != b'GEWM' or fmt != 1 or rate != 11025:
            fail(f'the music\'s header is {data[:16]!r}', folder)
        if len(data) != 24 + (intro + loop + 1) // 2 or loop < 3 * rate:
            fail(f'{len(data)} bytes for {intro} + {loop} samples', folder)
        # the file names its own theme: the watch keeps it under this, not under
        # whichever game it hears from when a late file lands
        carried = struct.unpack_from('<H', data, 6)[0]
        if carried != menu_hash:
            fail(f'the music\'s header carries hash {carried:#06x}, the state says {menu_hash:#06x}', folder)

        # ---- 3. still at the menus, and they kept talking while it rendered
        with lock:
            during = [s for s in states if t <= s[0] <= t + took]
            modes = {s[1] for s in states}
            later = {s[2] for s in states if s[0] > t}
        if modes != {MODE_IDLE}:
            fail(f'the game left its menus (modes {sorted(modes)})', folder)
        if took > 3 and len(during) < took * 0.5:
            fail(f'{len(during)} idle states in the {took:.1f} s of rendering: the menus stalled', folder)
        if later != {menu_hash}:
            fail(f'the musicHash changed to {sorted(later)}', folder)
        print('\n'.join(l for l in logs(folder).splitlines() if 'watch music:' in l))
        print(f'menus: musicHash {menu_hash:#06x}; the theme ({len(data)} bytes, {intro / rate:.2f} s intro, '
              f'{loop / rate:.2f} s loop) {took:.1f} s after the ask')
    finally:
        stop.set()
        if game.poll() is None:
            game.kill()
        game.wait()
        relay.close()
print('PASS')
