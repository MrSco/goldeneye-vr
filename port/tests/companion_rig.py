"""The iPhone and the Apple Watch, played by a test against the hidden PC game:
the watch companion's relay on loopback (GEVR_WATCH_RELAY), every packet the
game sends taken in, and the watch's presses answered as the iPhone relays
them (docs/apple-watch.md). For the watch's play tests of the game's modes
(test_companion_spectate.py, test_companion_coop.py, test_companion_split.py).

GevrCompanionState's offsets are gevr_companion.h's (test_companion.py holds
them against the C).
"""
import os
import socket
import struct
import subprocess
import sys
import threading
import time
from pathlib import Path

from test_boot_straight import logs, prepare

MAGIC = 0x43574547
MODE_IDLE, MODE_SOLO, MODE_COOP, MODE_MP, MODE_SPECTATE = 0, 1, 2, 3, 4
DEAD, RADAR, CLOCK_LEFT, TWO_GUNS, VR, PAUSED = 1, 2, 4, 8, 16, 32
CMD_WATCH, CMD_PAGE, CMD_EQUIP, CMD_ABORT, CMD_MODEL = 1, 2, 3, 4, 5
KIND_STATE, KIND_OBJECTIVES, KIND_INVENTORY, KIND_BRIEFING, KIND_MODEL, KIND_SCORES = 1, 2, 4, 5, 6, 7
PLAYER_SELF, PLAYER_RED, PLAYER_BLUE, PLAYER_DEAD = 1, 2, 4, 8
PAGE_DOWN = 0xFF
CLOCK_AT, POINTS_AT, DEATH_EVENTS_AT = 60, 64, 74
OBJ_COUNT_AT, STAGE_AT, BLIP_COUNT_AT, BLIPS_AT, NAME_AT, DIFFICULTY_AT = 80, 81, 82, 83, 131, 151
PAGE_AT, HAND_AT = 156, 157
MODEL_HEAD = 16


def parse_state(p):
    points, kills, deaths = struct.unpack_from('<3h', p, POINTS_AT)
    count = p[BLIP_COUNT_AT]
    return {
        't': time.monotonic(), 'mode': p[8], 'flags': p[9], 'health': p[10],
        'clock': struct.unpack_from('<i', p, CLOCK_AT)[0],
        'points': points, 'kills': kills, 'deaths': deaths,
        'deathEvents': struct.unpack_from('<H', p, DEATH_EVENTS_AT)[0],
        'objectives': p[OBJ_COUNT_AT], 'stage': p[STAGE_AT],
        'blips': [struct.unpack_from('<2b4B', p, BLIPS_AT + i * 6) for i in range(min(count, 8))],
        'blipCount': count,
        'name': p[NAME_AT:NAME_AT + 20].split(b'\0')[0].decode('ascii', 'replace'),
        'difficulty': p[DIFFICULTY_AT],
        'page': p[PAGE_AT] if len(p) > PAGE_AT else PAGE_DOWN,
        'hand': p[HAND_AT] if len(p) > HAND_AT else 0,
    }


class Rig:
    """one hidden game copy and the phone and watch on its relay"""

    def __init__(self, build, rom, folder, script_text, ini, args=()):
        self.folder = Path(folder)
        self.lock = threading.Lock()
        self.states = []
        self.inventory = None          # the newest inventory's items
        self.objectives = []           # the newest objectives' texts
        self.briefings = 0
        self.scores = None             # the newest scoreboard: dicts, best first
        self.parts = {}
        self.press = {'seq': 0, 'command': 0, 'arg': 0, 'item': 0}
        self.stop = threading.Event()
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.sock.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 1 << 20)
        self.sock.bind(('127.0.0.1', 0))
        self.sock.settimeout(0.2)
        port = self.sock.getsockname()[1]
        cmd, env, flags = prepare(build, rom, self.folder, script_text,
                                  env_extra={'GEVR_WATCH_RELAY': f'127.0.0.1:{port}'})
        (self.folder / 'goldeneye-vr.ini').write_text(ini)
        threading.Thread(target=self._phone, daemon=True).start()
        self.out = open(self.folder / 'out.txt', 'wb')
        self.game = subprocess.Popen(list(cmd) + list(args), cwd=self.folder, env=env, stdout=self.out,
                                     stderr=subprocess.STDOUT, creationflags=flags)

    def _phone(self):
        while not self.stop.is_set():
            try:
                p, addr = self.sock.recvfrom(65536)
            except socket.timeout:
                continue
            except OSError:
                return
            if len(p) < 12 or struct.unpack('<I', p[:4])[0] != MAGIC or p[4] != 1:
                continue
            with self.lock:
                kind = p[5]
                if kind == KIND_STATE and len(p) > DIFFICULTY_AT:
                    self.states.append(parse_state(p))
                elif kind == KIND_OBJECTIVES:
                    # header 8, hash 2, count 1, then status 1 and text 60 each
                    self.objectives = [p[12 + i * 61:11 + (i + 1) * 61].split(b'\0')[0].decode('ascii', 'replace')
                                       for i in range(p[10])]
                elif kind == KIND_INVENTORY:
                    self.inventory = [p[11 + i * 21] for i in range(p[10])]
                elif kind == KIND_BRIEFING:
                    self.briefings += 1
                elif kind == KIND_SCORES:
                    # header 8, hash 2, count 1, then per player slot, chr, flags, 0, points, kills, deaths, name 20
                    self.scores = []
                    for i in range(min(p[10], 8)):
                        at = 11 + i * 30
                        slot, chr_, flags_ = p[at], p[at + 1], p[at + 2]
                        points, kills, deaths = struct.unpack_from('<3h', p, at + 4)
                        name = p[at + 10:at + 30].split(b'\0')[0].decode('ascii', 'replace')
                        self.scores.append({'slot': slot, 'chr': chr_, 'flags': flags_, 'points': points,
                                            'kills': kills, 'deaths': deaths, 'name': name})
                elif kind == KIND_MODEL:
                    item, part, count = p[8] | p[11] << 8, p[9], p[10]   # reserved: the ask's kind (GEVR_COMP_ASK_*)
                    hash_, size = struct.unpack_from('<HH', p, 12)
                    self.parts.setdefault(item, {}).setdefault((hash_, count), {})[part] = p[MODEL_HEAD:MODEL_HEAD + size]
                c = dict(self.press)
            self.sock.sendto(struct.pack('<IBBHBBBBB', MAGIC, 1, 3, 1, 80, c['seq'], c['command'], c['arg'], c['item']), addr)

    def send(self, command, arg=0, item=0):
        """a new press from the watch; when it was made"""
        with self.lock:
            self.press.update(seq=(self.press['seq'] + 1) & 0xFF, command=command, arg=arg, item=item)
        return time.monotonic()

    def wait_for(self, test, seconds, since=None):
        """the first state after since that passes test, within seconds"""
        since = time.monotonic() if since is None else since
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            with self.lock:
                for s in self.states:
                    if s['t'] > since and test(s):
                        return s
            time.sleep(0.05)
        return None

    def since(self, t, mode=None):
        with self.lock:
            return [s for s in self.states if s['t'] > t and (mode is None or s['mode'] == mode)]

    def steady(self, test, seconds, within):
        """a run of states passing test for seconds, within the time given; its last"""
        end = time.monotonic() + within
        start = time.monotonic()
        while time.monotonic() < end:
            run = []
            for s in self.since(start):
                run = run + [s] if test(s) else []
            if len(run) >= 2 and run[-1]['t'] - run[0]['t'] >= seconds:
                return run[-1]
            time.sleep(0.1)
        return None

    def model(self, item, seconds):
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            with self.lock:
                for (h, count), got in self.parts.get(item, {}).items():
                    if len(got) == count:
                        return b''.join(got[i] for i in range(count))
            time.sleep(0.1)
        return None

    def hook(self, name, text):
        """a hook file for the game (gevr_script.txt: pad presses now), written aside and
        renamed in; the game deletes it when read (test_photo_sync.py put)"""
        end = time.monotonic() + 10
        while (self.folder / name).exists() and time.monotonic() < end:
            time.sleep(0.1)
        tmp = self.folder / (name + '.tmp')
        tmp.write_text(text + chr(10))
        os.replace(tmp, self.folder / name)

    def log_has(self, text, seconds):
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            if text in logs(self.folder):
                return True
            time.sleep(0.2)
        return False

    def modes(self, t=0.0):
        return sorted({(s['mode'], s['flags']) for s in self.since(t)})

    def fail(self, message, words=('watch', 'practice', 'coop', 'couch')):
        print('FAIL:', message)
        tail = [l for l in logs(self.folder).splitlines() if any(w in l for w in words)][-20:]
        print('\n'.join(tail))
        print(f'logs in {self.folder}')
        self.close()
        sys.exit(1)

    def close(self):
        self.stop.set()
        if self.game.poll() is None:
            self.game.kill()
        self.game.wait()
        self.out.close()
        self.sock.close()
