"""Online co-op, played: two hidden copies of the PC game on this computer (#377).

    python tools/gevr_coop_playtest.py <folder with GoldenEyeVR.exe> [--rom ROM.z64] [--keep]

Every check before this one runs the game's code in pieces (native tests) or
reads its source. #377's bugs (a co-op radar's empty disc, 60 fps online on a
180 Hz screen, guard guns lying apart on the two screens) only showed in a
match. This plays one: copy A hosts co-op (the Host button, through the
gevr_net.txt test hook), copy B joins it at 127.0.0.1, A's menus go to Dam
(gevr_level.txt), and the two play it while the test hooks (gevr_cheat.txt,
gevr_warp.txt, gevr_script.txt: script lines run now) drive what a player
would do. Then it checks what each player would see:

  a. both reach Dam and see each other;
  b. guard guns: three guards armed and killed, a gun knocked by a shot on the
     host and then on the client; every place the host says a gun rests, the
     client's own flight of it lands within --max-gap and its copy settles
     there, and each knock flies on the client too;
  c. the radar's dark disc: inside it under a third as bright as just outside,
     and no grey dashes (the picture's stray first row) over its top edge;
  d. the frame rate online: each window's title shows the in-between redraws
     of a fast screen (FrameRate=180), 150 frames a second or more;
  e. no crash, and no ERROR or assert line outside a short list of known ones.

The windows stay hidden (--hidden) and nothing goes online (the services'
URLs point at 127.0.0.1:9). Both run folders are made from scratch in a temp
folder (kept with --keep, or on a failure). Exit code 1 when a check fails.
"""

import argparse
import ctypes
import math
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import time
from ctypes import wintypes
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def default_rom():
    """The main checkout keeps the ROM at its root; a worktree finds it through git."""
    roots = [ROOT]
    try:
        common = subprocess.run(['git', 'rev-parse', '--git-common-dir'], cwd=ROOT, capture_output=True,
                                text=True).stdout.strip()
        if common:
            roots.append((ROOT / common).resolve().parent)
    except OSError:
        pass
    for r in roots:
        if (r / '007 - GoldenEye.z64').is_file():
            return str(r / '007 - GoldenEye.z64')
    return None


EXE = 'GoldenEyeVR.exe'
WIDTH, HEIGHT = 1280, 720
DAM = 33

# ERROR lines every run logs, and why they are harmless (e. below)
KNOWN_ERRORS = [
    # the loader tries the game's folder before data/, where the ROM is
    (r'fsFileLoad: could not find file: \./ge\.z64', 'the ROM is read from data/ after ./'),
]

GOLDENEYE_INI = f"""[Video]
DefaultWidth={WIDTH}
DefaultHeight={HEIGHT}
DefaultFullscreen=0
"""

# FrameRate=180: a fast screen's in-between redraws on any monitor (flat_window.cpp)
VR_INI = f"""[VR]
FrameRate=180
MpMode=1
MpMission={DAM}
MpDifficulty=0
PlayerName={{name}}
"""


def log(msg):
    print(msg, flush=True)


class Copy:
    """One copy of the game in its own folder, driven through its test-hook files."""

    def __init__(self, name, folder):
        self.name, self.dir = name, Path(folder)
        self.proc = None
        self.lines = []
        self._pos = 0
        self._partial = b''
        self.menu = None
        self.intro = None
        self._pressed = 0.0

    def start(self, env):
        out = open(self.dir / 'out.txt', 'wb')
        flags = subprocess.CREATE_NO_WINDOW if os.name == 'nt' else 0
        self.proc = subprocess.Popen([str(self.dir / EXE), '--portable', '--hidden', '--input-script', 'script.txt'],
                                     cwd=self.dir, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags)

    def alive(self):
        return self.proc is not None and self.proc.poll() is None

    def poll(self):
        """New lines of gevr.log; the menu and the intro's mode they say."""
        path = self.dir / 'gevr.log'
        if not path.exists():
            return
        with open(path, 'rb') as f:
            f.seek(self._pos)
            data = f.read()
        self._pos += len(data)
        data = self._partial + data
        parts = data.split(b'\n')
        self._partial = parts.pop()
        for raw in parts:
            line = raw.decode('utf-8', 'replace').rstrip('\r')
            self.lines.append(line)
            m = re.search(r'menu-pump: after menu=(-?\d+)', line)
            if m:
                self.menu = int(m.group(1))
            m = re.search(r'intro-mode: \d+ -> (\d+)', line)
            if m:
                self.intro = int(m.group(1))
            if 'stage: switching to' in line:
                self.intro = None

    def find(self, pattern, since=0):
        rx = re.compile(pattern)
        for i in range(since, len(self.lines)):
            m = rx.search(self.lines[i])
            if m:
                return m
        return None

    def findall(self, pattern, since=0):
        rx = re.compile(pattern)
        return [m for m in (rx.search(l) for l in self.lines[since:]) if m]

    def hook(self, filename, text):
        """A test-hook file, whole: written aside and renamed in, so the game never reads half."""
        tmp = self.dir / (filename + '.tmp')
        tmp.write_text(text + '\n')
        os.replace(tmp, self.dir / filename)

    def hook_free(self, filename):
        return not (self.dir / filename).exists()

    def script(self, *lines):
        """Input-script lines run now (gevr_script.txt), after any earlier ones are taken."""
        deadline = time.time() + 5
        while not self.hook_free('gevr_script.txt') and time.time() < deadline:
            time.sleep(0.05)
        self.hook('gevr_script.txt', '\n'.join(lines))

    def press(self, button, every=1.2):
        if time.time() - self._pressed >= every:
            self._pressed = time.time()
            self.script(f'0 pad {button} 120')

    def title(self):
        return window_title(self.proc.pid) if self.proc else None


def window_title(pid):
    """The title of pid's top-level window (hidden ones keep theirs)."""
    if os.name != 'nt':
        return None
    user32 = ctypes.windll.user32
    found = []

    @ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
    def each(hwnd, _):
        owner = wintypes.DWORD()
        user32.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
        if owner.value == pid:
            n = user32.GetWindowTextLengthW(hwnd)
            if n > 0:
                buf = ctypes.create_unicode_buffer(n + 1)
                user32.GetWindowTextW(hwnd, buf, n + 1)
                found.append(buf.value.replace('\u2014', '-'))   # the title's dash, for any console
        return True

    user32.EnumWindows(each, 0)
    for t in found:
        if t.startswith('GoldenEye VR'):
            return t
    return found[0] if found else None


def read_bmp(path):
    """A 24 or 32-bit BMP: (width, height, pixel(x, y) -> (r, g, b)) with y down."""
    data = Path(path).read_bytes()
    if data[:2] != b'BM':
        raise ValueError(f'{path}: not a BMP')
    offset = struct.unpack_from('<I', data, 10)[0]
    w, h, _, bpp = struct.unpack_from('<iiHH', data, 18)
    step = bpp // 8
    stride = (w * step + 3) & ~3
    bottom_up = h > 0
    h = abs(h)

    def px(x, y):
        row = (h - 1 - y) if bottom_up else y
        i = offset + row * stride + x * step
        return data[i + 2], data[i + 1], data[i]

    return w, h, px


def radar_geometry(w, h):
    """Where the radar's disc lies in a shot: its centre and half-sizes in pixels.

    src/game/radar.c display_red_blue_on_radar, one flat view: the centre at
    (view left + width - 0x29, view top + 0x1a) on the game's 320 x 240 canvas,
    the disc 0x10 either way of it. A single view is 320 x 220 from 10 down
    (viGetView*: the letterbox's bars), and the canvas fills the window."""
    sx, sy = w / 320.0, h / 240.0
    left, top, width = 0, 10, 320
    cx, cy = (left + width - 0x29) * sx, (top + 0x1a) * sy
    return cx, cy, 0x10 * sx, 0x10 * sy


def check_radar(path):
    """(ok, detail): inside the disc much darker than a ring round it, no dashes over its top."""
    w, h, px = read_bmp(path)
    cx, cy, rx, ry = radar_geometry(w, h)

    def lum(p):
        return 0.299 * p[0] + 0.587 * p[1] + 0.114 * p[2]

    inside, ring = [], []
    for y in range(int(cy - ry * 1.5), int(cy + ry * 1.5) + 1):
        for x in range(int(cx - rx * 1.5), int(cx + rx * 1.5) + 1):
            if not (0 <= x < w and 0 <= y < h):
                continue
            d = math.hypot((x - cx) / rx, (y - cy) / ry)
            ang = abs(math.degrees(math.atan2(x - cx, cy - y)))   # 0 up, 180 down
            if d < 0.75:
                inside.append(lum(px(x, y)))
            # just outside, above and below: the health and armour arcs are at the sides
            elif 1.12 < d < 1.4 and (ang < 35 or ang > 145):
                ring.append(lum(px(x, y)))
    inside.sort()
    ring.sort()
    din, dring = inside[len(inside) // 2], ring[len(ring) // 2]
    # The top edge: the disc's rectangle starts a texel row down (2acdd24a, Dab's Mod's
    # span); the picture's first row, not the disc's, drew grey dashes in the texel row
    # above it: the background darkened by the disc's black. A dash column is dark all
    # down that row against the same column just above it. The health and armour arcs
    # (coloured) are left out.
    band = range(int(round(cy - ry)), int(round(cy - ry + ry / 16)))
    dashes = 0
    for x in range(int(cx - rx * 0.75), int(cx + rx * 0.75) + 1):
        above = sorted(lum(px(x, y)) for y in range(band.start - 5, band.start))
        cells = [px(x, y) for y in band]
        if any(max(p) - min(p) > 40 for p in cells) or above[2] < 20:
            continue
        if all(lum(p) < 0.6 * above[2] for p in cells):
            dashes += 1
    detail = f'disc median {din:.0f}, ring median {dring:.0f}, dark dash columns over its top edge {dashes}'
    if dring < 15:
        return False, detail + ' (the ring is too dark to judge: face somewhere lit)'
    # Black at alpha 0xA0 leaves under 0.37 of what is behind (0.17 to 0.25 of the ring
    # measured at Dam's start); the TLUT left off (#377) made each texel's alpha its
    # palette index, a faint smear (0.41 to 0.46).
    return din < 0.33 * dring and dashes < 12, detail


TITLE_RX = re.compile(r'\((\d+) game \+ (\d+) redraw\)')


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('exe_dir', help='the folder with GoldenEyeVR.exe and its DLLs (a build folder)')
    ap.add_argument('--rom', default=os.environ.get('GEVR_GE_ROM') or default_rom(),
                    help='GoldenEye 007 (USA) .z64 (GEVR_GE_ROM, or the main checkout\'s)')
    ap.add_argument('--keep', action='store_true', help='keep the run folders (always kept on a failure)')
    ap.add_argument('--work', help='make the run folders here instead of a new temp folder')
    ap.add_argument('--timeout', type=float, default=300, help='seconds for the whole run')
    # The client flies a dropped or knocked gun from the host's throw itself, then slides
    # its copy onto the host's resting place. That flight lands 0.0 units off in most
    # runs, 1.5 to 3.0 off in some (6 of 9 runs on 2026-11-29), and up to 8.8 off with
    # the computer busy (both games at 50 fps): its ticks are not the host's. A slide of
    # some cm; the settled copy must match within 1.5 always.
    ap.add_argument('--max-gap', type=float, default=25.0,
                    help='units the client\'s own flight may land from the host\'s (default 25)')
    args = ap.parse_args()

    exe_dir = Path(args.exe_dir)
    if not (exe_dir / EXE).is_file():
        sys.exit(f'no {EXE} in {exe_dir}')
    if not args.rom or not Path(args.rom).is_file():
        sys.exit(f'no ROM at {args.rom}')
    work = Path(args.work) if args.work else Path(tempfile.mkdtemp(prefix='gevr-coop-playtest-'))
    copies = []
    for name, player in (('host', 'Host Agent'), ('client', 'Client Agent')):
        d = work / name
        if d.exists():
            shutil.rmtree(d)
        (d / 'data').mkdir(parents=True)
        shutil.copy2(exe_dir / EXE, d / EXE)
        for dll in exe_dir.glob('*.dll'):
            shutil.copy2(dll, d / dll.name)
        shutil.copy2(args.rom, d / 'data' / 'ge.z64')
        (d / 'goldeneye.ini').write_text(GOLDENEYE_INI)
        (d / 'goldeneye-vr.ini').write_text(VR_INI.format(name=player))
        # an axis at rest: the script's virtual pad is there from the start, as a player's
        (d / 'script.txt').write_text('0 axis leftx 0 1\n')
        copies.append(Copy(name, d))
    host, client = copies
    log(f'run folders in {work}')

    env = dict(os.environ)
    for k in ('GEVR_FRIENDS_URL', 'GEVR_LOBBY_URL', 'GEVR_REPORTS_URL'):
        env[k] = 'http://127.0.0.1:9'
    env['GEVR_UPDATES_URL'] = 'http://127.0.0.1:9/u'
    # every socket on 127.0.0.1 (net_core.c netTestLoopback): Windows Firewall never filters
    # the loopback, so a run's new folders raise no firewall prompt and leave no rule
    env['GEVR_TEST_LOOPBACK'] = '1'

    results = []   # (name, ok, detail)

    def check(name, ok, detail=''):
        results.append((name, bool(ok), detail))
        log(f'{"PASS" if ok else "FAIL"} {name}{": " + detail if detail else ""}')

    deadline = time.time() + args.timeout
    t0 = time.time()

    class Stop(Exception):
        pass

    def tick():
        for c in copies:
            c.poll()
            if c.proc is not None and not c.alive():
                raise Stop(f'{c.name} exited early (code {c.proc.returncode})')
        if time.time() > deadline:
            raise Stop('out of time')

    def wait(what, cond, secs, step=None):
        end = min(deadline, time.time() + secs)
        while True:
            tick()
            if cond():
                log(f'  {time.time() - t0:5.1f} s  {what}')
                return
            if step:
                step()
            if time.time() > end:
                raise Stop(f'waited {secs:.0f} s for {what}')
            time.sleep(0.1)

    def pause(secs):
        end = time.time() + secs
        while time.time() < end:
            tick()
            time.sleep(0.1)

    def menus(c):
        # the front end's attract screens and the folders, as a player's presses get through them
        if c.menu in (0, 1, 2, 3, 4, 24):
            c.press('start')
        elif c.menu == 5:
            c.press('a', every=2.0)

    # what the scenario reached: the checks below judge whatever it got to
    level_at = {}   # each copy's first log line in the level
    titles = {}     # each copy's window titles in the level
    shots = {}      # each copy's shot of its radar
    mark = {}       # each copy's first log line of the guns' part
    rest_rx = r"coop: guard (\d+)'s gun \(hand (\d)\) rests at (\S+) (\S+) (\S+)$"
    stopped = None
    try:
        # into a co-op match: A hosts, B joins (gevr_net.txt, the launcher's Host and Direct IP)
        host.start(env)
        host.hook('gevr_net.txt', 'host coop')
        host.hook('gevr_level.txt', f'{DAM} 0')
        wait('the host is hosting', lambda: host.find(r'net: Multiplayer server hosted on port'), 40)
        client.start(env)
        client.hook('gevr_net.txt', 'join 127.0.0.1')
        wait('the client is in the host\'s match', lambda: client.find(r'net: Connected! Assigned local slot'), 40)
        wait('both at the Dam briefing', lambda: host.find(r'levelhook: ') and host.menu == 10 and client.menu == 10,
             120, step=lambda: [menus(c) for c in copies])
        pause(1.0)
        host.script('0 pad start 120')
        wait('the host starts Dam', lambda: host.find(r'net: co-op: the host starts'), 20)
        wait('both play (the intro over)', lambda: host.intro == 4 and client.intro == 4, 60)
        level_at = {c.name: len(c.lines) for c in copies}
        pause(3.0)

        # c. the radar disc, and d. the frame rate, before anything else happens
        for c in copies:
            c.script('0 shot radar')
        titles = {c.name: [] for c in copies}
        for _ in range(6):
            pause(1.0)
            for c in copies:
                t = c.title()
                if t:
                    titles[c.name].append(t)
        wait('both shots', lambda: all(c.find(r'input script: wrote shots/radar\.bmp') for c in copies), 15)
        shots = {c.name: c.dir / 'shots' / 'radar.bmp' for c in copies}

        # b. guard guns: three armed guards ahead of the host, both players back 400, then dead
        mark = {c.name: len(c.lines) for c in copies}
        host.hook('gevr_cheat.txt', 'where invincible')
        client.hook('gevr_cheat.txt', 'where invincible')
        wait('where both stand', lambda: all(c.find(r'cheathook: where: at', mark[c.name]) for c in copies), 10)
        m = host.find(r'cheathook: where: at (\S+) (\S+) (\S+) (\S+)', mark['host'])
        hx, hy, hz, hang = (float(v) for v in m.groups())
        ahead = (math.sin(math.radians(hang)), math.cos(math.radians(hang)))   # bondview2.c gevrSpawnGuards
        host.hook('gevr_cheat.txt', 'spawn3 arm')
        wait('armed guards', lambda: host.find(r'cheathook: arm: [1-9]', mark['host']), 10)
        for c, side in ((host, 0.0), (client, 80.0)):
            x = hx - ahead[0] * 400 + ahead[1] * side
            z = hz - ahead[1] * 400 - ahead[0] * side
            c.hook('gevr_warp.txt', f'at {x:.0f} {hy:.0f} {z:.0f} {hang:.1f}')
        wait('both stepped back', lambda: all(c.find(r'warphook: pad \d+ ->', mark[c.name]) for c in copies), 10)
        host.hook('gevr_cheat.txt', 'kill900')
        wait('the guards killed', lambda: host.find(r'cheathook: kill 900: [1-9]', mark['host']), 10)
        wait('the guns at rest on the host', lambda: len(host.findall(rest_rx, mark['host'])) >= 1, 20)
        pause(3.0)

        def knock(c, label):
            gx, gy, gz = (float(v) for v in host.findall(rest_rx, mark['host'])[-1].groups()[2:])
            m = c.findall(r'warphook: pad \d+ -> (\S+) (\S+) (\S+)')[-1]
            dx, dz = float(m.group(1)) - gx, float(m.group(3)) - gz
            n = math.hypot(dx, dz) or 1.0
            # 500 short of the gun (the knock reaches 800), on the side the player came
            # from: a knocked gun flew to a player 300 away and was picked up
            at = (gx + dx / n * 500, gz + dz / n * 500)
            before = {k.name: len(k.lines) for k in copies}
            c.hook('gevr_warp.txt', f'at {at[0]:.0f} {hy:.0f} {at[1]:.0f} {hang:.1f}')
            wait(f'{label}: near a gun', lambda: c.find(r'warphook: pad \d+ ->', before[c.name]), 10)
            c.hook('gevr_cheat.txt', 'knock')
            wait(f'{label}: the knock', lambda: c.find(r'cheathook: knock: ', before[c.name]), 10)
            if c.find(r'cheathook: knock: no gun lying near', before[c.name]):
                raise Stop(f'{label}: no gun lying near')
            wait(f'{label}: the client\'s copy flies', lambda: client.find(r'knocked on the host: flies from',
                                                                            before['client']), 15)
            wait(f'{label}: at rest again on the host', lambda: host.find(rest_rx, before['host']), 20)
            pause(2.5)

        knock(host, 'host knock')
        knock(client, 'client knock')
        pause(1.0)
    except Stop as e:
        stopped = str(e)
    finally:
        for c in copies:
            if c.alive():
                try:
                    c.script('0 quit')
                except OSError:
                    pass
        end = time.time() + 15
        for c in copies:
            while c.alive() and time.time() < end:
                time.sleep(0.2)
            if c.alive():
                c.proc.kill()
                c.proc.wait()
            c.poll()
    check('the scenario ran to the end', not stopped, stopped or '')

    # a. both reached Dam, the host saw the client join and each has the other on its screen
    stage = [c.find(rf'stage: switching to {DAM}\b') for c in copies]
    joined = host.find(r'coop: slot 1 joined')
    seen = [bool(level_at) and c.find(r'net: remote \d+ at .* (on|off) screen', level_at[c.name]) for c in copies]
    check('a. both copies reach Dam and see each other', all(stage) and joined and all(seen),
          f'Dam on host/client {bool(stage[0])}/{bool(stage[1])}, host saw the join {bool(joined)}, '
          f'remote player tracked on host/client {bool(seen[0])}/{bool(seen[1])}')

    # b. the guns: every rest the host said, the client's own flight ends within max_gap of
    # it and its copy then lies there; both knocks flew on the client too
    if mark:
        m = host.find(r'cheathook: spawn \d+: (\d+) guards', mark['host'])
        spawned = int(m.group(1)) if m else 0
        m = host.find(r'cheathook: kill 900: (\d+)', mark['host'])
        killed = int(m.group(1)) if m else 0
        host_rests = host.findall(rest_rx, mark['host'])
        lies = [float(m.group(1)) for m in
                client.findall(r"coop: guard \d+'s gun \(hand \d\) lies (\S+) from the host's", mark['client'])]
        # where the client's copy settled, against the host's last word on that gun before it
        settled_off = []
        said = {}
        for line in client.lines[mark['client']:]:
            m = re.search(r"coop: guard (\d+)'s gun \(hand (\d)\) rests at (\S+) (\S+) (\S+) on the host", line)
            if m:
                said[m.group(1, 2)] = [float(v) for v in m.groups()[2:]]
            m = re.search(r"coop: guard (\d+)'s gun \(hand (\d)\): this copy now lies at (\S+) (\S+) (\S+)", line)
            if m and m.group(1, 2) in said:
                settled_off.append(math.dist(said[m.group(1, 2)], [float(v) for v in m.groups()[2:]]))
        flew = client.findall(r'knocked on the host: flies from', mark['client'])
        knocks = host.findall(r'cheathook: knock: player', mark['host']) + \
            client.findall(r'cheathook: knock: player', mark['client'])
        far = [d for d in lies if d > args.max_gap]
        check('b. guard guns lie where the host\'s do',
              spawned >= 2 and killed >= 2 and host_rests and len(lies) >= len(host_rests) and not far
              and len(settled_off) >= len(host_rests) and max(settled_off, default=0) <= 1.5
              and len(knocks) == 2 and len(flew) >= 2,
              f'{spawned} spawned, {killed} killed, {len(host_rests)} rests on the host; the client\'s flights '
              f'ended {", ".join(f"{d:.1f}" for d in lies) or "-"} from them (at most {args.max_gap:g}), '
              f'its copies settled {", ".join(f"{d:.1f}" for d in settled_off) or "-"} from them; '
              f'{len(knocks)} knocks, {len(flew)} knocked flights on the client')
    else:
        check('b. guard guns lie where the host\'s do', False, 'not reached')

    # c. the radar disc
    for c in copies:
        if c.name in shots and shots[c.name].is_file():
            ok, detail = check_radar(shots[c.name])
            check(f'c. radar disc drawn ({c.name})', ok, detail)
        else:
            check(f'c. radar disc drawn ({c.name})', False, 'no shot')

    # d. frame rate online
    for c in copies:
        got = titles.get(c.name, [])
        totals = [int(m.group(1)) + int(m.group(2)) for m in (TITLE_RX.search(t) for t in got) if m]
        median = sorted(totals)[len(totals) // 2] if totals else 0
        check(f'd. frame rate online ({c.name})', len(totals) >= 3 and median >= 150,
              f'median {median} fps over {len(totals)} of {len(got)} titles with redraws; '
              f'last "{got[-1] if got else "no window title"}"')

    # e. no crash, no unexpected errors
    for c in copies:
        bad = []
        for line in c.lines:
            if not re.search(r'ERROR|assert|Assert|crash|FATAL|fatal error', line):
                continue
            if 'reports:' in line and 'crash' not in line.lower():
                continue
            if any(re.search(rx, line) for rx, _ in KNOWN_ERRORS):
                continue
            bad.append(line)
        code = c.proc.returncode if c.proc else None
        check(f'e. no crash or new errors ({c.name})', code == 0 and not bad,
              f'exit code {code}' + (f', {len(bad)} lines, first: {bad[0][20:160]}' if bad else ''))

    failed = [r for r in results if not r[1]]
    log(f'\n{len(results) - len(failed)} of {len(results)} checks passed in {time.time() - t0:.0f} s')
    if failed or args.keep:
        log(f'logs and shots kept in {work}')
    else:
        shutil.rmtree(work, ignore_errors=True)
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
