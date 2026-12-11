"""The Apple Watch's pages are GoldenEye's own watch's (owner 2026-12-06): the
two turn together while the game's watch is up, the watch equips from the
inventory and aborts the mission (docs/apple-watch.md).

The hidden, muted PC game in Dam with the watch companion on and its relay on
loopback (GEVR_WATCH_RELAY), so this test plays the iPhone and the watch: it
answers every state the way the relay does, with the newest press.

1. A mission's state carries the pages' fields (194 bytes with the sound effects' hash), the game's watch
   down; the inventory (the hand's item among its lines) and the briefing
   (the title, then named sections with text) come beside it.
2. A page turn with the game's watch down is refused (logged), and turns nothing.
3. The Action Button raises the game's watch: its page (mission status) comes
   in the state; a turn from the watch turns it (controls, then briefing); the
   next press lowers it and the state says so.
4. The watch equips an inventory line: the hand's item changes to it. A line
   that holds another item now is refused (logged), and changes nothing.
5. The watch's abort ends the mission: the game goes back to its menus.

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
MODE_IDLE, MODE_SOLO = 0, 1
CMD_WATCH, CMD_PAGE, CMD_EQUIP, CMD_ABORT = 1, 2, 3, 4
DOWN = 0xFF
STATE_SIZE, PAGE_AT, HAND_AT = 194, 156, 157   # the whole state, soundsHash its last field (192)


def fail(message, folder=None):
    print('FAIL:', message)
    if folder is not None:
        tail = [l for l in logs(folder).splitlines() if 'watch' in l][-20:]
        print('\n'.join(tail))
    sys.exit(1)


relay = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
relay.bind(('127.0.0.1', 0))
relay.settimeout(0.2)
port = relay.getsockname()[1]

lock = threading.Lock()
states = []            # (time, mode, flags, size, watchPage, right hand's item)
inventory = {}         # the newest: (hash, [(line, item, name)])
briefing = {}          # the newest: [strings]
press = {'seq': 0, 'command': 0, 'arg': 0, 'item': 0}   # resent with every answer, as the relay does
stop = threading.Event()


def phone():
    while not stop.is_set():
        try:
            p, addr = relay.recvfrom(16384)
        except socket.timeout:
            continue
        except OSError:
            return
        if len(p) < 12 or struct.unpack('<I', p[:4])[0] != MAGIC or p[4] != 1:
            continue
        with lock:
            if p[5] == 1:
                page = p[PAGE_AT] if len(p) > PAGE_AT else None
                hand = p[HAND_AT] if len(p) > HAND_AT else None
                states.append((time.monotonic(), p[8], p[9], len(p), page, hand))
            elif p[5] == 4:
                lines = []
                for i in range(p[10]):
                    at = 11 + i * 21
                    lines.append((i, p[at], p[at + 1:at + 21].split(b'\0')[0].decode()))
                inventory['now'] = (struct.unpack('<H', p[8:10])[0], lines)
            elif p[5] == 5:
                size = struct.unpack('<H', p[10:12])[0]
                if len(p) != 12 + size:
                    briefing['bad'] = f'{len(p)} bytes for {size} of text'
                briefing['now'] = [s.decode() for s in p[12:12 + size].split(b'\0')]
            c = dict(press)
        relay.sendto(struct.pack('<IBBHBBBBB', MAGIC, 1, 3, 1, 80, c['seq'], c['command'], c['arg'], c['item']), addr)


def send(command, arg=0, item=0):
    with lock:
        press.update(seq=(press['seq'] + 1) & 0xFF, command=command, arg=arg, item=item)
    return time.monotonic()


def wait_for(test, seconds, since):
    """the first state after since that passes test, within seconds"""
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        with lock:
            for s in states:
                if s[0] > since and test(s):
                    return s
        time.sleep(0.05)
    return None


def last_state():
    with lock:
        return states[-1] if states else None


def log_lines(text):
    return [l for l in logs(folder).splitlines() if text in l]


build, rom = find_build(), find_rom()
if build is None or rom is None:
    fail('no PC build or no ROM')
folder = Path(tempfile.mkdtemp(prefix='gevr-companion-pages-'))
# the intro skipped with the pad's START; after that only the watch's commands
script = '5000 pad start 100\n6500 pad start 100\n90000 quit\n'
cmd, env, flags = prepare(build, rom, folder, script, env_extra={'GEVR_WATCH_RELAY': f'127.0.0.1:{port}'})
(folder / 'goldeneye-vr.ini').write_text('[VR]\nFrameRate=60\nWatchCompanion=1\n')
cmd += ['--no-launcher', '--boot-stage', '33']
threading.Thread(target=phone, daemon=True).start()
started = time.monotonic()
with open(folder / 'out.txt', 'wb') as out:
    game = subprocess.Popen(cmd, cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags)
    try:
        # ---- 1. the mission under way: two seconds of unpaused mission states, past the intro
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
        if playing[3] != STATE_SIZE or playing[4] != DOWN:
            fail(f'the mission state is {playing[3]} bytes with page {playing[4]} (want {STATE_SIZE}, the watch down)', folder)
        with lock:
            inv = inventory.get('now')
            brief = briefing.get('now')
            bad = briefing.get('bad')
        if inv is None or not inv[1]:
            fail('no inventory beside the states', folder)
        hand = playing[5]
        if hand not in [item for _, item, _ in inv[1]]:
            fail(f'the hand\'s item {hand} is not among the inventory\'s lines {inv[1]}', folder)
        if bad or brief is None or len(brief) < 3 or not brief[0] or not any(t.strip() for t in brief[2::2]):
            fail(f'the briefing did not come whole: {bad or brief}', folder)
        print(f'state {playing[3]} bytes, watch down; inventory {[n for _, _, n in inv[1]]}; '
              f'briefing "{brief[0]}" with {", ".join(brief[1::2])}')

        # ---- 2. a turn with the game's watch down: refused, nothing turns
        t = send(CMD_PAGE, 2)
        time.sleep(1.5)
        if not any("page 2 from the Apple Watch (the game's watch is down)" in l for l in log_lines('watch: page')):
            fail('a page turn with the game\'s watch down was not refused', folder)
        if wait_for(lambda s: s[4] != DOWN or s[2] & PAUSED, 0.1, t) is not None:
            fail('a page turn with the game\'s watch down raised or turned it', folder)

        # ---- 3. the game's watch up; turned from the watch both ways; down again
        t = send(CMD_WATCH)
        up = wait_for(lambda s: s[2] & PAUSED and s[4] == 0, 6, t)
        if up is None:
            fail(f'the Action Button did not raise the game\'s watch on mission status (last {last_state()})', folder)
        time.sleep(3)   # all the way up, as a player's turn comes
        for page in (2, 4):
            t = send(CMD_PAGE, page)
            turned = wait_for(lambda s, page=page: s[4] == page, 4, t)
            if turned is None:
                fail(f'a turn to page {page} from the watch did not turn the game\'s watch (last {last_state()})', folder)
            time.sleep(1.5)
        t = send(CMD_WATCH)
        down = wait_for(lambda s: s[4] == DOWN and not s[2] & PAUSED, 8, t)
        if down is None:
            fail(f'the next press did not lower the game\'s watch (last {last_state()})', folder)
        print(f'watch up on mission status {up[0] - started:.1f} s in; turned to controls and briefing; down again')
        time.sleep(1.5)

        # ---- 4. equip: another line, then a stale one
        hand = last_state()[5]
        other = next(((line, item) for line, item, _ in inv[1] if item not in (0, hand)), None)
        if other is None:
            fail(f'no other line to equip in {inv[1]}', folder)
        t = send(CMD_EQUIP, other[0], other[1])
        equipped = wait_for(lambda s: s[5] == other[1], 6, t)
        if equipped is None:
            fail(f'equipping line {other} did not change the hand ({last_state()})', folder)
        time.sleep(1.5)
        stale = next((line for line, item, _ in inv[1] if item != other[1]), None)
        t = send(CMD_EQUIP, stale, other[1])   # the line holds another item than the watch says
        time.sleep(2)
        if not any('the line holds another item now' in l for l in log_lines('watch: equip')):
            fail('a stale equip was not refused', folder)
        if last_state()[5] != other[1]:
            fail(f'a stale equip changed the hand ({last_state()})', folder)
        print(f'equipped line {other[0]} (item {other[1]}); a stale line refused')

        # ---- 5. abort: the game's menus
        t = send(CMD_ABORT)
        menus = wait_for(lambda s: s[1] == MODE_IDLE, 15, t)
        if menus is None:
            fail(f'the watch\'s abort did not end the mission (last {last_state()})', folder)
        if not log_lines('the Apple Watch aborted the mission'):
            fail('the abort was not logged', folder)
        print(f'aborted: the menus {menus[0] - t:.1f} s later')
    finally:
        stop.set()
        if game.poll() is None:
            game.kill()
        game.wait()
        relay.close()
print('PASS')
