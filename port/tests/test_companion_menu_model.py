"""The Apple Watch's demo gets its guns from a game at its menus (owner
2026-12-06: with Demo data on, the KF7, sniper rifle and regular PP7 drew no
model; the watch then asked only a game in a level, and none was played). At
the title there is no HUD and no gather, so the title's draw (lv.c ->
gevr_companion_game.c gevrCompanionMenuDraw) takes the watch's ask, draws the
item between fast3d's capture tags, and sends it (docs/apple-watch.md).

The hidden, muted PC game left at its menus with the watch companion on and
its relay on loopback (GEVR_WATCH_RELAY); this test plays the iPhone and the
watch:

1. The game at its menus says so (idle states, once a second).
2. The demo's guns (the PP7, the KF7 Soviet, the sniper rifle) and the N64
   controller, asked for one at a time as the watch asks, each come back
   whole and textured: every part, one hash, the layout gevr_companion.h
   describes, no triangle collapsed to a point.
3. The game is still at its menus after (no level was loaded for it).

The models are written beside the game's folder (model-<item>.bin).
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
KIND_STATE, KIND_MODEL = 1, 6
MODEL_HEAD = 16   # header 8, item, part, parts, reserved, hash, size
# DemoData.swift's guns and the Controls page's controller (CompanionLink.nextDemoModel)
ASKED = ((4, 'the PP7'), (8, 'the KF7 Soviet'), (17, 'the sniper rifle'), (0x55, 'the N64 controller'))


def fail(message, folder=None):
    print('FAIL:', message)
    if folder is not None:
        tail = [l for l in logs(folder).splitlines() if 'watch' in l][-20:]
        print('\n'.join(tail))
    sys.exit(1)


def triangles(data):
    """(triangles, textured, textures, collapsed) of a model (gevr_companion.h GevrCompanionModel); raises on a bad one"""
    version, item, ntex, ngroups = data[0], data[1], data[2], data[3]
    if version != 1:
        raise ValueError(f'version {version}')
    at = 20
    for _ in range(ntex):
        w, h = data[at], data[at + 1]
        at += 4 + w * h * 2
    tris = textured = flat = 0
    for _ in range(ngroups):
        tex, count = data[at], struct.unpack_from('<H', data, at + 2)[0]
        at += 4
        verts = [struct.unpack_from('<5h4B', data, at + i * 14) for i in range(count)]
        at += count * 14
        if count % 3:
            raise ValueError(f'a group of {count} vertices')
        tris += count // 3
        if tex != 0xFF:
            if tex >= ntex:
                raise ValueError(f'a group on texture {tex} of {ntex}')
            textured += count // 3
        flat += sum(1 for i in range(0, count, 3) if verts[i][:3] == verts[i + 1][:3] == verts[i + 2][:3])
    if at != len(data):
        raise ValueError(f'{len(data) - at} bytes left over')
    return item, tris, textured, ntex, flat


relay = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
relay.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 1 << 20)
relay.bind(('127.0.0.1', 0))
relay.settimeout(0.2)
port = relay.getsockname()[1]

lock = threading.Lock()
states = []            # (time, mode)
parts = {}             # item -> {(hash, parts): {part: data}}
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
            if p[5] == KIND_STATE:
                states.append((time.monotonic(), p[8]))
            elif p[5] == KIND_MODEL:
                item, part, count = p[8], p[9], p[10]
                hash_, size = struct.unpack_from('<HH', p, 12)
                if len(p) != MODEL_HEAD + size:
                    bad.append(f'part {part}: {len(p)} bytes for {size}')
                parts.setdefault(item, {}).setdefault((hash_, count), {})[part] = p[MODEL_HEAD:]
            c = dict(press)
        relay.sendto(struct.pack('<IBBHBBBBB', MAGIC, 1, 3, 1, 80, c['seq'], c['command'], c['arg'], c['item']), addr)


def send(command, arg=0, item=0):
    with lock:
        press.update(seq=(press['seq'] + 1) & 0xFF, command=command, arg=arg, item=item)


def ask(item, seconds):
    """asked as the watch asks: again after 3 s while it has not come (CompanionLink.askModel)"""
    end = time.monotonic() + seconds
    asked = 0.0
    while time.monotonic() < end:
        if time.monotonic() - asked > 3:
            send(CMD_MODEL, 0, item)
            asked = time.monotonic()
        with lock:
            for (h, count), got in parts.get(item, {}).items():
                if len(got) == count:
                    return b''.join(got[i] for i in range(count))
        time.sleep(0.1)
    return None


build, rom = find_build(), find_rom()
if build is None or rom is None:
    fail('no PC build or no ROM')
folder = Path(tempfile.mkdtemp(prefix='gevr-companion-menu-model-'))
script = '90000 quit\n'
cmd, env, flags = prepare(build, rom, folder, script, env_extra={'GEVR_WATCH_RELAY': f'127.0.0.1:{port}'})
(folder / 'goldeneye-vr.ini').write_text('[VR]\nFrameRate=60\nWatchCompanion=1\n')
cmd += ['--no-launcher']
threading.Thread(target=phone, daemon=True).start()
started = time.monotonic()
with open(folder / 'out.txt', 'wb') as out:
    game = subprocess.Popen(cmd, cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags)
    try:
        # ---- 1. the menus, talking
        end = time.monotonic() + 40
        while time.monotonic() < end:
            with lock:
                idle = [s for s in states if s[1] == MODE_IDLE]
            if len(idle) >= 3:
                break
            time.sleep(0.1)
        else:
            fail(f'no idle states from the menus ({len(states)} states)', folder)
        with lock:
            if any(s[1] != MODE_IDLE for s in states):
                fail('a state from a level, not the menus', folder)

        # ---- 2. the demo's guns and controller
        for item, what in ASKED:
            data = ask(item, 12)
            if data is None:
                fail(f'{what} (item {item}) did not come back from the menus', folder)
            try:
                got, tris, textured, ntex, flat = triangles(data)
            except (ValueError, struct.error, IndexError) as e:
                fail(f'{what}: the model does not parse: {e}', folder)
            if got != item or tris < 20 or ntex == 0 or textured < tris // 4:
                fail(f'{what}: item {got}, {tris} triangles, {textured} textured, {ntex} textures', folder)
            if flat:
                fail(f'{what}: {flat} triangles collapsed to a point', folder)
            (folder / f'model-{item}.bin').write_bytes(data)
            print(f'{what}: item {item}, {tris} triangles ({textured} textured), {ntex} textures, {len(data)} bytes')
        if bad:
            fail(f'parts of the wrong size: {bad}', folder)

        # ---- 3. still at the menus
        t = time.monotonic()
        time.sleep(2.5)
        with lock:
            after = [s[1] for s in states if s[0] > t]
        if not after or any(m != MODE_IDLE for m in after):
            fail(f'the game left its menus: modes {sorted(set(after))}', folder)
        print('\n'.join(l for l in logs(folder).splitlines() if 'watch model:' in l))
        print(f'models in {folder}')
    finally:
        stop.set()
        if game.poll() is None:
            game.kill()
        game.wait()
        relay.close()
print('PASS')
