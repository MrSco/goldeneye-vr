"""Players' photos over the match connection (docs/in-game-launcher.md step 6c,
net_core.c NET_MSG_LOBBY_PHOTO): two hidden copies of the PC game, each player's
photo on the other's screen, or not when that screen hides others' faces.
# gevr_run_tests: hosts on the game's port

Copy A hosts a deathmatch as Bond in the Custom head with a red front photo, and
hides others' faces (OthersFaces=0); copy B joins as Bond in the Custom head with a
blue front photo, others' faces shown (the default). Checked:

  a. each photo reaches the other copy, whole (the host's log: "photo: slot 1
     arrived", the joiner's: "photo: slot 0 arrived"), packed under 48 KB;
  b. in the match, the joiner standing in front of the host, facing them: the
     joiner's screen has the red photo on the host's face (its head wears photos
     5, another player's), its own blue nowhere;
  c. the host, standing in front of the joiner: its screen shows no blue, and no
     head there wears another player's photos (Others' faces: Hide);
  d. the joiner leaves: the host's copy forgets its photo ("slot 1 removed");
  e. both copies ran to the end.

The windows stay hidden and silent, and nothing goes online (GEVR_TEST_LOOPBACK=1,
the services' URLs at 127.0.0.1:9). Needs a PC build and the ROM.
"""
import math
import os
import re
import sys
import tempfile
import time
from pathlib import Path

from PIL import Image, ImageDraw

from test_catch_oddjob_sync import Copy, wait
from test_split_playtest import find_build, find_rom

INI = ('[VR]\nFrameRate=60\nMpMode=0\nMpScenario=0\nMpBotMode=0\nMpBotCount=0\nMpStage=27\nMpLength=1\n'
       'MpLobby=1\nMpWarmup=0\nMpChr=0\nMpOutfit=0\nMpHead=0\nOthersFaces={}\n')
RED, BLUE = (210, 25, 25), (25, 40, 220)
REACH = 90   # how far in front of the other player to stand (world units)


def photos(path, colour):
    """the seat's photos file: the front (left half) one colour, the side not set"""
    im = Image.new('RGBA', (256, 128), (0, 0, 0, 0))
    ImageDraw.Draw(im).rectangle((0, 0, 127, 127), fill=colour + (255,))
    path.parent.mkdir(parents=True, exist_ok=True)
    im.save(path)


def put(copy, name, text):
    """a hook file in the copy's folder, written aside and renamed in (the game deletes it when read)"""
    end = time.time() + 10
    while (copy.folder / name).exists() and time.time() < end:
        time.sleep(0.1)
    tmp = copy.folder / (name + '.tmp')
    tmp.write_text(text + '\n')
    os.replace(tmp, copy.folder / name)


def count(path, colour):
    """pixels near the colour in the middle half of the shot"""
    im = Image.open(path).convert('RGB')
    w, h = im.size
    im = im.crop((w // 4, h // 6, w * 3 // 4, h * 5 // 6))
    r0, g0, b0 = colour
    return sum(1 for r, g, b in im.get_flattened_data() if abs(r - r0) < 70 and abs(g - g0) < 70 and abs(b - b0) < 70)


def face(viewer, other_slot, name, copies):
    """the viewer stands REACH in front of the other slot's player, facing them, and shoots its window"""
    mark = len(viewer.log())
    put(viewer, 'gevr_warp.txt', f'slot {other_slot} {REACH}')
    pat = rf'warphook: slot {other_slot} at (-?[\d.]+) (-?[\d.]+) (-?[\d.]+) facing (-?[\d.]+)'
    if not wait(lambda: re.search(pat, viewer.log()[mark:]), 20, copies):
        return None
    x, y, z, theta = (float(v) for v in re.search(pat, viewer.log()[mark:]).groups())
    t = math.radians(theta)
    ahead_x, ahead_z = x - math.sin(t) * REACH, z + math.cos(t) * REACH   # ahead is (-sin, cos)
    time.sleep(1)
    put(viewer, 'gevr_warp.txt', f'at {ahead_x:.0f} {y:.0f} {ahead_z:.0f} {(theta + 180) % 360:.1f}')
    time.sleep(3)
    shot = viewer.folder / 'shots' / f'{name}.bmp'
    put(viewer, 'gevr_script.txt', f'0 shot {name}')
    wait(lambda: shot.exists(), 20, copies)
    time.sleep(1)
    return shot if shot.exists() else None


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    root = Path(tempfile.mkdtemp(prefix='gevr-photo-sync-'))
    host, player = Copy(build, rom, root / 'host'), Copy(build, rom, root / 'player')
    (root / 'host' / 'goldeneye-vr.ini').write_text(INI.format(0))
    (root / 'player' / 'goldeneye-vr.ini').write_text(INI.format(1))
    photos(root / 'host' / 'photos' / 'player1.png', RED)
    photos(root / 'player' / 'photos' / 'player1.png', BLUE)
    both = [host, player]
    failed = []
    shots = {}

    def check(label, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + label + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(label)

    try:
        host.start()
        wait(lambda: host.has('vr: session driven'), 90, [host])
        time.sleep(3)
        host.net('host deathmatch')
        check('the host hosts and opens the lobby', wait(lambda: host.has('net: Multiplayer server hosted on port')
                                                         and host.has('net: config applied: the pre-match lobby'), 90, [host]))
        player.start()
        wait(lambda: player.has('vr: session driven'), 90, both)
        time.sleep(3)
        player.net('join 127.0.0.1')
        joined = wait(lambda: player.has('Connected! Assigned local slot'), 60, both)
        check('the player joins', joined)
        if joined:
            wait(lambda: host.has('net: photo: slot 1 arrived') and player.has('net: photo: slot 0 arrived'), 30, both)
            time.sleep(5)   # the player loads the lobby
            player.net('play')
            time.sleep(2)
            host.net('start')
            wait(lambda: 'look: player 1' in host.log() and 'look: player 0' in player.log(), 120, both)
            time.sleep(6)
            shots['joiner'] = face(player, 0, 'joiner_sees_host', both)
            shots['host'] = face(host, 1, 'host_sees_joiner', both)
            put(host, 'gevr_warp.txt', 'slot 1 400')   # out of the joiner's way before it goes
            time.sleep(2)
            player.stop()
            wait(lambda: host.has('net: photo: slot 1 removed'), 40, [host])
        check('e. both copies ran to the end', host.alive())
    finally:
        for c in both:
            c.stop()

    hl, pl = host.log(), player.log()
    sizes = [int(n) for n in re.findall(r'net: photo: seat 0 \(slot \d\) packed, (\d+) bytes', hl + pl)]
    check('a. the joiner\'s photo reaches the host', 'net: photo: slot 1 arrived' in hl)
    check('a. the host\'s photo reaches the joiner', 'net: photo: slot 0 arrived' in pl)
    check('a. packed under 48 KB', len(sizes) >= 2 and all(1000 < s < 48 * 1024 for s in sizes), f'{sizes}')
    if shots.get('joiner'):
        red, blue = count(shots['joiner'], RED), count(shots['joiner'], BLUE)
        check('b. the joiner sees the host\'s red photo on their face', red > 150, f'{red} red pixels')
        check('b. ... and not its own blue', blue < 40, f'{blue} blue pixels')
    else:
        check('b. the joiner\'s shot in front of the host', False, f'log in {root}')
    check('b. a head on the joiner\'s screen wears the host\'s photos (5)',
          'photohead: a head wears photos 5 (another player\'s)' in pl)
    if shots.get('host'):
        blue = count(shots['host'], BLUE)
        check('c. the host (Others\' faces: Hide) sees no blue photo', blue < 40, f'{blue} blue pixels')
    else:
        check('c. the host\'s shot in front of the joiner', False, f'log in {root}')
    check('c. no head on the host\'s screen wears another player\'s photos', 'another player\'s' not in hl)
    check('d. the joiner gone, the host forgets its photo', 'net: photo: slot 1 removed' in hl)
    print('PASS' if not failed else f'FAIL: {len(failed)} check(s) (logs in {root})')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
