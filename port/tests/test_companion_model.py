"""The Apple Watch shows an item's 3D model as GoldenEye's watch draws it
(owner 2026-12-06: "our weapons screen should show the 3d models of the guns").
The watch asks for an item (GEVR_COMP_CMD_MODEL); the game draws the model
between fast3d's capture tags at its HUD or its own watch, fast3d records the
triangles and textures instead of drawing them (gfx_pc.cpp gevr_capture_*),
and the parts come back as GEVR_COMP_MODEL packets (docs/apple-watch.md).

The hidden, muted PC game in Dam with the watch companion on and its relay on
loopback (GEVR_WATCH_RELAY), so this test plays the iPhone and the watch:

1. Playing: the hand's gun is asked for and comes back whole - every part, one
   hash, the layout gevr_companion.h describes, textured triangles - and the
   gun in the hand is the same after. So do guns Bond doesn't carry (the
   watch's demo asks for those: the PP7, the KF7, the sniper rifle).
2. The game's watch up (paused, no HUD): another item of the inventory is
   asked for and comes back from GoldenEye's own watch draw, and so do the
   Controls page's controllers: the N64 controller (ITEM_JOYPAD) and the
   Touch pair (GEVR_COMP_MODEL_TOUCH, untextured: vertex colours).
3. The ammo icons (GEVR_COMP_MODEL_AMMO | item, owner 2026-12-07: the
   Status page's line shows the icon the game's watch draws by the counts):
   the hand's gun's, the KF7's and a grenade's come back as one textured
   rectangle, the N64 picture's size (the 9mm round 8x12, the rifle round
   8x28, the grenade 16x18), its rectangle over the part the game draws (5
   texels of the rounds' 8, 14 of the grenade's 16: the rest is padding),
   its texture running up the screen (the watch crops and turns the picture
   the same way); the knife, with no ammo, sends none.
4. The game goes on: states keep coming and the watch goes down again.

The models are written beside the game's folder (model-<item>.bin) for a look.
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
PAUSED = 1 << 5
MODE_SOLO = 1
CMD_WATCH, CMD_MODEL = 1, 5
ITEM_JOYPAD, MODEL_TOUCH = 0x55, 0xFE
DEMO_GUNS = (4, 8, 17)   # ITEM_WPPK, ITEM_AK47, ITEM_SNIPERRIFLE
AMMO_ICON = 0x80         # gevr_companion.h GEVR_COMP_MODEL_AMMO
# the N64 ammo icons (image_bank.c texGetAmmoIcon): ITEM_WPPKSIL 9mm, ITEM_AK47 rifle, ITEM_GRENADE:
# the texture's size, and how many texels across of it the game's rectangle draws (the texture
# is padded: drawn whole, the 9mm round had a block beside it, owner 2026-12-07)
ICON_SIZES = {5: (8, 12, 5), 4: (8, 12, 5), 8: (8, 28, 5), 26: (16, 18, 14)}
ITEM_KNIFE = 2
KIND_STATE, KIND_INVENTORY, KIND_MODEL = 1, 4, 6
DOWN = 0xFF
PAGE_AT, HAND_AT = 156, 157
MODEL_HEAD = 16   # header 8, item, part, parts, reserved, hash, size


def fail(message, folder=None):
    print('FAIL:', message)
    if folder is not None:
        tail = [l for l in logs(folder).splitlines() if 'watch' in l][-20:]
        print('\n'.join(tail))
    sys.exit(1)


def parse_model(data):
    """the model's layout (gevr_companion.h GevrCompanionModel); raises on a bad one"""
    version, item, ntex, ngroups = data[0], data[1], data[2], data[3]
    centre = struct.unpack_from('<3f', data, 4)
    radius = struct.unpack_from('<f', data, 16)[0]
    at = 20
    textures = []
    for _ in range(ntex):
        w, h, flags = data[at], data[at + 1], data[at + 2]
        at += 4 + w * h * 2
        textures.append((w, h, flags))
    groups = []
    for _ in range(ngroups):
        tex, count = data[at], struct.unpack_from('<H', data, at + 2)[0]
        at += 4
        verts = [struct.unpack_from('<5h4B', data, at + i * 14) for i in range(count)]
        at += count * 14
        groups.append((tex, verts))
    if at != len(data):
        raise ValueError(f'{len(data) - at} bytes left over')
    return version, item, centre, radius, textures, groups


relay = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
relay.bind(('127.0.0.1', 0))
relay.settimeout(0.2)
port = relay.getsockname()[1]

lock = threading.Lock()
states = []            # (time, mode, flags, watchPage, right hand's item)
inventory = {}
parts = {}             # item -> {(hash, parts): {part: data}}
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
            if p[5] == KIND_STATE and len(p) > HAND_AT:
                states.append((time.monotonic(), p[8], p[9], p[PAGE_AT], p[HAND_AT]))
            elif p[5] == KIND_INVENTORY:
                inventory['now'] = [p[11 + i * 21] for i in range(p[10])]
            elif p[5] == KIND_MODEL:
                item, part, count = p[8], p[9], p[10]
                hash_, size = struct.unpack_from('<HH', p, 12)
                if len(p) != MODEL_HEAD + size:
                    parts.setdefault('bad', []).append(f'part {part}: {len(p)} bytes for {size}')
                parts.setdefault(item, {}).setdefault((hash_, count), {})[part] = p[MODEL_HEAD:]
            c = dict(press)
        relay.sendto(struct.pack('<IBBHBBBBB', MAGIC, 1, 3, 1, 80, c['seq'], c['command'], c['arg'], c['item']), addr)


def send(command, arg=0, item=0):
    with lock:
        press.update(seq=(press['seq'] + 1) & 0xFF, command=command, arg=arg, item=item)
    return time.monotonic()


def wait_for(test, seconds, since):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        with lock:
            for s in states:
                if s[0] > since and test(s):
                    return s
        time.sleep(0.05)
    return None


def wait_model(item, seconds):
    """the item's model, all its parts of one hash, within seconds"""
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        with lock:
            for (h, count), got in parts.get(item, {}).items():
                if len(got) == count:
                    return b''.join(got[i] for i in range(count))
        time.sleep(0.1)
    return None


def check_icon(weapon, data, what):
    """an ammo icon: one texture on one rectangle (two triangles), the N64 picture's
    size, its texture running up the screen as GoldenEye draws its icons"""
    ask = AMMO_ICON | weapon
    try:
        version, got_item, centre, radius, textures, groups = parse_model(data)
    except (ValueError, struct.error, IndexError) as e:
        fail(f"{what}: item {weapon}'s ammo icon does not parse: {e}", folder)
    if version != 1 or got_item != ask or len(textures) != 1 or len(groups) != 1 \
            or groups[0][0] != 0 or len(groups[0][1]) != 6:
        fail(f"{what}: item {weapon}'s ammo icon: item {got_item}, textures {textures}, "
             f'groups {[(t, len(v)) for t, v in groups]} (want one textured rectangle)', folder)
    w, h, _ = textures[0]
    verts = groups[0][1]   # x, y, z, u, v (1/512ths of the texture), r, g, b, a
    if weapon in ICON_SIZES:
        want_w, want_h, drawn = ICON_SIZES[weapon]
        if (w, h) != (want_w, want_h):
            fail(f"{what}: item {weapon}'s ammo icon is {w}x{h}, not the N64 picture's {want_w}x{want_h}", folder)
        across = (max(v[3] for v in verts) - min(v[3] for v in verts)) / 512 * w
        if abs(across - drawn) > 0.25:
            fail(f"{what}: item {weapon}'s ammo icon's rectangle covers {across:.2f} texels across, "
                 f'not the {drawn} the game draws', folder)
    top = max(v[1] for v in verts)
    v_top = [v[4] for v in verts if v[1] == top]
    v_bottom = [v[4] for v in verts if v[1] != top]
    if not v_top or not v_bottom or not min(v_top) > max(v_bottom):
        fail(f"{what}: item {weapon}'s ammo icon's texture does not run up the screen: {verts}", folder)
    (folder / f'icon-{weapon}.bin').write_bytes(data)
    return f"item {weapon}'s ammo icon: {w}x{h}, {len(data)} bytes"


def check_model(item, data, what, textured_model=True):
    try:
        version, got_item, centre, radius, textures, groups = parse_model(data)
    except (ValueError, struct.error, IndexError) as e:
        fail(f'{what}: item {item}\'s model does not parse: {e}', folder)
    tris = sum(len(v) for _, v in groups) // 3
    textured = sum(len(v) for t, v in groups if t != 0xFF) // 3
    if version != 1 or got_item != item:
        fail(f'{what}: model version {version}, item {got_item} (want 1, {item})', folder)
    if textured_model and (not textures or textured < tris // 4):
        fail(f'{what}: item {item}: {tris} triangles, {textured} textured, {len(textures)} textures', folder)
    if tris < 20 or not (radius > 0):
        fail(f'{what}: item {item}: {tris} triangles, {textured} textured, {len(textures)} textures, radius {radius}', folder)
    for t, v in groups:
        if len(v) % 3:
            fail(f'{what}: a group of {len(v)} vertices', folder)
        # a hidden part's collapsed triangles draw nothing and must not be sent: their point sets the bounds
        flat = sum(1 for i in range(0, len(v), 3) if v[i][:3] == v[i + 1][:3] == v[i + 2][:3])
        if flat:
            fail(f'{what}: item {item} has {flat} triangles collapsed to a point', folder)
        if t != 0xFF and t >= len(textures):
            fail(f'{what}: a group on texture {t} of {len(textures)}', folder)
    (folder / f'model-{item}.bin').write_bytes(data)
    return f'item {item}: {tris} triangles ({textured} textured), {len(textures)} textures, {len(data)} bytes'


build, rom = find_build(), find_rom()
if build is None or rom is None:
    fail('no PC build or no ROM')
folder = Path(tempfile.mkdtemp(prefix='gevr-companion-model-'))
script = '5000 pad start 100\n6500 pad start 100\n90000 quit\n'
cmd, env, flags = prepare(build, rom, folder, script, env_extra={'GEVR_WATCH_RELAY': f'127.0.0.1:{port}'})
(folder / 'goldeneye-vr.ini').write_text('[VR]\nFrameRate=60\nWatchCompanion=1\n')
cmd += ['--no-launcher', '--boot-stage', '33']
threading.Thread(target=phone, daemon=True).start()
started = time.monotonic()
with open(folder / 'out.txt', 'wb') as out:
    game = subprocess.Popen(cmd, cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags)
    try:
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

        # ---- 1. playing: the hand's gun
        hand = playing[4]
        t = send(CMD_MODEL, 0, hand)
        data = wait_model(hand, 6)
        if data is None:
            fail(f'the hand\'s gun (item {hand}) did not come back ({ {k: len(v) for k, v in parts.items()} })', folder)
        with lock:
            bad = parts.get('bad')
        if bad:
            fail(f'parts of the wrong size: {bad}', folder)
        print('playing:', check_model(hand, data, 'playing'))
        time.sleep(1)
        after = wait_for(lambda s: True, 2, time.monotonic())
        if after is None or after[4] != hand:
            fail(f'the hand holds {after and after[4]} after the capture, not {hand}', folder)
        # the watch's demo guns, none of them carried in Dam's start (DemoData.swift:
        # the PP7, the KF7 Soviet, the sniper rifle; CompanionLink.nextDemoModel)
        for item in DEMO_GUNS:
            if item == hand:
                continue
            send(CMD_MODEL, 0, item)
            data = wait_model(item, 6)
            if data is None:
                fail(f'item {item} (not carried, a demo gun) did not come back while playing', folder)
            print('not carried:', check_model(item, data, 'not carried'))
        after = wait_for(lambda s: True, 2, time.monotonic())
        if after is None or after[4] != hand:
            fail(f'the hand holds {after and after[4]} after the demo guns, not {hand}', folder)

        # ---- 2. the game's watch up: another item, from GoldenEye's own watch draw
        with lock:
            inv = list(inventory.get('now', []))
        other = next((i for i in inv if i not in (0, hand) and i != 1), None)   # 1: unarmed
        if other is None:
            fail(f'no other item in the inventory {inv}', folder)
        t = send(CMD_WATCH)
        if wait_for(lambda s: s[2] & PAUSED and s[3] != DOWN, 6, t) is None:
            fail('the Action Button did not raise the game\'s watch', folder)
        time.sleep(2.5)
        send(CMD_MODEL, 0, other)
        data = wait_model(other, 6)
        if data is None:
            fail(f'item {other} did not come back with the game\'s watch up', folder)
        print('watch up:', check_model(other, data, 'watch up'))
        for item, textured_model, what in ((ITEM_JOYPAD, True, 'the N64 controller'),
                                           (MODEL_TOUCH, False, 'the Touch pair')):
            send(CMD_MODEL, 0, item)
            data = wait_model(item, 6)
            if data is None:
                fail(f'{what} (item {item}) did not come back with the game\'s watch up', folder)
            print(f'{what}:', check_model(item, data, what, textured_model))
        with lock:
            bad = parts.get('bad')
        if bad:
            fail(f'parts of the wrong size: {bad}', folder)

        # ---- 3. the ammo icons, the game's watch still up (its draw) and then playing
        for weapon in (hand, 8):
            send(CMD_MODEL, 0, AMMO_ICON | weapon)
            data = wait_model(AMMO_ICON | weapon, 6)
            if data is None:
                fail(f"item {weapon}'s ammo icon did not come back with the game's watch up", folder)
            print('watch up:', check_icon(weapon, data, 'watch up'))

        # ---- 4. the game goes on
        t = send(CMD_WATCH)
        if wait_for(lambda s: s[3] == DOWN and not s[2] & PAUSED, 8, t) is None:
            fail('the game\'s watch did not go down after the captures', folder)
        send(CMD_MODEL, 0, AMMO_ICON | 26)
        data = wait_model(AMMO_ICON | 26, 6)
        if data is None:
            fail("the grenade's ammo icon did not come back while playing", folder)
        print('playing:', check_icon(26, data, 'playing'))
        send(CMD_MODEL, 0, AMMO_ICON | ITEM_KNIFE)
        time.sleep(3)
        if wait_model(AMMO_ICON | ITEM_KNIFE, 0.1) is not None or \
                f'item {ITEM_KNIFE} has no ammo icon' not in logs(folder):
            fail('the knife (no ammo) sent an ammo icon, or the game never said it has none', folder)
        drawn = [l for l in logs(folder).splitlines() if 'watch model:' in l]
        print('\n'.join(drawn[-6:]))
        print(f'models in {folder}')
    finally:
        stop.set()
        if game.poll() is None:
            game.kill()
        game.wait()
        relay.close()
print('PASS')
