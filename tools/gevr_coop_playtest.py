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
     and the health and armour arcs round it as wide for their height as the ring
     the game logs (#393: a third wider before),
     and no grey dashes (the picture's stray first row) over its top edge;
  d. the frame rate online: each window's title shows the in-between redraws of a
     fast screen (FrameRate=180), time and again (#377: none at all; how many is up to the
     computer: a test machine that draws 53 frames a second has time for few);
  e. no crash, and no ERROR or assert line outside a short list of known ones.

--scenario plays one of the co-op cases below instead of b. to d. (a. and e.
are checked for every run): --level and --difficulty pick the mission.

  probe       the level's guards' carried things, its lists' drop, end and camera
              commands, its living characters, and --tags' objects, in the host's log
  camera      the host's camera switches to the tagged camera positions --tags, as a
              level's list switches it mid-mission (GF64 Dam: --campaign gf64 --tags 6,12),
              and back: the client follows each from the camera's pad and lives (#83)
  surrender   three armed guards surrender alive: one gun each, the same place
              on both screens, the client takes one and it is gone on the host
  keydrop     a guard carrying a setup key or keycard dies on the host (--level
              34: Dam has none): it lies where the host's does, the client
              takes it, gone on the host; and the guards carry the same setup
              objects on both screens (Facility's Dr. Doak, spawned on the way,
              takes the decoder by a list only the host runs)
  keys        Bunker II (--level 27, #446): the host takes one of the safe's two keys and the
              client the other: both have both, by name, and take the teammate's in the hand from
              the watch; the client leaves and the host opens the safe
  keysjoin    Bunker II: the host takes both keys, then the client joins: it has them, no guard
              carries them on its screen, and it opens the safe
  launchdata  Aztec (--level 28, #446): the client takes the launch protocol data, chooses it on
              its watch and uses it on the launch computer; the host's script takes it
  shotpickup  a setup pickup (nearest the warp; --level 34: none lies near Dam's
              start) knocked by a shot from the host, then the client: the same
              flight and rest on both
  latejoin    guns dropped and one taken before the client joins: on joining
              its copies lie where the host's do, the taken one is not there
  door        Facility's decoder door (tag 0x26, --level 34 --difficulty 1: on
              Agent the level unlocks it at the start): the client uses the
              decoder with the host far off; open on both 20 s on, shut once
              the host is through
  outro       a mission's ending scene (--at: the host's warp to where it is set
              off, "pad N" or "x y z degrees"; the objectives count as done):
              both screens shot, it fades back in on the host and ends the
              mission for both on its own (#404); else the client's press ends it
  pickup      the client knocks each of three guns and steps onto it as its copy
              flies, slides or lies: it takes it (#380), and the refusals
              logged near a gun are only the expected ones
  hatch       Train (--level 25): the client cuts the floor panel's 20 bolts with
              the watch laser; the bolts go and the panel falls on both screens (#393)
  chaselist   the campaigns' chase (global list 0x000D) and Horde's (0x0012) are XBLA's
              list 0x000D byte for byte (--xbla: a Footsteps cartridge, e.g. mario.z64),
              not the retail cartridge's (#393)
  faraway     six armed guards chase the client 25-40 m behind the host: on the host
              they attack, animate and count as on screen, none sliding (#393)
  guardaim    four armed guards fire at the client 15-30 m from the host, then at the host:
              on the host, which runs them, their torsos turn under 20 degrees a game
              tick while they aim (the sway: under 1; the old bug: 80), no swing from one
              aim limit to the other several times a second (#410)
  control     Control (--level 23): Boris's exit to the armory leaves both screens, Natalya's
              door list gets past its sight test with only the client in her sight, and her
              exit leaves both screens (#428); --explore warps players and logs her sight
  watcherdrop a spectator joins: Drop weapon does nothing for them (their hands show the
              gun of whoever they watch)
  playerdrop  Drop weapon (#409): the host drops a loaded KF7, it lies in the same place on
              both screens, the client takes it with exactly its rounds and it goes on
              the host; the client drops it back and the host takes it; the host's
              rule off, nobody may drop, back on, the client drops again; each
              dropper's drop against a wall: not taken back standing still, taken
              walking away and back; a teammate in the toss's way takes one at once;
              each drops its KF7, takes it back, drops it again, three times, with the
              game's own weapon switches between (owner 2026-12-20), no round made or lost
  blood       client and host each shoot a different guard, both screens see each wound once
  tracers     each player fires a KF7 with the other looking on from behind its shoulder: the
              watcher's copy of the shooter makes its body's tracer, the watcher's view draws it
              and its pixels are on the watcher's screen along the shot (owner 2026-12-20: only
              the impacts showed); client to host, then host to client
  guardtracers  armed guards the host runs fire at one player with the other looking on from
              beside it: the watcher's machine makes each guard's tracer (the host from the
              guard's fire, a client from the host's guard state), its view draws it and its
              pixels lie along the shot on its screen (up to six bursts of 96 frames); at the
              client, then at the host
  toys        each in turn takes copies of two guards and of both players off the table into its
              own room (the figures' house; gevr_toys.c): they fight to the death there, one let
              go in the air gets up first, and nothing of it reaches either game: the same
              guards, the same guns lying, no kill, no wound, nothing on the other's screen
  leave       the client quits mid-mission: the host's screen says it disconnected (#393)
  hostleave   the host's game ends mid-mission (killed, as a crash): the client takes the
              match over and plays on 45 s against armed guards (reports #62/#63)
  hostleavemenu the host's game ends at the briefing: the client takes the match over,
              starts the mission itself and plays 20 s (report #63)
  gueststall  the client's game stands still while the host plays on: for 8 s (its place and its
              link are kept: it is in the match again at once), then for 40 s (the host has let
              its place go: the client goes back to it by itself). It is never the host, and
              the same guards live on both screens after each
  hoststops   the client joins from the folder's pages, then the host presses B at the menus
              and stops hosting: the client, the host now, presses B too and gets the
              Hosting page, whose B stops the hosting: back on
              Coop Campaign (owner 2026-12-26: a "Joining" page nothing could leave).
              --by-code: joined through a lobby as an internet game is (a lobby of the
              test's own; the ICE candidates come from the game's STUN server)
  toptext     this level's text slot --text as the top message beside the co-op
              radar, both screens shot (#392: --level 22 --text 13 --width 1612
              is Valentin's "Now I must leave - the guards ..." on a phone)
  cutscene    a ROM hack's level script plays its own animations, past GoldenEye's 183
              (--rom-pack GoldenEye Tower, --level 33: its opening cutscene plays 189-192):
              the host plays each from the table, none is skipped, both play on (#439)
  cutscenehostleave the same, the host's game ending at the hack's first own animation: the
              client takes the match over and plays the cutscene's rest (reports #87/#88:
              0.6.4 crashed on the host at 191, then on the client that took over)
  hacklist    a ROM hack's global AI list GoldenEye lacks (--rom-pack GoldenEye Tower,
              --level 35: Runway's background list jumps to 00fd once chr 16 dies): the
              host kills the guards, its list finds 00fd and returns, both play on
              (report 4f291d40: 0.6.4 read the next command at address 0)
The windows stay hidden (--hidden) and nothing goes online (the services'
URLs point at 127.0.0.1:9). Both run folders are made from scratch in a temp
folder (kept with --keep, or on a failure). Exit code 1 when a check fails.
"""

import argparse
import ctypes
import http.server
import json
import math
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import threading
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


EXE = 'GoldenEyeVR.exe' if os.name == 'nt' else 'GoldenEyeVR'   # the Linux build has no .exe
HOST_ONLY = ('padjoin',)   # scenarios played on the host alone
# the run folders' copy: GEVR_PLAYTEST_EXE names it otherwise, so a script that
# kills every GoldenEyeVR process (another test's cleanup) leaves this run alone
RUN_EXE = os.environ.get('GEVR_PLAYTEST_EXE') or EXE
WIDTH, HEIGHT = 1280, 720
DAM = 33
# --campaign: GEVR_CAMPAIGN_* (port/include/gevr_romlayout.h), the file name the game loads it
# from (GEVR_ROM_*_FILE) and the environment variable naming the player's cartridge
CAMPAIGNS = {'ge': (0, None, None), 'gf64': (1, 'goldfinger64.z64', 'GEVR_GF64_ROM'),
             'tnd64': (2, 'tnd64.z64', 'GEVR_TND64_ROM'), 'mirror': (3, 'mirror.z64', 'GEVR_MIRROR_ROM'),
             'mario': (4, 'mario.z64', 'GEVR_MARIO_ROM')}

# ERROR lines every run logs, and why they are harmless (e. below)
KNOWN_ERRORS = [
    # the loader tries the game's folder before data/, where the ROM is
    (r'fsFileLoad: could not find file: \./ge\.z64', 'the ROM is read from data/ after ./'),
    # KHR_debug, only the driver's own messages (gfx_opengl.cpp asks for it first): a virtual
    # machine's driver (Parallels) names the extension and has none of its functions
    (r'GL: could not find function: gl(DebugMessage(Control|Insert|Callback)|GetDebugMessageLog|(Push|Pop)DebugGroup'
     r'|(Get)?Object(Ptr)?Label|GetPointerv)(KHR|ARB)?$', 'the driver has no debug messages'),
    (r'crash: handler on \(gevr_crash\.txt\)', "Linux's crash handler says it is on at startup (crash.c)"),
]

GOLDENEYE_INI = f"""[Video]
DefaultWidth={WIDTH}
DefaultHeight={HEIGHT}
DefaultFullscreen=0
"""

# FrameRate=180: a fast screen's in-between redraws on any monitor (flat_window.cpp)
VR_INI = """[VR]
FrameRate=180
MpMode=1
MpMission={level}
MpDifficulty={difficulty}
PlayerName={name}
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
        self.played = False   # the intro reached 4 (play) on this stage: a level's own cutscene may follow at once
        self._pressed = 0.0

    def start(self, env, blood=False):
        out = open(self.dir / 'out.txt', 'wb')
        flags = subprocess.CREATE_NO_WINDOW if os.name == 'nt' else 0
        self.proc = subprocess.Popen([str(self.dir / RUN_EXE), '--portable', '--hidden', '--input-script', 'script.txt'] +
                                     (['--blood-probe'] if blood else []) +
                                     (['--house', str(ROOT / 'port/tests/house_fixture.txt')] if 'GEVR_HOUSE_FIGURES' in env else []),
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
                self.played |= self.intro == 4
            if 'stage: switching to' in line:
                self.intro = None
                self.played = False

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


class RelayLobby(http.server.BaseHTTPRequestHandler):
    """The lobby service's one game (services/lobbies), as port/pc/pc_lobby.cpp polls it: a code
    for the host, and each join's offer and answer handed to the other side."""

    CODE = 'PLAYTEST'
    joins = {}   # id: {'offer', 'answer'}

    def handle_any(self):
        raw = self.rfile.read(int(self.headers.get('Content-Length') or 0))
        body = json.loads(raw or b'{}')
        parts = [x for x in self.path.split('?')[0].split('/') if x][2:]   # after v1/lobbies
        joins, reply = RelayLobby.joins, {}
        if not parts and self.command == 'POST':
            reply = {'code': self.CODE, 'ownerToken': 'owner'}
        elif len(parts) == 1:
            reply = {'code': self.CODE, 'transport': 'juice'}
        elif parts[1:] == ['joins'] and self.command == 'POST':
            reply = {'id': f'join{len(joins)}', 'joinToken': 'joiner'}
            joins[reply['id']] = {}
        elif parts[1:] == ['joins']:
            reply = {'requests': [{'id': i, 'offer': j['offer']} for i, j in joins.items() if 'offer' in j and 'answer' not in j]}
        elif len(parts) == 4 and self.command == 'PUT':
            joins[parts[2]][parts[3]] = body['sdp']
        elif len(parts) == 4:
            reply = {'answer': joins[parts[2]].get('answer')}
        data = json.dumps(reply).encode()
        self.send_response(200)
        self.send_header('Content-Type', 'application/json')
        self.send_header('Content-Length', str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    do_GET = do_POST = do_PUT = do_DELETE = handle_any

    def log_message(self, *args):
        pass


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
    (viGetView*: the letterbox's bars), and the canvas fills the window. Across, the
    radar's sizes are squeezed by 4:3 over the screen's shape (radar.c gevrRadarSqueeze,
    #393), so it is round on a wide screen."""
    sx, sy = w / 320.0, h / 240.0
    sq = (4.0 / 3.0) / (w / h) if w / h > 1.3334 else 1.0
    left, top, width = 0, 10, 320
    cx, cy = (left + width - 0x29 * sq) * sx, (top + 0x1a) * sy
    return cx, cy, 0x10 * sq * sx, 0x10 * sy


def radar_ring(path):
    """(width, height) in pixels of the health and armour arcs round the radar, or None."""
    w, h, px = read_bmp(path)
    cx, cy, rx, ry = radar_geometry(w, h)
    xs, ys = [], []
    for y in range(max(0, int(cy - ry * 1.8)), min(h, int(cy + ry * 1.8))):
        for x in range(max(0, int(cx - rx * 2.0)), min(w, int(cx + rx * 2.0))):
            r, g, b = px(x, y)[:3]
            # health: red to yellow; armour: blue, dim when spent
            if (r > 150 and b < 90 and r - b > 90) or (b > r + 25 and b > g + 10 and b > 45):
                xs.append(x)
                ys.append(y)
    return (max(xs) - min(xs) + 1, max(ys) - min(ys) + 1) if xs else None


def check_radar_ring(path, log_lines):
    """(ok, detail): the arcs' width over height on screen is the ring's own (#393: a
    third wider, and its segments lumpy, before the radar kept the screen's shape)."""
    m = None
    for line in log_lines:
        m = re.search(r'radar gauges: ring (\S+) x (\S+) canvas units', line) or m
    ring = radar_ring(path)
    if not m or not ring:
        return False, f'ring logged {bool(m)}, arcs found {bool(ring)}'
    want = float(m.group(1)) / float(m.group(2))
    got = ring[0] / ring[1]
    return abs(got / want - 1.0) < 0.08, f'arcs {ring[0]} x {ring[1]} px: {got:.3f} wide for 1 high, the ring {want:.3f}'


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
    detail = (f'disc median {din:.0f}, ring median {dring:.0f}, dark dash columns over its top edge {dashes} '
              f'of {int(cx + rx * 0.75) - int(cx - rx * 0.75) + 1}')
    if dring < 12:   # (12: the client's spot at Dam's start reads 14-15 round the narrower disc, #393)
        return False, detail + ' (the ring is too dark to judge: face somewhere lit)'
    # Black at alpha 0xA0 leaves under 0.37 of what is behind (0.17 to 0.25 of the ring
    # measured at Dam's start); the TLUT left off (#377) made each texel's alpha its
    # palette index, a faint smear (0.41 to 0.46).
    # under a quarter of the columns: the stray row darkened most of them; dark rock's
    # texture alone reads as a few (12 of the stretched disc's ~96 columns before #393's
    # round radar, ~72 now)
    columns = int(cx + rx * 0.75) - int(cx - rx * 0.75) + 1
    return din < 0.33 * dring and dashes < 0.25 * columns, detail


TITLE_RX = re.compile(r'\((\d+) game \+ (\d+) redraw\)')


TRACER_MADE = r"tracer: player {s} hand 0's shot \(item {i}\) makes its body's beam"
TRACER_DRAWN = (r"tracer: player {w}'s view draws player {s} hand 0's beam \(item {i}\), "
                r"screen (\S+) (\S+) to (\S+) (\S+)")
# a guard's (gunfire.c gevrNoteGuardBeamDrawn, net_coop.c coopLogBeam): the host from his fire,
# a client from the host's guard state ("shot on the host")
GUARD_MADE = r"tracer: guard (\d+) hand (\d)'s shot{where} \(item (\d+)\) makes its beam"
GUARD_DRAWN = (r"tracer: player {w}'s view draws guard (\d+) hand (\d)'s beam \(item (\d+)\), "
               r"screen (\S+) (\S+) to (\S+) (\S+)")


def tracer_px(rgb):
    """a tracer's orange (gunfire.c sub_GAME_7F061E18's flare, white vertices: about 185 120 45
    at its head, measured on a held beam), not the level's grey, sky or dim hazard stripes"""
    r, g, b = rgb
    return r >= 140 and r - b >= 100 and g >= 60


def tracer_streak(path, line, base):
    """the tracer on the shot at path: the pixels within 6 of the shot's screen line (its last
    8 left out, the hit's sparks) that are a tracer's orange, with nothing of that colour within
    4 pixels on any baseline shot (the level's own stripes). A tracer is a thin streak lying
    along the line; a body crossing it (the shooter's own collar near its gun) spreads across
    the band: (count, length along the line, spread across it as a standard deviation)"""
    w, h, px = read_bmp(path)
    ax, ay, bx, by = ((line[0] + 1) * 0.5 * w, (1 - line[1]) * 0.5 * h,
                      (line[2] + 1) * 0.5 * w, (1 - line[3]) * 0.5 * h)
    length = math.hypot(bx - ax, by - ay)
    if length < 40:
        return 0, 0.0, 0.0
    ux, uy = (bx - ax) / length, (by - ay) / length
    # only the stretch on the screen (and the band's 6 beside it): a beam cut just in front of
    # the eye ends thousands of pixels off it
    k0, k1 = 0.0, float(int(length) - 8)
    for p0, du, lo, hi in ((ax, ux, -3, w + 3), (ay, uy, -3, h + 3)):
        if abs(du) < 1e-9:
            if not lo <= p0 <= hi:
                return 0, 0.0, 0.0
            continue
        ta, tb = (lo - p0) / du, (hi - p0) / du
        k0, k1 = max(k0, min(ta, tb)), min(k1, max(ta, tb))
    if k1 <= k0:
        return 0, 0.0, 0.0
    olds = [read_bmp(p)[2] for p in base]
    seen = set()
    hits = []
    for k in range(int(k0), int(math.ceil(k1))):
        for d in range(-6, 7):
            x, y = int(round(ax + ux * k - uy * d)), int(round(ay + uy * k + ux * d))
            if (x, y) in seen or not (4 <= x < w - 4 and 4 <= y < h - 4):
                continue
            seen.add((x, y))
            if tracer_px(px(x, y)) and not any(tracer_px(o(x + i, y + j)) for o in olds
                                               for i in range(-4, 5) for j in range(-4, 5)):
                hits.append(((x - ax) * ux + (y - ay) * uy, -(x - ax) * uy + (y - ay) * ux))
    if not hits:
        return 0, 0.0, 0.0
    along = [a for a, _ in hits]
    across = [c for _, c in hits]
    mean = sum(across) / len(across)
    spread = math.sqrt(sum((c - mean) ** 2 for c in across) / len(across))
    return len(hits), max(along) - min(along), spread


def tracer_seen(frames, lines, base):
    """the frames with a tracer's streak along one of the shot lines (tracer_streak: 12 pixels or
    more, 12 long, 1.5 spread at most), and each line's best (pixels, length, spread)"""
    seen, best = [], []
    for line in lines:
        streaks = [tracer_streak(p, line, base) for p in frames]
        seen += [p.name for p, (n, along, across) in zip(frames, streaks)
                 if n >= 12 and along >= 12 and across <= 1.5 and p.name not in seen]
        best.append(max(streaks, default=(0, 0.0, 0.0)))
    return seen, best


FIRES = r"net: copy {s} right hand fires weapon {i}\b"   # each shot of another player's copy (net_player_sync.c)


def burst_shots(text, name, shots):
    """how many shots the burst called name holds, by the log text since it was asked for: the
    game logs its first frame (the script's command) and, its frames written, its end"""
    m = re.search(rf'input script: \d+ ms: command \d+\n(.*?)input script: wrote the burst {name}, ', text, re.S)
    return len(re.findall(shots, m.group(1))) if m else 0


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
    ap.add_argument('--scenario', default='guns',
                    choices=('guns', 'probe', 'surrender', 'keydrop', 'keys', 'keysjoin', 'launchdata', 'shotpickup', 'latejoin', 'door', 'outro', 'pickup', 'toptext', 'hatch', 'leave', 'hostleave', 'hostleavemenu', 'gueststall', 'hoststops', 'chaselist', 'faraway', 'padjoin', 'guardaim', 'control', 'camera', 'playerdrop', 'hackhost', 'hackguest',
                             'cutscene', 'cutscenehostleave', 'hacklist', 'tracers', 'guardtracers', 'blood', 'diorama',
                             'toys', 'watcherdrop'),
                    help='what to play (guns: the checks b. to d.; see above)')
    ap.add_argument('--by-code', action='store_true', help="hoststops: join by the host's code, through a lobby of the test's own")
    ap.add_argument('--level', type=int, default=DAM, help='the mission (default Dam, 33)')
    ap.add_argument('--campaign', default='ge', choices=sorted(CAMPAIGNS),
                    help="a ROM hack campaign both copies play (its cartridge: --hack-rom, else the "
                         "campaign's GEVR_*_ROM); default GoldenEye's")
    ap.add_argument('--rom-pack', type=Path, help='installed ROM hack pack directory for both copies')
    ap.add_argument('--hack-rom', default='', help="--campaign's cartridge (the player's own)")
    ap.add_argument('--difficulty', type=int, default=0, help='0 Agent .. 3 007')
    ap.add_argument('--xbla', default=os.environ.get('GEVR_XBLA_ROM', ''),
                    help="chaselist: a Footsteps cartridge (mario.z64), whose list 0x000D is XBLA's")
    ap.add_argument('--tags', default='', help='probe: tagged objects to report, comma separated')
    ap.add_argument('--dump', default='', help='probe: AI lists to print command by command, e.g. 0x1004')
    ap.add_argument('--at', default='', help='a scenario\'s spot: "x y z degrees" for the host\'s warp')
    ap.add_argument('--width', type=int, default=WIDTH,
                    help="the windows' width at 720 high (1612: a 2.24:1 phone, #392)")
    ap.add_argument('--text', type=int, default=13, help="toptext: the level's text slot")
    ap.add_argument('--ini', action='append', default=[], help='an extra goldeneye-vr.ini line for both copies, e.g. BodiesStay=24')
    ap.add_argument('--explore', default='', help='control: pads to warp the host to, reporting what Natalya sees')
    args = ap.parse_args()
    level = args.level

    exe_dir = Path(args.exe_dir)
    if not (exe_dir / EXE).is_file():
        sys.exit(f'no {EXE} in {exe_dir}')
    if not args.rom or not Path(args.rom).is_file():
        sys.exit(f'no ROM at {args.rom}')
    campaign, hack_file, hack_env = CAMPAIGNS[args.campaign]
    hack_rom = args.hack_rom or (os.environ.get(hack_env, '') if hack_env else '')
    if hack_file and not Path(hack_rom).is_file():
        sys.exit(f'no {args.campaign} cartridge at {hack_rom!r} (--hack-rom or {hack_env})')
    work = Path(args.work) if args.work else Path(tempfile.mkdtemp(prefix='gevr-coop-playtest-'))
    copies = []
    for name, player in (('host', 'Host Agent'), ('client', 'Client Agent')):
        d = work / name
        if d.exists():
            shutil.rmtree(d)
        (d / 'data').mkdir(parents=True)
        shutil.copy2(exe_dir / EXE, d / RUN_EXE)
        for dll in exe_dir.glob('*.dll'):
            shutil.copy2(dll, d / dll.name)
        shutil.copy2(args.rom, d / 'data' / 'ge.z64')
        (d / 'goldeneye.ini').write_text(GOLDENEYE_INI.replace(f'DefaultWidth={WIDTH}', f'DefaultWidth={args.width}'))
        (d / 'goldeneye-vr.ini').write_text(VR_INI.format(name=player, level=level, difficulty=args.difficulty)
                                            + ''.join(line + '\n' for line in args.ini)
                                            + (f'Campaign={campaign}\n' if hack_file else ''))
        if args.rom_pack:
            if hack_file:
                sys.exit('Choose a built-in campaign or a ROM pack')
            pack = args.rom_pack
            shutil.copytree(pack, d / 'texture-packs/mods' / pack.name)
            with (d / 'goldeneye-vr.ini').open('a') as config:
                config.write(f'Campaign=0\nCampaignMod={pack.name}\n')
        if hack_file:
            shutil.copy2(hack_rom, d / hack_file)   # the first place the game looks
        if args.scenario in ('hackhost', 'hackguest'):
            # gfx_pc.cpp gevrMaybeHackDataTest: gevr_hackdata.txt's lines logged as "hack data: "
            (d / 'gevr_crashtest.txt').write_text('d')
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
    if args.by_code:
        lobby = http.server.ThreadingHTTPServer(('127.0.0.1', 0), RelayLobby)
        threading.Thread(target=lobby.serve_forever, daemon=True).start()
        env['GEVR_LOBBY_URL'] = f'http://127.0.0.1:{lobby.server_address[1]}/v1/lobbies'
    if args.scenario == 'toys':
        env['GEVR_HOUSE_FIGURES'] = '1'   # the room a headset's figures are plucked into

    results = []   # (name, ok, detail)

    def check(name, ok, detail=''):
        results.append((name, bool(ok), detail))
        log(f'{"PASS" if ok else "FAIL"} {name}{": " + detail if detail else ""}')

    deadline = time.time() + args.timeout
    t0 = time.time()

    class Stop(Exception):
        pass

    class Done(Exception):
        """a scenario's end: the checks b. to d. are the guns scenario's"""

    def tick():
        for c in copies:
            c.poll()
            if c.proc is not None and not c.alive() and not getattr(c, 'leaving', False):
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
        elif c.menu == 14:
            # the host's Hosting page (gevr_online.c, after its folder): START, the missions
            c.press('start', every=2.0)

    def plays(c):
        """c, who joined a match under way, gets through the menus and the intro. A START on its way as the
        intro ends by itself opens the watch, and everything pressed after it is the watch's
        (test_coop_keys_play, 2026-12-28: eight presses at a safe): c puts it away again"""
        since = len(c.lines)
        wait(f'the {c.name} plays', lambda: c.intro == 4, 120,
             step=lambda: c.press('start') if c.menu == 10 else menus(c))
        if time.time() - c._pressed < 3.0:
            try:
                wait(f'whether the {c.name} has its watch up', lambda: c.find(r'watch: open, game paused', since), 5)
            except Stop:
                return
            c.script('0 pad start 120')
            pause(3.0)

    def join(c):
        if args.scenario == 'hoststops':
            # as a player does: Multiplayer, Online, Join by Address or with a Code (typed)
            sys.path.insert(0, str(ROOT / 'port' / 'tests'))
            from test_online_folder import ADDRESS, CODE
            steps = CODE[:-1] if args.by_code else ADDRESS[:-1]
            steps = [s.replace('text abcd', f'text {RelayLobby.CODE}') for s in steps if not s.endswith('text 2345')]
            (c.dir / 'script.txt').write_text('0 axis leftx 0 1\n' + '\n'.join(steps) + '\n')
            c.start(env)
        else:
            c.start(env, args.scenario == 'blood')
            c.hook('gevr_net.txt', 'join 127.0.0.1')
        wait(f'{c.name} is in the host\'s match', lambda: c.find(r'net: Connected! Assigned local slot'), 90 if args.scenario == 'hoststops' else 40)

    # --- the scenarios' steps (--scenario) ---
    scenario_checks = []   # (name, ok, detail): judged with a. and e.

    def scheck(name, ok, detail=''):
        scenario_checks.append((name, bool(ok), detail))
        log(f'  {"ok" if ok else "NOT OK"}: {name}{": " + detail if detail else ""}')

    def cheat(c, words, expect, secs=10):
        """gevr_cheat.txt words on c; the first line matching expect after them"""
        since = len(c.lines)
        while not c.hook_free('gevr_cheat.txt'):
            pause(0.2)
        c.hook('gevr_cheat.txt', words)
        wait(f'{c.name}: {words}', lambda: c.find(expect, since), secs)
        return c.find(expect, since)

    def warp(c, x, y, z, ang):
        since = len(c.lines)
        while not c.hook_free('gevr_warp.txt'):
            pause(0.2)
        c.hook('gevr_warp.txt', f'at {x:.0f} {y:.0f} {z:.0f} {ang:.1f}')
        wait(f'{c.name}: warped', lambda: c.find(r'warphook: pad -?\d+ (->|has no)', since), 10)
        return bool(c.find(r'warphook: pad -?\d+ ->', since))

    def where(c):
        m = cheat(c, 'where', r'cheathook: where: at (\S+) (\S+) (\S+) (\S+)')
        return tuple(float(v) for v in m.groups())

    def shot(c, name):
        since = len(c.lines)
        c.script(f'0 shot {name}')
        wait(f'{c.name}: shot {name}', lambda: c.find(rf'input script: wrote shots/{name}\.bmp', since), 15)
        return c.dir / 'shots' / f'{name}.bmp'

    def since_of(c):
        return len(c.lines)

    def probe():
        words = 'carried lists chrs ' + ' '.join(f'tag{int(t, 0)}' for t in args.tags.split(',') if t)
        words += ' ' + ' '.join(f'list{t}' for t in args.dump.split(',') if t) + ' where'
        cheat(host, words, r'cheathook: where: ')
        for line in host.lines:
            if re.search(r'cheathook: (carried|lists?|chrs|tag|where)', line):
                log('  ' + line[line.index('cheathook'):])
        scheck('probe: reported', True)

    GUN_RX = r'cheathook: guns: type (\d+) item (-?\d+) setup (-?\d+) at (\S+) (\S+) (\S+)( flying)?'

    def guns(c):
        """what lies near c's player, as c's screen has it: [(type, item, setup, (x, y, z))]"""
        since = len(c.lines)
        cheat(c, 'guns', r'cheathook: guns: \d+$')
        return [(int(m.group(1)), int(m.group(2)), int(m.group(3)), tuple(float(v) for v in m.groups()[3:6]))
                for m in c.findall(GUN_RX, since)]

    def same_world(label, a, b, tol=1.5, near=None, radius=1500.0):
        """every gun on the host's list lies on the client's within tol, and the other way
        (near: only those within radius of that x, z: the two players stand apart)"""
        if near is not None:
            a = [p for p in a if math.dist((p[3][0], p[3][2]), near) <= radius]
            b = [p for p in b if math.dist((p[3][0], p[3][2]), near) <= radius]
        def gaps(x, y):
            return [min((math.dist(p[3], q[3]) for q in y if q[:3] == p[:3]), default=1e9) for p in x]
        g1, g2 = gaps(a, b), gaps(b, a)
        ok = len(a) == len(b) and max(g1 + g2, default=0) <= tol
        scheck(label, ok, f'host {len(a)}, client {len(b)} lying; worst gap {max(g1 + g2, default=0):.1f}')
        return ok

    def facing(fx, fz, tx, tz):
        return math.degrees(math.atan2(fx - tx, tz - fz)) % 360   # as "where" gives it: ahead = (-sin, cos)

    def invincible():
        for c in copies:
            if c.proc:
                cheat(c, 'invincible', r'cheathook: invincible \(\d+\) on')

    def armed_guards():
        """three armed guards ahead of the host, both players 400 back (the guns scenario's)"""
        hx, hy, hz, hang = where(host)
        ahead = (math.sin(math.radians(hang)), math.cos(math.radians(hang)))
        cheat(host, 'spawn3 arm', r'cheathook: arm: [1-9]')
        for c, side in ((host, 0.0), (client, 80.0)):
            if c.proc:
                warp(c, hx - ahead[0] * 400 + ahead[1] * side, hy, hz - ahead[1] * 400 - ahead[0] * side, hang)
        return hx, hy, hz, hang

    REST_RX = r"coop: guard (\d+)'s gun \(hand (\d+)\) rests at (\S+) (\S+) (\S+)$"
    LIES_RX = r"coop: guard (\d+)'s gun \(hand (\d+)\): this copy now lies at (\S+) (\S+) (\S+)"

    def rests(c, since, rx=REST_RX):
        out = {}
        for m in c.findall(rx, since):
            out[(int(m.group(1)), int(m.group(2)))] = tuple(float(v) for v in m.groups()[2:5])
        return out

    def settled_check(label, since_h, since_c):
        """each place the host said, the client's copy settled there (within 1.5)"""
        said, lay = rests(host, since_h), rests(client, since_c, LIES_RX)
        gaps = [math.dist(said[k], lay[k]) for k in said if k in lay]
        ok = said and len(gaps) == len(said) and max(gaps) <= 1.5
        scheck(label, ok, f'{len(said)} rests on the host, {len(gaps)} settled on the client, '
                          f'gaps {", ".join(f"{g:.1f}" for g in gaps) or "-"}')
        return said

    def take(c, other, key, at, y, ang, taken_rx, gone_rx):
        """c walks onto what lies at `at`: it takes it, and the other copy's goes"""
        since = {k.name: len(k.lines) for k in copies}
        warp(c, at[0], y, at[2], ang)
        wait(f'{c.name} takes {key}', lambda: c.find(taken_rx, since[c.name]), 20)
        wait(f'{other.name} loses it', lambda: other.find(gone_rx, since[other.name]), 20)
        return since

    def surrender():
        invincible()
        hx, hy, hz, hang = armed_guards()
        mark = {c.name: len(c.lines) for c in copies}
        n = int(cheat(host, 'surrender900', r'cheathook: surrender 900: (\d+) guards').group(1))
        wait('the guns at rest on the host', lambda: len(rests(host, mark['host'])) >= n, 25)
        pause(3.0)
        letgo = client.findall(r"coop: guard \d+ lets go of item \d+ \(hand \d\), as on the host", mark['client'])
        scheck('1. living guards drop their guns on the client too', n >= 1 and len(letgo) >= n,
               f'{n} guards surrendered on the host, {len(letgo)} let go of their gun on the client')
        said = settled_check('1. each gun lies where the host\'s does', mark['host'], mark['client'])
        same_world('1. the same guns lying on both screens', guns(host), guns(client))
        for c in copies:
            log(f'  shot {shot(c, f"surrender_{c.name}")}')
        if not said:
            return
        (g, h), at = next(iter(said.items()))
        take(client, host, f"guard {g}'s gun", at, hy, hang, rf"player 1 took guard {g}'s gun \(hand {h}\)",
             rf"guard {g}'s gun \(hand {h}\) was taken: this copy goes")
        before = len(host.lines)
        warp(host, at[0], hy, at[2], hang)
        pause(3.0)
        scheck('1. taken once: the host finds nothing there', not host.find(rf"player 0 took guard {g}'s gun", before))
        same_world('1. after the pickup, the same guns on both screens', guns(host), guns(client))

    DROP_RX = (r'drop: player {p} dropped .*?\(item (\d+), hand (\d), (\d+) rounds: magazine (-?\d+) -> (-?\d+), '
               r'pool (-?\d+) -> (-?\d+), dual_down (\d)\)')
    MAY_RX = r'cheathook: dropgun: player {p} may drop (\d+) \(item (-?\d+), magazine (-?\d+), pool (-?\d+)\)'

    def all_rounds(c, ammo_type):
        """every round of ammo_type c's player has: the pool and the magazines of guns taking it"""
        return int(cheat(c, f'rounds{ammo_type}', rf'cheathook: rounds type {ammo_type}: (-?\d+) ').group(1))

    def dropgun(c, p):
        """c's player presses Drop weapon (the cheat hook queues it, the game's own path drops it):
        (may, item, magazine, pool) before, and the drop line's numbers or None"""
        since = len(c.lines)
        may = cheat(c, 'dropgun', MAY_RX.format(p=p))
        if may.group(1) != '1':
            pause(1.5)
            return tuple(int(v) for v in may.groups()), None
        wait(f'{c.name}: the drop', lambda: c.find(DROP_RX.format(p=p), since), 20)
        return tuple(int(v) for v in may.groups()), tuple(int(v) for v in c.find(DROP_RX.format(p=p), since).groups())

    def ready_to_drop(c, p, item, secs=20):
        """wait until c's player could drop item now (a hold cheat's weapon switch takes frames, many
        on a loaded computer): asks the read-only candrop word, never presses Drop weapon"""
        rx = rf'cheathook: candrop: player {p} may drop (\d+) \(item (-?\d+)\)'

        def ready():
            m = cheat(c, 'candrop', rx)
            return m.group(1) == '1' and int(m.group(2)) == item
        wait(f'{c.name}: ready to drop item {item}', ready, secs, step=lambda: pause(0.3))

    def set_drop_rule(on):
        """the host's Drop weapon rule, live (the hook's "drop N", the pause window's row), and its
        arrival: the host's own log, then the client's from the host's round settings"""
        since = {c.name: len(c.lines) for c in copies}
        word = 'on' if on else 'off'
        while not host.hook_free('gevr_net.txt'):
            pause(0.2)
        host.hook('gevr_net.txt', f'drop {1 if on else 0}')
        wait(f'the host turns Drop weapon {word}', lambda: host.find(rf'net: drop weapon rule {word}, live', since['host']), 20)
        wait(f'the client has the rule {word}', lambda: client.find(rf"net: drop weapon rule {word}, the host's",
                                                                       since['client']), 20)

    def drop_spot(c, since, p, rounds):
        """the host's spawn of player p's drop and where it rests: (id, (x, y, z))"""
        spawn_rx = rf'drop: drop (\d+) of player {p} \(item \d+, {rounds} rounds\) spawned at'
        wait(f'the host spawns player {p}\'s drop', lambda: host.find(spawn_rx, since['host']), 20)
        did = int(host.find(spawn_rx, since['host']).group(1))
        rest_rx = rf'drop: drop {did} rests at (\S+) (\S+) (\S+)'
        wait(f'drop {did} rests on the host', lambda: host.find(rest_rx, since['host']), 20)
        return did, tuple(float(v) for v in host.find(rest_rx, since['host']).groups())

    def playerdrop():
        """#409: Drop weapon in co-op, both ways, through the host (gevr_weapondrop.c)"""
        invincible()
        hx, hy, hz, hang = where(host)
        ahead = (-math.sin(math.radians(hang)), math.cos(math.radians(hang)))   # theta_transform: Bond's forward
        back = (hx - ahead[0] * 60 + ahead[1] * 120, hy, hz - ahead[1] * 60 - ahead[0] * 120)
        warp(client, *back, hang)   # beside the host and behind it, on floor: the toss goes the other way
        # 1. the host drops a loaded KF7 (item 8, rifle rounds: ammo type 3)
        cheat(host, 'hold8 ammo3_40', r'cheathook: ammo type 3 -> \d+')
        ready_to_drop(host, 0, 8)
        since = {c.name: len(c.lines) for c in copies}
        may, d = dropgun(host, 0)
        scheck('1. the host may drop the KF7 it holds', may[0] == 1 and may[1] == 8, f'may {may[0]}, item {may[1]}')
        if d is None:
            return
        item, hand, rounds, mag0, mag1, pool0, pool1, dual = d
        scheck('1. the drop carries the loaded magazine and nothing more: the pool keeps its rounds',
               item == 8 and rounds == mag0 > 0 and mag1 == 0 and pool1 == pool0,
               f'{rounds} rounds, magazine {mag0} -> {mag1}, pool {pool0} -> {pool1}')
        did, at = drop_spot(host, since, 0, rounds)
        here_rx = rf'drop: drop {did} of player 0 \(item 8, {rounds} rounds\) spawned here, as on the host'
        lies_rx = rf'drop: drop {did}: this copy now lies at (\S+) (\S+) (\S+)'
        wait('the client sees the drop', lambda: client.find(here_rx, since['client']), 20)
        wait('the client\'s copy settles', lambda: client.find(lies_rx, since['client']), 20)
        lay = tuple(float(v) for v in client.find(lies_rx, since['client']).groups())
        scheck('1. the client\'s copy lies where the host\'s rests', math.dist(at, lay) <= 1.5,
               f'gap {math.dist(at, lay):.1f}')
        # 2. the client walks onto it: the gun and exactly its rounds, once, gone on the host
        s = take(client, host, f'drop {did}', at, hy, hang,
                 rf'drop: drop {did} granted to player 1 \({rounds} rounds\), pool (-?\d+) -> (-?\d+)',
                 rf'drop: drop {did} given to player 1')
        g = client.find(rf'drop: drop {did} granted to player 1 \({rounds} rounds\), pool (-?\d+) -> (-?\d+)', s['client'])
        before, after = int(g.group(1)), int(g.group(2))
        scheck('2. the client gets exactly the dropped rounds', after - before == rounds, f'pool {before} -> {after}')
        mark = len(host.lines)
        warp(host, at[0], hy, at[2], hang)
        pause(3.0)
        scheck('2. taken once: the host finds nothing there', not host.find(rf'drop: drop {did} (taken here|granted)', mark))
        # the host goes back to its start: standing on the client's spot, it took the client's
        # next drop as it landed, before it ever rested (a race on a loaded computer)
        warp(host, hx, hy, hz, hang)
        # 3. the client drops it back: the host spawns it, the host takes it, gone on the client
        cheat(client, 'hold8', r'cheathook: hold item 8')
        ready_to_drop(client, 1, 8)
        since = {c.name: len(c.lines) for c in copies}
        may, d = dropgun(client, 1)
        client.hook('gevr_warp.txt', f'at {back[0]:.0f} {back[1]:.0f} {back[2]:.0f} {hang:.1f}')   # away, before 1.5 s
        scheck('3. the client may drop the KF7', may[0] == 1 and may[1] == 8, f'may {may[0]}, item {may[1]}')
        if d is None:
            return
        item, hand, rounds2, mag0, mag1, pool0, pool1, dual = d
        scheck('3. the client\'s drop: its magazine, or one clip from the pool, never more than it had',
               rounds2 > 0 and rounds2 + (mag1 if mag1 > 0 else 0) + pool1 == mag0 + pool0,
               f'{rounds2} rounds, magazine {mag0} -> {mag1}, pool {pool0} -> {pool1}')
        did2, at2 = drop_spot(host, since, 1, rounds2)
        wait('the client sees its own drop', lambda: client.find(
            rf'drop: drop {did2} of player 1 \(item 8, {rounds2} rounds\) spawned here, as on the host', since['client']), 20)
        pause(1.0)
        scheck('3. the dropper does not take its own drop back at once',
               not client.find(rf'drop: drop {did2} granted', since['client']))
        r0 = all_rounds(host, 3)
        take(host, client, f'drop {did2}', at2, hy, hang, rf'drop: drop {did2} taken here by player 0 \({rounds2} rounds\)',
             rf'drop: drop {did2} taken by player 0: this copy goes')
        pause(1.0)
        r1 = all_rounds(host, 3)
        scheck('3. the host gets exactly the dropped rounds', r1 - r0 == rounds2, f'rifle rounds {r0} -> {r1}')
        # 4. the host turns the rule off (the pause window's DROP WEAPON row, the hook's "drop 0"): nobody
        # drops. Both hold a gun ready to drop first, so the rule is the only thing that says no; each
        # check waits for the rule's arrival on that screen, never for time
        cheat(host, 'hold8', r'cheathook: hold item 8')
        cheat(client, 'hold4 ammo1_20', r'cheathook: ammo type 1 -> \d+')
        ready_to_drop(host, 0, 8)
        ready_to_drop(client, 1, 4)
        set_drop_rule(False)
        may_h, d_h = dropgun(host, 0)
        may_c, d_c = dropgun(client, 1)
        scheck('4. with the rule off neither player may drop', may_h[0] == 0 and may_c[0] == 0 and d_h is None and d_c is None,
               f'host may {may_h[0]}, client may {may_c[0]}')
        set_drop_rule(True)
        may_c, d_c = dropgun(client, 1)   # at once: no window after the rule arrives
        scheck('4. turned back on, the client drops again', may_c[0] == 1 and d_c is not None, f'client may {may_c[0]}')
        # 5. the dropper's own drop: never taken back standing still, taken walking away and back;
        # a teammate takes one at once. Facing 45 degrees left of the start, a wall stops the toss
        # within reach (about 30 units off)
        wall = (hx, hy, hz, hang + 45)
        away = (hx + ahead[0] * 250, hy, hz + ahead[1] * 250)   # down the open floor ahead, 230 off the gun

        def line_at(c, rx, since):
            return next((i for i in range(since, len(c.lines)) if re.search(rx, c.lines[i])), None)

        def stand_still_then_walk_back(dropper, other, p, label):
            warp(other, *back, hang)
            warp(dropper, *wall)
            cheat(dropper, 'hold8 ammo3_40', r'cheathook: ammo type 3 -> \d+')
            ready_to_drop(dropper, p, 8)
            since = {c.name: len(c.lines) for c in copies}
            may, d = dropgun(dropper, p)
            if d is None:
                scheck(f'5. {label} drops a KF7 by the wall', False, f'may {may[0]}')
                return
            rounds5 = d[2]
            did, at = drop_spot(host, since, p, rounds5)
            sx, sy, sz, _ = where(dropper)
            off = math.hypot(at[0] - sx, at[2] - sz)
            scheck(f'5. {label}\'s drop rests within its reach', off <= 90, f'{off:.0f} units off')
            pause(5.0)
            left_rx = rf'drop: drop {did}: player {p} left its reach'
            took_rx = rf'drop: drop {did} (taken here by player {p}|given to player {p}|granted to player {p})'
            scheck(f'5. {label} stands by its drop for 5 s: never taken back',
                   not host.find(took_rx, since['host']) and not dropper.find(took_rx, since[dropper.name])
                   and not host.find(left_rx, since['host']),
                   f'{off:.0f} units off')
            r0 = all_rounds(dropper, 3)
            warp(dropper, *away, hang)
            wait(f'the host sees {label} leave drop {did}', lambda: host.find(left_rx, since['host']), 20)
            if dropper is client:
                wait('the client hears it', lambda: client.find(left_rx + r', as on the host', since['client']), 20)
            warp(dropper, *wall)
            if dropper is host:
                wait(f'{label} walks back onto it', lambda: host.find(rf'drop: drop {did} taken here by player 0', since['host']), 20)
                wait('the client\'s copy goes', lambda: client.find(rf'drop: drop {did} taken by player 0: this copy goes',
                                                                       since['client']), 20)
            else:
                wait(f'{label} walks back onto it', lambda: client.find(rf'drop: drop {did} granted to player 1', since['client']), 20)
                wait('the host gave it', lambda: host.find(rf'drop: drop {did} given to player 1', since['host']), 20)
            pause(1.0)
            r1 = all_rounds(dropper, 3)
            scheck(f'5. {label} walks away and back: its drop again, exactly its rounds', r1 - r0 == rounds5,
                   f'rifle rounds {r0} -> {r1} ({rounds5} dropped)')

        stand_still_then_walk_back(host, client, 0, 'the host')
        stand_still_then_walk_back(client, host, 1, 'the client')
        # a teammate in the toss's way takes it at once: before it rests, well inside 1.5 s
        warp(host, hx, hy, hz, hang)
        warp(client, hx + ahead[0] * 120, hy, hz + ahead[1] * 120, hang + 180)
        cheat(host, 'hold8 ammo3_40', r'cheathook: ammo type 3 -> \d+')
        ready_to_drop(host, 0, 8)
        since = {c.name: len(c.lines) for c in copies}
        may, d = dropgun(host, 0)
        spawn_rx = r'drop: drop (\d+) of player 0 \(item 8, \d+ rounds\) spawned at'
        wait('the host spawns the drop', lambda: host.find(spawn_rx, since['host']), 20)
        did = int(host.find(spawn_rx, since['host']).group(1))
        wait('the teammate takes it', lambda: host.find(rf'drop: drop {did} given to player 1', since['host']), 20)
        given = line_at(host, rf'drop: drop {did} given to player 1', since['host'])
        rests = line_at(host, rf'drop: drop {did} rests at', since['host'])
        scheck('5. a teammate takes a drop at once (in flight, before it rests)', rests is None or given < rests,
               f'given at line {given}, rests at line {rests}')
        pause(2.0)

        # 6. drop, take it back, drop again, three times each (owner, 2026-12-20: on the PC, the gun
        # taken back could not be dropped again; in VR nothing dropped after a weapon switch). Only
        # the game's own switches between drops - the drop's to the next gun, the A tap back to
        # the KF7 (gun.c gunRequestHandWeaponChange) - never the hold cheat, whose equip cleared
        # the switch flag the drop misread. Every round stays someone's: none made, none lost.

        def drop_soon(c, p, item, secs=10):
            """c's player may drop item within secs (its switch over): asks candrop, never presses"""
            rx = rf'cheathook: candrop: player {p} may drop (\d+) \(item (-?\d+)\)'
            end = time.time() + secs
            while True:
                m = cheat(c, 'candrop', rx)
                if m.group(1) == '1' and int(m.group(2)) == item:
                    return True, m.group(0)
                if time.time() > end:
                    return False, m.group(0)
                pause(0.3)

        def again_and_again(dropper, other, p, label, times=3):
            warp(other, *back, hang)
            warp(dropper, *wall)
            cheat(dropper, 'hold4 hold8 ammo3_40 ammo1_20', r'cheathook: ammo type 1 -> \d+')   # a PP7 carried, the KF7 in hand
            ready_to_drop(dropper, p, 8)
            total0, other0 = all_rounds(dropper, 3), all_rounds(other, 3)
            for n in range(1, times + 1):
                if n > 1:
                    pause(1.0)   # a pickup's own switch to the KF7, if it makes one, is under way
                    for _ in range(6):   # A, the game's next-weapon tap (advance_through_inventory), to the KF7
                        m = cheat(dropper, 'candrop', rf'cheathook: candrop: player {p} may drop \d+ \(item (-?\d+)\)')
                        if int(m.group(1)) == 8:
                            break
                        dropper.script('0 pad a 120')
                        pause(1.5)
                    ok, said = drop_soon(dropper, p, 8)
                    scheck(f'6. {label} took its KF7 back: it may drop it again (drop {n})', ok, said)
                    if not ok:
                        return
                since = {c.name: len(c.lines) for c in copies}
                may, d = dropgun(dropper, p)
                if d is None:
                    scheck(f'6. {label} drops the KF7 (drop {n})', False, f'may {may[0]}, item {may[1]}')
                    return
                rounds = d[2]
                did, at = drop_spot(host, since, p, rounds)
                mid = all_rounds(dropper, 3)
                scheck(f'6. {label}\'s drop {n} carries {rounds} rounds, all from its own', mid == total0 - rounds,
                       f'rifle rounds {total0} -> {mid}')
                left_rx = rf'drop: drop {did}: player {p} left its reach'
                warp(dropper, *away, hang)
                wait(f'the host sees {label} leave drop {did}', lambda: host.find(left_rx, since['host']), 20)
                if dropper is client:
                    wait('the client hears it', lambda: client.find(left_rx + r', as on the host', since['client']), 20)
                warp(dropper, *wall)
                if dropper is host:
                    wait(f'{label} takes drop {did} back', lambda: host.find(rf'drop: drop {did} taken here by player 0', since['host']), 20)
                    wait('the client\'s copy goes', lambda: client.find(rf'drop: drop {did} taken by player 0: this copy goes',
                                                                           since['client']), 20)
                else:
                    wait(f'{label} takes drop {did} back', lambda: client.find(rf'drop: drop {did} granted to player 1', since['client']), 20)
                    wait('the host gave it', lambda: host.find(rf'drop: drop {did} given to player 1', since['host']), 20)
                pause(1.0)
                total, oth = all_rounds(dropper, 3), all_rounds(other, 3)
                scheck(f'6. {label} took drop {n} back: every rifle round its own again, none made',
                       total == total0 and oth == other0, f'{label} {total0} -> {total}, the other {other0} -> {oth}')

        warp(host, hx, hy, hz, hang)
        again_and_again(host, client, 0, 'the host')
        again_and_again(client, host, 1, 'the client')
        # 7. a pad's right stick click: held a second it is the view's and drops nothing, a tap drops
        warp(host, hx, hy, hz, hang)
        cheat(host, 'hold8 ammo3_40', r'cheathook: ammo type 3 -> \d+')
        ready_to_drop(host, 0, 8)
        mark = len(host.lines)
        for view in ('Diorama', 'First person'):
            host.script('0 pad rightstick 1300')
            wait(f'the click held: {view}', lambda: host.find(rf'view -> View: {view}', mark), 20)
            pause(1.0)
        scheck('7. the right stick click held switches the view and drops nothing', not host.find(DROP_RX.format(p=0), mark))
        host.script('0 pad rightstick 150')
        pause(2.5)
        scheck('7. a tap of it drops the gun', host.find(DROP_RX.format(p=0), mark) is not None)

    def carried_key():
        """the first guard carrying a key or keycard: (guard index, setup index, type, (x, y, z))"""
        since = len(host.lines)
        cheat(host, 'carried', r'cheathook: carried: \d+ things')
        for m in host.findall(r'cheathook: carried: guard (\d+) \(chrnum \d+\) at (\S+) (\S+) (\S+): setup object (\d+), '
                              r'type (\d+), item (-?\d+)', since):
            if int(m.group(6)) == 4 or int(m.group(7)) in (81, 82, 83):   # PROPDEF_KEY, ITEM_KEYCARD/YALE/BOLT
                return int(m.group(1)), int(m.group(5)), int(m.group(6)), tuple(float(v) for v in m.groups()[1:4])
        raise Stop('no guard here carries a key or keycard')

    def carried(c):
        """the setup objects c's guards carry out of their hands, as c's world has them: sorted (setup, type)"""
        since = len(c.lines)
        cheat(c, 'carried', r'cheathook: carried: \d+ things')
        return sorted((int(m.group(1)), int(m.group(2))) for m in c.findall(
            r'cheathook: carried: guard \d+ \(chrnum -?\d+\) at \S+ \S+ \S+: setup object (\d+), type (\d+)', since))

    def same_carried(label):
        """every setup object a guard carries on the host, a guard carries on the client, and the other way:
        a list that gives a guard one (AI_ChrEquipObject: Facility's Dr. Doak takes the decoder) runs on
        the host only"""
        a, b = carried(host), carried(client)
        only_h = [k for k in a if k not in b]
        only_c = [k for k in b if k not in a]
        scheck(label, a == b, f'host {len(a)}, client {len(b)} carried'
               + (f'; only the host: {only_h}' if only_h else '') + (f'; only the client: {only_c}' if only_c else ''))

    def keydrop():
        invincible()
        starts = {c.name: where(c) for c in copies}
        guard, index, typ, (gx, gy, gz) = carried_key()
        log(f'  guard {guard} carries setup object {index} (type {typ}) at {gx:.0f} {gy:.0f} {gz:.0f}')
        warp(host, gx + 150, gy, gz, facing(gx + 150, gz, gx, gz))
        warp(client, gx + 150, gy, gz + 80, facing(gx + 150, gz + 80, gx, gz))
        mark = {c.name: len(c.lines) for c in copies}
        cheat(host, 'kill300', r'cheathook: kill 300: [1-9]')
        wait('the key at rest on the host', lambda: (index, typ) in rests(host, mark['host']), 25)
        pause(3.0)
        scheck('2. the client\'s guard lets go of its copy',
               client.find(rf'coop: a guard lets go of setup object {index}, as on the host', mark['client']))
        said = settled_check('2. the key lies where the host\'s does', mark['host'], mark['client'])
        same_world('2. the same things lying on both screens', guns(host), guns(client))
        same_carried('2. the same things carried on both screens')
        for c in copies:
            log(f'  shot {shot(c, f"keydrop_{c.name}")}')
        for c in copies:
            if not warp(c, *starts[c.name]):
                raise Stop(f'{c.name}: could not return to the start before knocking the key')
        pause(1.0)
        # 3. a knocked key: the client shoots it, the host knocks it for both
        mark = {c.name: len(c.lines) for c in copies}
        cheat(client, f'knockidx{index}', r'cheathook: knock: ')
        wait('the knock on the host', lambda: host.find(rf"guard {index}'s gun \(hand {typ}\) knocked by a shot", mark['host']), 10)
        wait('the knock flies on the client', lambda: client.find(r'knocked on the host: flies from', mark['client']), 10)
        wait('the key at rest again on the host', lambda: (index, typ) in rests(host, mark['host']), 25)
        pause(3.0)
        said = settled_check('3. a knocked key lies where the host\'s does', mark['host'], mark['client'])
        same_world('3. the same things lying after the knock', guns(host), guns(client))
        if (index, typ) not in said:
            return
        at = said[(index, typ)]
        since = {c.name: len(c.lines) for c in copies}
        warp(client, at[0], gy, at[2], 0.0)
        wait('the client takes the key', lambda: client.find(rf'object tx: index 0x{index:04x} type {typ} action 1', since['client']), 10)
        wait('the host\'s copy goes', lambda: host.find(rf'object rx: slot 1 index 0x{index:04x} action 1', since['host']), 10)
        pause(1.0)
        warp(host, at[0], gy, at[2], 0.0)
        pause(3.0)
        scheck('2. taken once: the host finds no key there',
               not host.find(rf'object tx: index 0x{index:04x}', since['host']))
        same_world('2. after the pickup, the same things on both screens', guns(host), guns(client))

    def inventory(c):
        """c's things as its watch lists them: [(name, the item in the hand, setup index)]"""
        since = len(c.lines)
        cheat(c, 'inv', r'cheathook: inv: player \d+: \d+ things')
        return [(m.group(1), int(m.group(2)), int(m.group(3)))
                for m in c.findall(r"cheathook: inv: player \d+ has '(.*?)' item (\d+) setup (-?\d+)", since)]

    def locks(c):
        """the level's locked doors on c's screen: {setup index: (keyflags, (x, y, z), open, state, tried)}"""
        since = len(c.lines)
        cheat(c, 'locks', r'cheathook: locks: \d+$')
        return {int(m.group(1)): (int(m.group(2), 16), tuple(float(v) for v in m.groups()[2:5]), float(m.group(6)),
                                  int(m.group(7)), m.group(8) == '1')
                for m in c.findall(r'cheathook: locks: door (\d+) keyflags 0x([0-9a-f]+) at (\S+) (\S+) (\S+) '
                                   r'open (\S+) state (\d+) tried (\d)', since)}

    def guards_key(c, index):
        """the guard carrying setup object index dies on the host and c takes it from the floor"""
        since = len(host.lines)
        cheat(host, 'carried', r'cheathook: carried: \d+ things')
        m = host.find(rf'cheathook: carried: guard \d+ \(chrnum \d+\) at (\S+) (\S+) (\S+): setup object {index}, type 4', since)
        if not m:
            raise Stop(f'no guard carries key {index}')
        gx, gy, gz = (float(v) for v in m.groups())
        away = where(c)
        for dx, dz in ((400, 0), (-400, 0), (0, 400), (0, -400)):   # out of the key's reach as it falls
            if warp(host, gx + dx, gy, gz + dz, facing(gx + dx, gz + dz, gx, gz)):
                hx, _, hz, _ = where(host)
                if 250 < math.hypot(hx - gx, hz - gz) < 550:
                    break
        mark = len(host.lines)
        cheat(host, 'kill600', r'cheathook: kill 600: [1-9]')
        wait(f'key {index} at rest on the host', lambda: (index, 4) in rests(host, mark), 25)
        x, _, z = rests(host, mark)[(index, 4)]
        warp(host, *away)
        pause(1.0)
        mark = {k.name: len(k.lines) for k in copies}
        warp(c, x, gy, z, 0.0)
        wait(f'{c.name} takes key {index}', lambda: c.find(rf'object tx: index 0x{index:04x} type 4 action 1', mark[c.name]), 15)
        pause(1.0)
        warp(c, *away)

    SAFE = 0x30   # Bunker II's safe door: the one lock in the 20 missions that takes two keys (232 and 225)

    def spots_by(c, x, y, z):
        """c stands beside x, y, z and looks at it, from each side with room to stand, nearest first"""
        for off in (90, 150):
            for dx, dz in ((0, off), (0, -off), (off, 0), (-off, 0)):
                if not warp(c, x + dx, y, z + dz, facing(x + dx, z + dz, x, z)):
                    continue
                fx, fy, fz, _ = where(c)   # a wall beside it moves the spot: face it from there
                if math.hypot(x - fx, z - fz) < 195 and warp(c, fx, fy, fz, facing(fx, fz, x, z)):
                    pause(0.5)
                    yield fx, fz

    def try_door(c, index):
        """c walks up to locked door index and presses B: 'open', 'locked' or 'not reached'"""
        for _ in spots_by(c, *locks(c)[index][1]):
            c.script('0 pad b 150')
            pause(1.5)
            _, _, opened, state, tried = locks(c)[index]
            if opened > 0 or state != 0:
                return 'open'
            if tried:
                return 'locked'
        return 'not reached'

    def hold_from_watch(c, setup):
        """c opens its watch, goes to setup object's line on the inventory page and presses A, as a
        player does: the item then in its hand"""
        things = inventory(c)
        line = [t[2] for t in things].index(setup)
        c.script('0 pad start 100', '2500 pad dpright 100',
                 *(f'{4000 + 600 * i} pad dpdown 60' for i in range(line + 1)),
                 f'{4600 + 600 * (line + 1)} shot watch_{c.name}', f'{5200 + 600 * (line + 1)} pad a 100',
                 f'{6500 + 600 * (line + 1)} pad start 100')
        pause(9.5 + 0.6 * (line + 1))
        return int(cheat(c, 'inv', r'cheathook: inv: player \d+: \d+ things, item (-?\d+) in hand').group(1))

    def the_safe():
        """Bunker II's safe, its setup index"""
        safe = [i for i, d in locks(host).items() if d[0] == SAFE]
        if len(safe) != 1:
            raise Stop('no door takes two keys here (--level 27)')
        return safe[0]

    def has_both_keys(c, label):
        things = inventory(c)
        log(f'  {c.name} holds {things}')
        held = sorted((setup, name, item) for name, item, setup in things if setup >= 0)
        scheck(f'2. {label}', [h[0] for h in held] == [225, 232] and all(n not in ('', '-', '.') and item > 0 for _, n, item in held),
               ', '.join(f"'{n}' item {item} (setup object {i})" for i, n, item in held) or 'none held')

    def keys():
        invincible()
        safe = the_safe()
        guards_key(host, 232)
        log(f'  shot {shot(client, "teammate_took_it")}')
        guards_key(client, 225)
        for c in copies:
            has_both_keys(c, f'the {c.name} has both keys, its own and its teammate\'s, each with its name')
        for c, setup in ((host, 225), (client, 232)):
            item = [t[1] for t in inventory(c) if t[2] == setup][0]
            held = hold_from_watch(c, setup)
            scheck(f'2. the {c.name} takes its teammate\'s key in the hand from the watch', held == item > 0,
                   f'item {held} of {item}')
        leave()   # and the keys it took stay with the party
        opened = try_door(host, safe)
        log(f'  shot {shot(host, "safe_host")}')
        scheck('2. the client has left with a key it took: the host opens the safe that takes both', opened == 'open', opened)

    def keysjoin():
        invincible()
        safe = the_safe()
        guards_key(host, 232)
        guards_key(host, 225)
        pause(2.0)
        join(client)
        plays(client)
        level_at['client'] = 0
        pause(6.0)   # the roster, twice
        cheat(client, 'invincible', r'cheathook: invincible \(\d+\) on')
        has_both_keys(client, 'a player who joins late has the keys taken before')
        same_carried('2. nor does a guard carry them there still')
        opened = try_door(client, safe)
        log(f'  shot {shot(client, "safe_client")}')
        scheck('2. the joiner opens the safe that takes both', opened == 'open', opened)
        pause(1.0)
        seen = locks(host)[safe]
        scheck('2. and it is open on the host too', seen[2] > 0 or seen[3] != 0, f'open {seen[2]:.2f} state {seen[3]}')

    def launchdata():
        """Aztec's launch computer (list 0x1004) wants the launch protocol data (tag 12) in the hand of
        whoever uses it (tag 15). The client does it all, the host stays at the start."""
        invincible()
        m = cheat(host, 'tag12', r'cheathook: tag 12: type 3 at (\S+) (\S+) (\S+)')
        before = [t[2] for t in inventory(client)]
        got = []
        for _ in spots_by(client, *(float(v) for v in m.groups())):
            got = [t for t in inventory(client) if t[2] not in before]
            if got:
                break
            client.script('0 pad b 150')
            pause(1.5)
        if not got:
            raise Stop('the client could not take the launch protocol data (--level 28)')
        name, item, setup = got[0]
        scheck('2. the launch protocol data has a name on the client\'s watch and can be chosen',
               name not in ('', '-', '.') and item > 0, f"'{name}' item {item}")
        pause(0.5)
        scheck('2. the host has it too', got[0] in inventory(host), f'{[t for t in inventory(host) if t[2] >= 0]}')
        held = hold_from_watch(client, setup)
        scheck('2. the client takes it in the hand from the watch', held == item > 0, f'item {held} of {item}')
        m = cheat(host, 'tag15', r'cheathook: tag 15: type 3 at (\S+) (\S+) (\S+)')
        mark = len(client.lines)
        used = False
        for _ in spots_by(client, *(float(v) for v in m.groups())):
            client.script('0 axis righttrigger 1 400')
            pause(1.5)
            used = client.find(r'uses a gadget on tagged object 15', mark) is not None
            if used:
                break
        pause(8.0)   # the list's message, then 5 s
        flags = int(cheat(host, 'flags', r'cheathook: flags 0x([0-9a-f]+)').group(1), 16)
        scheck('2. the launch computer takes it from the client', used and flags & 0x2000,
               f'{"used" if used else "never used"}, the host\'s mission flags 0x{flags:x}')
        for c in copies:
            log(f'  shot {shot(c, f"launchdata_{c.name}")}')

    def shotpickup():
        invincible()
        lying = [g for g in guns(host) if g[2] >= 0]
        if not lying:
            raise Stop('no setup pickup lying within 30 m of the start')
        typ, item, index, (px, py, pz) = lying[0]
        log(f'  setup object {index} (type {typ}, item {item}) at {px:.0f} {py:.0f} {pz:.0f}')
        for who in (host, client):
            mark = {c.name: len(c.lines) for c in copies}
            now = [g for g in guns(host) if g[2] == index]
            px, py, pz = now[0][3]
            warp(who, px + 300, py, pz, facing(px + 300, pz, px, pz))
            cheat(who, f'knockidx{index}', r'cheathook: knock: ')
            wait(f'{who.name}\'s shot knocks it on the host',
                 lambda: host.find(rf"guard {index}'s gun \(hand {typ}\) knocked by a shot", mark['host']), 10)
            wait('the knock flies on the client', lambda: client.find(r'knocked on the host: flies from', mark['client']), 10)
            wait('at rest again on the host', lambda: (index, typ) in rests(host, mark['host']), 25)
            pause(3.0)
            settled_check(f'3. knocked by the {who.name}: it lies where the host\'s does', mark['host'], mark['client'])
            same_world(f'3. knocked by the {who.name}: the same things lying', guns(host), guns(client))

    def latejoin():
        invincible()
        # the guards away from the start: a joiner may come in at a pad there
        sx, sy, sz, sang = where(host)
        warp(host, sx - math.sin(math.radians(sang)) * 1100, sy, sz - math.cos(math.radians(sang)) * 1100, sang)
        hx, hy, hz, hang = armed_guards()
        mark = len(host.lines)
        cheat(host, 'kill900', r'cheathook: kill 900: [1-9]')
        wait('the guns at rest on the host', lambda: len(rests(host, mark)) >= 2, 25)
        pause(2.0)
        said = rests(host, mark)
        (g, h), at = next(iter(said.items()))
        since = len(host.lines)
        warp(host, at[0], hy, at[2], hang)
        wait('the host takes one', lambda: host.find(rf"player 0 took guard {g}'s gun \(hand {h}\)", since), 10)
        # the host stands well off: the joiner comes in beside it, not onto the guns
        warp(host, hx - math.sin(math.radians(hang)) * 1200, hy, hz - math.cos(math.radians(hang)) * 1200, hang)
        pause(2.0)
        join(client)
        plays(client)
        level_at['client'] = 0
        pause(12.0)   # the roster, twice
        lies = client.findall(r"coop: guard (\d+): this copy lies where the host's does, (\S+) (\S+) (\S+)")
        taken = host.findall(r"player 0 took guard \d+'s gun", mark)
        scheck('4. the joiner is told where the guns lie', len(lies) >= len(said) - len(taken),
               f'{len(said)} guns dropped, {len(taken)} taken; {len(lies)} put down on the joiner')
        listed = {c.name: guns(c) for c in copies}
        centre = (sum(p[0] for p in said.values()) / len(said), sum(p[2] for p in said.values()) / len(said))
        same_world('4. the joiner\'s guns lie where the host\'s do', listed['host'], listed['client'], near=centre)
        back = [p for p in listed['client'] if p[2] < 0 and math.dist(p[3][::2], at[::2]) < 30]
        scheck('4. the taken gun is not on the joiner\'s screen', not back,
               f'{len(back)} guns within 30 of where it lay')
        for c in copies:
            log(f'  shot {shot(c, f"latejoin_{c.name}")}')

    def door():
        invincible()
        m = cheat(host, 'tag38', r'cheathook: tag 38: type 1 at (\S+) (\S+) (\S+)')
        dx, dy, dz = (float(v) for v in m.groups())
        # the door's two sides: the axis along which a player 150 off is in front, and behind
        sides = None
        for ax in ((150, 0), (0, 150)):
            seen = []
            for sign in (1, -1):
                if warp(client, dx + sign * ax[0], dy, dz + sign * ax[1], facing(dx + sign * ax[0], dz + sign * ax[1], dx, dz)):
                    seen.append(cheat(client, 'tag38', r'cheathook: tag 38: this player is (in front of|behind) it').group(1))
            if len(seen) == 2 and seen[0] != seen[1]:
                sides = ax
                break
        if not sides:
            raise Stop('the door\'s sides not found')
        near = (dx + sides[0] * 0.8, dz + sides[1] * 0.8)
        far = (dx - sides[0], dz - sides[1])
        # the host waits on the decoder's side, 8 m off the door
        warp(host, dx + sides[0] * 5.3, dy, dz + sides[1] * 5.3, facing(dx + sides[0] * 5.3, dz + sides[1] * 5.3, dx, dz))
        cheat(client, 'hold38', r'cheathook: hold item 38')
        warp(client, near[0], dy, near[1], facing(near[0], near[1], dx, dz))
        pause(1.5)
        mark = {c.name: len(c.lines) for c in copies}
        client.script('0 axis righttrigger 1 400')
        wait('the client uses the decoder', lambda: client.find(r'uses a gadget on tagged object 38', mark['client']), 10)
        wait('the host\'s list opens the door and holds it',
             lambda: host.find(r'locked door .* held open until the party is through', mark['host']), 20)
        opened = time.time()
        pause(2.0)
        warp(client, far[0], dy, far[1], facing(far[0], far[1], dx, dz))
        while time.time() - opened < 22.0:
            pause(0.5)
        state = {}
        for c in copies:
            m = cheat(c, 'tag38', r'cheathook: tag 38: type 1 .* open (\S+) state (\d+)')
            state[c.name] = (float(m.group(1)), int(m.group(2)))
            log(f'  shot {shot(c, f"door_open_{c.name}")}')
        scheck('6. 22 s on, the door is open on both screens', all(v[0] > 0.9 for v in state.values()),
               ', '.join(f'{k} open {v[0]:.2f} state {v[1]}' for k, v in state.items()))
        # no guard in the doorway when it may shut: a door never shuts on one, and since
        # #393 the level's guards chase the invincible pair to it (one stood in it at
        # Secret Agent, 2026-12-02, and the door rightly stayed open)
        cheat(host, 'kill2500', r'cheathook: kill 2500: \d+ guards')
        mark = {c.name: len(c.lines) for c in copies}
        warp(host, far[0] - sides[1] * 0.5, dy, far[1] + sides[0] * 0.5, facing(far[0], far[1], dx, dz))
        wait('the host is through: the door may shut',
             lambda: host.find(r'locked door .*: the party is through, it shuts', mark['host']), 10)
        pause(5.0)
        state = {}
        for c in copies:
            m = cheat(c, 'tag38', r'cheathook: tag 38: type 1 .* keyflags (\S+) open (\S+) state (\d+)')
            state[c.name] = (m.group(1), float(m.group(2)), int(m.group(3)))
            log(f'  shot {shot(c, f"door_shut_{c.name}")}')
        scheck('6. then it shuts on both screens, still locked', all(v[1] < 0.5 and v[0] != '0x0' for v in state.values()),
               ', '.join(f'{k} keyflags {v[0]} open {v[1]:.2f} state {v[2]}' for k, v in state.items()))

    def hatch():
        # #393: Train's floor panel (door 371) falls once its 20 bolts (372..410) are gone.
        # The client cuts them with the watch laser (the laseridx hook: objHit's damage, the
        # client's own player number): the bolts go and the panel falls on both screens.
        invincible()
        m = cheat(host, 'objidx371', r'cheathook: obj 371: type (\d+) destroyed \d+ open (\S+) state (\d+) at (\S+) (\S+) (\S+)')
        if int(m.group(1)) != 1:
            raise Stop(f'setup object 371 is type {m.group(1)}, not Train\'s floor panel (a door)')
        px, py, pz = (float(v) for v in m.groups()[3:])
        # the host stays at the start, carriages away (as in the report); the client cuts
        hx, hy, hz, hang = where(host)
        log(f'  the host waits {math.dist((hx, hz), (px, pz)) / 100:.0f} m off the panel')
        warp(client, px - 250, py, pz, facing(px - 250, pz, px, pz))
        pause(1.0)
        bolts = list(range(372, 411, 2))
        mark = {c.name: len(c.lines) for c in copies}
        cut = 0
        for b in bolts:
            r = cheat(client, f'laseridx{b}', rf'cheathook: laser: player \d+, setup object {b}: (\w+)')
            cut += r.group(1) == 'destroyed'
        scheck('8. the client\'s laser cuts every bolt on its own screen', cut == len(bolts), f'{cut} of {len(bolts)}')
        pause(4.0)
        d = cheat(host, 'objidx371', r'cheathook: obj 371: .* opened (\d)')
        log(f'  far off, the host panel has {"" if d.group(1) == "1" else "not "}fallen')
        warp(host, px + 250, py, pz, facing(px + 250, pz, px, pz))
        pause(3.0)
        state = {}
        for c in copies:
            # a cut bolt is removed (its flags2 0x2000): "none", or still there destroyed
            gone = sum(cheat(c, f'objidx{b}', rf'cheathook: obj {b}: (none|type \d+ destroyed [1-9])|cheathook: obj {b}: type')
                       .group(1) is not None for b in bolts)
            d = cheat(c, 'objidx371', r'cheathook: obj 371: type \d+ destroyed \d+ open (\S+) state (\d+) .* opened (\d)')
            state[c.name] = (gone, float(d.group(1)), int(d.group(2)), int(d.group(3)))
            log(f'  shot {shot(c, f"hatch_{c.name}")}')
        detail = ', '.join(f'{k}: {v[0]} bolts gone, panel open {v[1]:.2f} state {v[2]} fallen {v[3]}' for k, v in state.items())
        scheck('8. the bolts the client cut are gone on the host too', state['host'][0] == len(bolts), detail)
        scheck('8. the panel has fallen on both screens', all(v[3] for v in state.values()), detail)
        rx = host.findall(r'object rx: slot \d+ index 0x\w+ type \d+ destroyed by \d+', mark['host'])
        log(f'  host received {len(rx)} destroyed bolts')

    def faraway():
        # #393 ("AI becomes braindead when players are far from each other"): six armed
        # guards chase the client 25-40 m behind the host, who faces away. On the host,
        # which runs them, they animate, attack and count as on screen by the client's
        # view pass (lv.c gevrViewPass), none sliding in magic mode. Passed on the 0.5.34
        # batch: the rig did not reproduce the report this way (2026-12-01).
        invincible()
        hx, hy, hz, hang = where(host)
        fx, fz = math.sin(math.radians(hang)), math.cos(math.radians(hang))
        # a spot behind the host where the host has the client's copy on a floor tile
        # (its view pass needs one, lv.c gevrViewPass)
        spot = None
        for back in (4000, 3000, 2500, 2000, 1500):
            bx, bz = hx - fx * back, hz - fz * back
            if not warp(client, bx, hy, bz, hang):
                continue
            mark = len(host.lines)
            wait('the host places the client', lambda: host.find(r'net: remote 1 at .* tile room', mark), 8)
            if host.find(r'net: remote 1 at .* tile room (\d+)', mark):
                spot = (bx, bz, back)
                break
        if not spot:
            raise Stop('no floor behind the host where the host tracks the client')
        warp(host, spot[0], hy, spot[1], hang)
        cheat(host, 'spawn6', r'cheathook: spawn 6: (\d+) guards')
        warp(host, hx, hy, hz, hang)
        log(f'  guards and the client {spot[2] / 100:.0f} m behind the host, who faces away')
        pause(2.0)
        # they chase the client (the nearest player), who turns slowly on the spot; the
        # host samples them as it goes
        cheat(host, 'chasenear1', r'cheathook: chase 1: (\d+) guards')
        client.script('0 axis rightx 0.35 9000')
        samples = []
        for _ in range(12):
            m = cheat(host, 'nearslot1', r'cheathook: near 1: (\d+) guards')
            n = int(m.group(1))
            rows = host.findall(r'cheathook: near 1: guard (\d+) act (\d+) onscreen (\d) frame (\S+) magic (\d)')
            samples.append({int(r.group(1)): (int(r.group(2)), int(r.group(3)), float(r.group(4)), int(r.group(5)))
                            for r in (rows[-n:] if n else [])})
            pause(0.5)
        guards = set().union(*samples) if samples else set()
        rows = [s[g] for s in samples for g in s]
        onscreen = sum(1 for r in rows if r[1])
        attacking = {g for s in samples for g in s if s[g][0] in (8, 9, 10, 11, 13, 15)}   # ACT_ATTACK..SIDESTEP, RUNPOS, GOPOS
        frames = {g: {s[g][2] for s in samples if g in s} for g in guards}
        moving = [g for g in guards if len(frames[g]) > 1]
        magic = {g for s in samples for g in s if s[g][3]}
        detail = (f'{len(guards)} guards by the client: {len(attacking)} attacking or chasing, {len(moving)} animating, '
                  f'{len(magic)} sliding; on screen in {onscreen} of {len(rows)} samples')
        log('  ' + detail)
        for c in copies:
            log(f'  shot {shot(c, f"faraway_{c.name}")}')
        scheck('12. the guards by the far client attack or chase it, on the host', len(guards) >= 3 and len(attacking) >= 3, detail)
        scheck('12. and animate there, none sliding in magic mode', moving and len(moving) == len(guards) and not magic, detail)
        scheck('12. and count as on screen by its view most of the time', rows and onscreen >= 0.5 * len(rows), detail)

    def guardaim():
        # #410 ("the enemies make a strange 'no' gesture", online co-op): a guard firing at
        # the client swung its torso from one aim limit to the other (80 degrees) and back
        # several times a second, its rifle's point read from another view's matrices. The
        # host runs the guards; their torso twist (aimendsideback) goes to every screen.
        # Four armed guards chase the client 15-30 m from the host; the host samples their
        # twist for 180 frames facing away from them, then facing them, then with the
        # client gone farther than the host (they fire at the host, the client looking on).
        invincible()
        hx, hy, hz, hang = where(host)
        fx, fz = math.sin(math.radians(hang)), math.cos(math.radians(hang))
        spot = None
        for back in (3000, 2500, 2000, 1500):
            bx, bz = hx - fx * back, hz - fz * back
            if not warp(client, bx, hy, bz, hang):
                continue
            mark = len(host.lines)
            wait('the host places the client', lambda: host.find(r'net: remote 1 at .* tile room', mark), 8)
            if host.find(r'net: remote 1 at .* tile room (\d+)', mark):
                spot = (bx, bz, back)
                break
        if not spot:
            raise Stop('no floor behind the host where the host tracks the client')
        # the guards stand in rows in front of whoever spawns them: the host, at the spot
        warp(host, spot[0], hy, spot[1], hang)
        cheat(host, 'spawn4', r'cheathook: spawn 4: (\d+) guards')
        warp(host, hx, hy, hz, hang)
        cheat(host, 'chasenear1', r'cheathook: chase 1: (\d+) guards')
        log(f'  guards and the client {spot[2] / 100:.0f} m from the host')

        def watch(label, slot):
            pause(3.0)   # they reach the player and open fire
            # up to three watches of 180 frames until 60 samples aim: guards still turning from
            # the client warped away had one firing at the host in the first (2026-12-16); a
            # swing in any watch still fails it
            n = samples = aiming = jumps = snaps = 0
            fastest = 0.0
            deepest = -1500.0
            for attempt in range(3):
                since = len(host.lines)
                m = cheat(host, f'aimwatch{slot}', rf'cheathook: aimwatch {slot}: (\d+) guards (\d+) samples (\d+) aiming '
                          rf'fastest (\S+) deg/tick jumps (\d+) snaps (\d+) in a player (\S+)', 30)
                n = max(n, int(m.group(1)))
                samples += int(m.group(2))
                aiming += int(m.group(3))
                fastest = max(fastest, float(m.group(4)))
                jumps += int(m.group(5))
                snaps += int(m.group(6))
                deepest = max(deepest, float(m.group(7)))
                for line in host.lines[since:]:
                    if 'cheathook: aimwatch' in line:
                        log('  ' + line[line.index('cheathook'):])
                if aiming >= 60:
                    break
            # the turn a game tick, between two frames in a row while he aims: a busy computer's
            # slow frames hold more ticks, not faster turns; the aim frames' own snaps (the game
            # resets the twist outside them) are not turns
            detail = (f'{n} guards firing, {aiming} of {samples} samples aiming, fastest {fastest:.2f} deg a tick, '
                      f'{jumps} turns over 20 deg a tick, {snaps} aim-frame snaps; a guard {deepest:.1f} deep '
                      f'in its body at most')
            scheck(f'13. {label}: guards fire at it', n >= 1 and aiming >= 60, detail)
            scheck(f'13. {label}: their torsos turn smoothly, no swing', aiming >= 60 and jumps == 0 and fastest < 20.0, detail)
            # every player's body blocks a guard, as Bond's does (stan.c gevrNetInsidePlayerProp): on the
            # host the guest's once did not, and a guard stood in the guest he fired at, his aim at a
            # target in his own body swinging 40 degrees a tick (2026-12-20). One stopped against it
            # touches it (0 deep); the bug's stood 3 to 40 deep
            scheck(f'13. {label}: no guard stands in its body', deepest <= 1.0, detail)

        watch('the client, the host facing away', 1)
        warp(host, hx, hy, hz, (hang + 180.0) % 360.0)
        watch('the client, the host facing them', 1)
        for c in copies:
            log(f'  shot {shot(c, f"guardaim_{c.name}")}')
        # the client goes 40 m past the guards; they turn on the host (the nearest), who walks up
        warp(client, spot[0] - fx * 4000, hy, spot[1] - fz * 4000, hang)
        warp(host, spot[0] + fx * 600, hy, spot[1] + fz * 600, (hang + 180.0) % 360.0)
        cheat(host, 'chasenear0', r'cheathook: chase 0: (\d+) guards')
        watch('the host, the client away', 0)

    def padjoin():
        # #393 split screen: the host plays alone on the keyboard (its menus took pad 1);
        # pad 1 presses START to join, pad 2 too, then pad 2 is unplugged and plugged in
        # again. Each pad must move its own player, one player a pad, however it reconnects.
        # Their START is held 2.5 s: still down as the game finds the newcomer's pad (joy.c
        # looks every 120 polls, 2 s), it opened their watch and they stood still. A press of
        # 150 ms met that about once in 13 (seen 2026-12-24).
        def players():
            mark = len(host.lines)
            cheat(host, 'players', r'cheathook: players listed')
            got = {}
            for m in host.findall(r'cheathook: player (\d) at (\S+) (\S+) facing (\S+) local (\d)', mark):
                got[int(m.group(1))] = (float(m.group(2)), float(m.group(3)), float(m.group(4)), int(m.group(5)))
            return got

        def local_count(p):
            return sum(1 for v in p.values() if v[3])

        def moved_by(drive, secs=1.5):
            # no guards about: a hit knocks a player back (guests are not invincible)
            cheat(host, 'kill20000', r'cheathook: kill 20000: \d+ guards')
            pause(1.5)   # the last push's coasting over: a baseline at rest
            before = players()
            mark = len(host.lines)
            if drive:
                drive()
                # the live script is read late (pc_testinput tiLiveProbe), later on a busy PC
                wait('the push begins', lambda: host.find(r'input script: \d+ ms: command', mark), 15)
            pause(secs + 1.25)
            after = players()
            d = {i: math.dist(after[i][:2], before[i][:2]) for i in after if i in before}
            log('    moved: ' + ', '.join(f'player {i} {v:.0f}' for i, v in d.items()))
            return [i for i, v in d.items() if v > 40]

        invincible()
        start = len(host.lines)
        host.script('0 key W 400')   # player 1 on the keyboard this stage
        pause(1.5)
        log(f'  alone: {local_count(players())} local players')
        mark = len(host.lines)
        host.script('0 pad start 2500')
        wait('pad 1 asks to join', lambda: host.find(r"input: '.*' asks to join as player 2", mark), 10)
        pause(4.0)
        log(f'  shot {shot(host, "padjoin_p2_joined")}')
        host.script('0 pad a 150')   # its Select Character: the character on show
        pause(3.0)
        p = players()
        log(f'  after pad 1 joined: {local_count(p)} local players; seats: '
            + '; '.join(m.group(0) for m in host.findall(r'input: seat: player \d is .*', mark)))
        two = local_count(p)
        pad1 = moved_by(lambda: host.script('0 axis lefty -1 1500'))
        keys = moved_by(lambda: host.script('0 key S 1500'))   # back: player 2 stands in front
        log(f'  pad 1 moved players {pad1}; the keyboard moved players {keys}')
        log(f'  shot {shot(host, "padjoin_two")}')
        scheck('13. pad 1 joining makes two local players', two == 2, f'{two}')
        scheck('13. pad 1 moves player 2 only, the keyboard player 1 only', pad1 == [1] and keys == [0],
               f'pad 1 moved {pad1}, the keyboard {keys}')

        mark = len(host.lines)
        host.script('0 pad2 start 2500')
        wait('pad 2 asks to join', lambda: host.find(r"input: '.*' asks to join as player 3", mark), 10)
        pause(4.0)
        host.script('0 pad2 a 150')
        pause(3.0)
        three = local_count(players())
        pad2 = moved_by(lambda: host.script('0 axis2 lefty -1 1500'))
        log(f'  after pad 2 joined: {three} local players; pad 2 moved {pad2}')
        scheck('13. pad 2 joining makes three local players', three == 3, f'{three}')
        scheck('13. pad 2 moves player 3 only', pad2 == [2], f'{pad2}')

        mark = len(host.lines)
        host.script('0 unplug 2')
        pause(3.0)
        pause(1.5)
        idle = moved_by(None)                                    # settled first: no one moves
        gone = moved_by(lambda: host.script('0 key D 1500'))   # its seat must not follow the keyboard
        host.script('0 pad2 start 2500')   # plugged in again, START as a returning player would
        pause(3.0)
        again = local_count(players())
        pad2b = moved_by(lambda: host.script('0 axis2 lefty -1 1500'))
        log(f'  after pad 2 came back: {again} local players; it moved {pad2b}; '
            + '; '.join(m.group(0) for m in host.findall(r"input: .*(asks to join|seat:|seats cleared|unplugged).*", mark)))
        log(f'  shot {shot(host, "padjoin_back")}')
        # a fourth: pad 3 joins as player 4 and moves it alone
        mark = len(host.lines)
        host.script('0 pad3 start 2500')
        wait('pad 3 asks to join', lambda: host.find(r"input: '.*' asks to join as player 4", mark), 10)
        pause(4.0)
        host.script('0 pad3 start 150')   # START chooses the character as A does, and is not a pause either
        pause(3.0)
        four = local_count(players())
        pad3 = moved_by(lambda: host.script('0 axis3 lefty -1 1500'))
        log(f'  shot {shot(host, "padjoin_four")}')
        scheck('13. pad 3 joining makes four local players and moves player 4 only', four == 4 and pad3 == [3],
               f'{four} local players, pad 3 moved {pad3}')
        watches = host.findall(r'watch: open.*', start)
        scheck("13. the START that joins, or chooses the character, opens no watch", not watches, f'{len(watches)} opened')
        scheck('13. a seat whose pad is unplugged is not driven by the keyboard', gone == [0],
               f'the keyboard moved {gone} (idle: {idle} moved)')
        scheck('13. a pad plugged in again is the same player, not a new one', again == 3 and pad2b == [2],
               f'{again} local players, it moved {pad2b}')

    def chaselist():
        # #393: the campaigns' chase (global list 0x000D) and Horde's (0x0012) are the cancelled
        # XBLA release's list 0x000D, byte for byte, as a Footsteps cartridge carries it (--xbla,
        # e.g. mario.z64), not the retail cartridge's (--rom). PRINT strings are not kept
        # in the game's global lists (chrai.c d310ItemSize), so they are left out here.
        import zlib

        def cartridge_0d(path):
            rom = Path(path).read_bytes()
            seg = zlib.decompressobj(-15).decompress(rom[0x21990 + 2:])
            return seg[0x800372E0 - 0x80020D90:][:1600]

        def without_prints(b, n):
            out, i = bytearray(), 0
            while len(out) < n and i < len(b):
                out.append(b[i])
                i = b.index(0, i + 1) + 1 if b[i] == 0xAD else i + 1
            return bytes(out)

        game = {}
        for lid in (0x12, 0x0D):
            m = cheat(host, f'list{lid}', rf'cheathook: glist 0x{lid:04x}: (\w+)')
            game[lid] = bytes.fromhex(m.group(1))
        retail = without_prints(cartridge_0d(args.rom), len(game[0x0D]))
        scheck('11. the campaigns\' chase is no longer the retail cartridge\'s', game[0x0D] != retail,
               f'{len(game[0x0D])} bytes')
        if not args.xbla or not Path(args.xbla).is_file():
            scheck('11. the chase is XBLA\'s (--xbla: a Footsteps cartridge)', False, 'no --xbla ROM')
            return
        xbla = without_prints(cartridge_0d(args.xbla), len(game[0x12]))
        scheck('11. Horde\'s chase is the XBLA release\'s, byte for byte', game[0x12] == xbla, f'{len(game[0x12])} bytes')
        scheck('11. the campaigns\' chase is the XBLA release\'s, byte for byte', game[0x0D] == xbla,
               f'{len(game[0x0D])} bytes')

    def blood():
        """The client shoots one guard and the host another. Each gets one burst on both copies."""
        invincible()
        warp(host, 20167, 60, 16893, 180)
        warp(client, 20227, 60, 16893, 180)
        cheat(host, 'spawn3', 'cheathook: spawn 3: 3 guards')
        pause(2)
        for shooter in (client, host):
            marks = [len(c.lines) for c in copies]
            shooter.script('0 capture', '300 move 0 -42 1', '800 shot before', '1000 click 90', '1150 shot hit')
            pause(4)
            events = [[m.groups() for m in c.findall(r'blood: pulse part=(\d+) neck=(\d+) tick=0 ', start)]
                      for c, start in zip(copies, marks)]
            hits = [[m.groups() for m in c.findall(r'blood hit: part=(\d+) fatal=(\d+) seed=(\d+)', start)]
                    for c, start in zip(copies, marks)]
            scheck(f'{shooter.name} hit seen once on both screens',
                   len(hits[0]) == 1 and hits[0] == hits[1] and events == [[('8', '1')]] * 2,
                   f'{hits}, bursts {events}')
            # what the client hears of it (owner 2026-12-23: a guest heard its own shots alone): his
            # cry when the host's shot hit him (its own shot's cry is its own), and his fall
            cries = client.findall(r'guard \d+ cries out, hit on the host', marks[1])
            # (two of the deaths a head hit picks from land without a sound in the game's own table:
            # a sound still to come, or a death that has none; never one the client did not know)
            falls = client.findall(r'guard \d+ falls (?:as on the host: (?:his body lands at frames (-?\d+) and'
                                   r'|a death whose landing has no (sound))|by a death no table has)', marks[1])
            scheck(f"{shooter.name}'s hit: the client hears the guard cry out and fall",
                   len(cries) == (shooter is host) and len(falls) == 1
                   and (falls[0].group(2) is not None or int(falls[0].group(1) or -1) > 0),
                   f'{[m.group(0) for m in cries + falls]}')

    def tracers():
        """a teammate's shots draw their tracer on the other screen, both ways (owner 2026-12-20:
        "can't see coop teammates shot tracers... just their bullet impacts")"""
        invincible()
        item = 8   # the KF7: an automatic, every shot a tracer's chance (gunUpdateAndFire's list)
        for shooter, watcher, s, wn in ((client, host, 1, 0), (host, client, 0, 1)):
            label = f'{shooter.name} fires, {watcher.name} watches'
            cheat(shooter, f'hold{item} ammo3_400', r'cheathook: ammo type 3 -> \d+')
            pause(1.5)
            # side by side, as a party plays: the watcher a metre beside the shooter, both facing
            # the shooter's start heading, into the level (a wall stands close behind Dam's start,
            # and to its sides), so the shot runs past the watcher's shoulder to its far end and
            # no body stands over it. "where" and "at" degrees: ahead is (-sin, cos), 90 faces -x
            sx, sy, sz, sang = where(shooter)
            ax, az = -math.sin(math.radians(sang)), math.cos(math.radians(sang))
            warp(shooter, sx, sy, sz, sang)
            for side in (110, -110, 160, -160):
                if warp(watcher, sx + az * side, sy, sz - ax * side, sang):
                    break
            else:
                scheck(f'{label}: the watcher stands beside the shooter', False, 'no floor beside it')
                continue
            pause(2.0)
            base = [shot(watcher, f'tracers_{shooter.name}_base{n}') for n in range(3)]
            since = {c.name: len(c.lines) for c in copies}
            # every frame shown for a while (the input script's burst: game frames and the
            # redraws between them), as a tracer lives a few game frames and a shot is one frame
            # (up to three, along each shot logged: a guard's hit moves the shooter's aim). A pull
            # empties the magazine in two seconds and no shot follows it, so each burst has a pull
            # of its own and begins at that pull's first shot on the watcher (one pull for all
            # three, and 0.8 s: on a loaded machine the first burst began at the 28th of the 30
            # rounds and the others long after them, 2026-12-29). One that held fewer than five
            # shots is not one of the three
            shots = FIRES.format(s=s, i=item)
            fired, seen, best, lines, drawn, held = [], [], [], [], [], []
            for attempt in range(8):
                name = f'tracers_{shooter.name}_fire{attempt}'
                at = len(watcher.lines)
                shooter.script('0 axis righttrigger 1 5000')
                for _ in range(80):
                    if watcher.find(shots, at):
                        break
                    pause(0.1)
                at = len(watcher.lines)
                watcher.script(f'0 burst {name} 96')
                wait(f'{watcher.name}: the burst', lambda: watcher.find(rf'input script: wrote the burst {name}, \d+ frames', at), 30)
                held.append(burst_shots('\n'.join(watcher.lines[at:]), name, shots))
                taken = sorted((watcher.dir / 'shots').glob(f'{name}_*.bmp'))
                shooter.script('0 axis righttrigger 0 10')
                pause(3.0)   # the next magazine goes in
                if not held[-1]:
                    for f in taken:
                        f.unlink()
                    continue
                fired += taken
                drawn = watcher.findall(TRACER_DRAWN.format(w=wn, s=s, i=item), since[watcher.name])
                lines = list(dict.fromkeys(tuple(float(v) for v in m.groups()) for m in drawn))[-8:]
                seen, best = tracer_seen(fired, lines, base)
                if seen or sum(n >= 5 for n in held) == 3:
                    break
            made = watcher.findall(TRACER_MADE.format(s=s, i=item), since[watcher.name])
            impacts = watcher.findall(shots, since[watcher.name])
            scheck(f'{label}: the shooter\'s copy makes its body\'s tracer on the watcher', bool(made),
                   f'{len(made)} beam lines (one shot in 30 is logged), {len(impacts)} shots')
            scheck(f'{label}: the watcher\'s view draws it', bool(drawn), f'{len(drawn)} drawn lines')
            if not drawn:
                continue
            log(f'  {label}: lines {lines}, shots in each burst {held}, best orange on each line (pixels/length/spread) '
                + ', '.join(f'{n}/{along:.0f}/{across:.1f}' for n, along, across in best))
            scheck(f'{label}: a burst holds shots', bool(seen) or max(held) >= 5, f'{held}')
            scheck(f'{label}: the tracer\'s streak along the shot on the watcher\'s screen', bool(seen),
                   f'{len(seen)} of {len(fired)} frames: {", ".join(seen[:6]) or "none"} '
                   '(12 pixels or more, 12 long, 1.5 spread at most)')

    def diorama():
        """both play in the Diorama on their flat screens (--ini FlatDiorama=1; docs/mixed-reality.md):
        each has its own table and its own Bond on it, a rocket leaves his own gun and not the
        camera, and the watch is the ordinary screen's"""
        cheat(host, 'invincible', r'cheathook: invincible \(\d+\) on')
        for c in copies:
            wait(f'{c.name}: the Diorama', lambda: c.find(r'diorama: played on the flat screen'), 20)
            scheck(f'{c.name} plays in the Diorama', c.find(r'diorama: played on the flat screen'))
            scheck(f'{c.name}: no first-person gun or built body', not c.find(r'thirdperson: body built'))
        # down, a player is told so for as long as it lasts (owner 2026-12-23: told once, a Quest
        # player took the dead trigger and its silence for broken), until the other comes back
        sx, sy, sz, sang = where(host)
        warp(host, sx - math.sin(math.radians(sang)) * 1000, sy, sz + math.cos(math.radians(sang)) * 1000, sang)
        since = len(client.lines)
        cheat(client, 'hurt400', r'cheathook: hurt 400')
        wait('client: down', lambda: client.find(r'coop: local slot 1 is down', since), 10)
        wait('client: told again', lambda: client.find(r'coop: local slot 1 is told again it is down', since), 15)
        pause(4.0)
        shot(client, 'diorama_down')
        # and does nothing meanwhile: the Diorama walks by the whole stick, not the pad's own, and
        # the wheel's weapon change waits for the next tick (both went past the lock, 0.6.6)
        cheat(client, 'hold8', r'cheathook: hold')
        pause(1.5)

        def walked(line):
            a = where(client)
            client.script(line)
            pause(2.0)
            b = where(client)
            return math.dist(a[:3:2], b[:3:2])

        def held():
            return cheat(client, 'candrop', r'cheathook: candrop: player 1 may drop (\d+) \(item (-?\d+)\)').group(2)
        keys, stick = walked('0 key W 1500'), walked('0 axis lefty -1 1500')
        scheck('down, they walk by neither the keys nor the stick', keys < 5 and stick < 5, f'{keys:.0f}, {stick:.0f}')
        item = held()
        client.script('0 wheel 1\n300 key C 100')
        pause(2.0)
        scheck('down, the wheel changes no weapon', held() == item, f'{item} -> {held()}')
        warp(host, sx, sy, sz, sang)
        wait('client: back up', lambda: client.find(r'coop: local slot 1 is up', since), 15)
        scheck('the client is told it is down until the host revives it', True)
        invincible()
        pause(1.5)
        item, keys, stick = held(), walked('0 key W 1500'), walked('0 axis lefty 1 1500')
        client.script('0 wheel 1')
        pause(2.0)
        scheck('up again, all three do', keys > 60 and stick > 60 and held() != item, f'{keys:.0f}, {stick:.0f}, {item} -> {held()}')
        for c, other in ((host, client), (client, host)):
            since = len(c.lines)
            cheat(c, 'hold25 ammo6_9', r'cheathook: ammo type 6 -> \d+')
            pause(3.0)
            c.script('0 axis righttrigger 1 200')
            wait(f'{c.name}: a rocket', lambda: c.find(r'diorama: item 25 fires', since), 10)
            m = c.find(r'diorama: item 25 fires (\d+) cm from Bond, its muzzle (\d+)', since)
            scheck(f"{c.name}: the rocket leaves its Bond's gun", m and int(m.group(1)) < 200 and int(m.group(2)) < 200,
                   m.group(0) if m else 'no rocket')
            shot(c, f'diorama_{c.name}')
            scheck(f'{other.name} is still in its own', not other.find(r'diorama: left on the flat screen'))
        # his shots go up and down from his gun, his head level: the other is sent their line (it drew them level)
        for k, c in enumerate(copies):
            m = c.findall(r'net: pose local (barrel|head) .* aimdir (\S+?),(\S+?),(\S+)')
            last = [float(v) for v in m[-1].groups()[1:]] if m else [0, 0, 0]
            scheck(f"{c.name} sends its shots' own line", m and m[-1].group(1) == 'barrel' and abs(math.hypot(*last) - 1) < 0.02, str(last))
            scheck(f'the other has it', copies[1 - k].find(rf'net: pose {k} barrel '))
        # a guest on the keyboard: his watch's Controls page shows it (it showed the Touch controllers)
        client.script('0 key Tab 120\n2500 key Right 120\n4000 key Right 120\n6500 key Tab 120')
        wait("client: the watch's Controls page", lambda: client.find(r'watch controls: '), 12)
        scheck("the guest's Controls page shows the keyboard and mouse", client.find(r'watch controls: the keyboard and mouse'),
               '; '.join(m.group(0) for m in client.findall(r'watch controls: .*')))
        pause(4.0)

    def watcherdrop():
        """a spectator's hands show the gun of whoever they watch (net_player_sync.c): Drop weapon there
        made a second of it, lying loaded in the level (the review of 0.6.7)"""
        invincible()
        cheat(host, 'hold8 maxammo', r'cheathook: hold')
        pause(2.0)
        client.start(env)
        client.hook('gevr_net.txt', 'spectate 127.0.0.1')
        wait('the client watches', lambda: client.find(r'spectator: watching'), 150,
             step=lambda: menus(client) if client.menu != 10 else client.press('start'))
        pause(5.0)
        for eyes in (False, True):              # from the Diorama, then in the host's eyes
            if eyes:
                client.script('0 key Space 120')
                wait("the client is in the host's eyes", lambda: client.find(r"spectator: into slot 0's eyes"), 10)
                pause(1.0)
            place = 'the eyes' if eyes else 'the Diorama'
            may = cheat(client, 'candrop', r'cheathook: candrop: player 1 may drop (\d+) \(item (-?\d+)\)')
            log(f'  {place}: the spectator holds item {may.group(2)}')
            scheck(f'{place}: a spectator may drop nothing', may.group(1) == '0', may.group(0))
            since = {c.name: len(c.lines) for c in copies}
            client.script('0 key G 120\n600 pad rightstick 120')
            pause(3.0)
            cheat(client, 'dropgun', r'cheathook: dropgun')
            pause(2.0)
            made = [m.group(0) for c in copies for m in c.findall(r'drop: (?:player 1 dropped|drop \d+ of player 1 ).*', since[c.name])]
            scheck(f'{place}: their Drop weapon makes no gun', not made, '; '.join(made) or 'none')
        may = cheat(host, 'candrop', r'cheathook: candrop: player 0 may drop (\d+)')
        scheck('the host still may', may.group(1) == '1')
        shot(client, 'watcherdrop')

    def toys():
        """the Diorama's copies online (gevr_toys.c; owner 2026-12-22: "little toy matches in the
        diorama on the side that don't affect the main online game")"""
        invincible()
        cheat(host, 'spawn3 arm', r'cheathook: arm: [1-9]')
        pause(4.0)

        def guards(c):
            since = len(c.lines)
            m = cheat(c, 'chrs', r'cheathook: chrs: (\d+) \((\d+) slots free\)')
            return (sorted((int(k.group(1)), k.group(2)) for k in c.findall(r'cheathook: chrs: chr (\d+) .*?, (alive|dead)', since)),
                    m.group(0))

        def tally(c):
            since = len(c.lines)
            cheat(c, 'tally', r'cheathook: tally: done')
            return [m.group(1) for m in c.findall(r'cheathook: tally: (player .*)', since)]

        for c, other in ((client, host), (host, client)):
            who = 'client' if c is client else 'host'
            before = {k.name: (guards(k), tally(k), guns(k)) for k in copies}
            since = {k.name: len(k.lines) for k in copies}
            # two guards, one of them let go half a metre up; himself and the other player
            c.hook('gevr_figure.txt', '0 1.2 1.2;0 2.5 2.5 0 ~0.5;-1 6.2 2.6;%d 6.6 1.4' % (-3 if c is host else -2))
            wait(f'{c.name}: four copies', lambda: len(c.findall(r"toys: figure \d+'s copy is \d+", since[c.name])) == 4, 20)
            made = c.findall(r"toys: figure (\d+)'s copy is (\d+) \(body (\d+), head (\d+), (armed|unarmed), (.*?) side\)", since[c.name])
            scheck(f"{who}: copies of two guards and both players", len(made) == 4 and
                   sorted(m.group(6) for m in made) == ["Bond's", "Bond's", "the guards'", "the guards'"] and
                   all(m.group(5) == 'armed' for m in made), '; '.join(m.group(0) for m in made))
            scheck(f'{who}: the room has its furniture for them',
                   c.find(r"house: [1-9]\d* of \d+ furniture boxes are solid objects")
                   and c.find(r"house: online, the figures' room keeps its pads and furniture to itself"))
            wait(f'{c.name}: he gets up', lambda: c.find(r'ragdoll: figure \d+ gets up from his (back|front)', since[c.name]), 20)
            wait(f'{c.name}: a fight to the death', lambda: c.find(r'toys: copy \d+ is killed by \d+', since[c.name]), 90)
            # two dead, or the players' copies on each other, which they are only with no guard left
            wait(f'{c.name}: one side left', lambda: len(c.findall(r'toys: copy \d+ is killed by \d+', since[c.name])) >= 2
                 or c.find(r'toys: copy 80[23] fights 80[23]', since[c.name]), 90)
            up = c.find(r'toys: copy 801 plays in the room', since[c.name])
            scheck(f'{who}: the one let go in the air got up and played', up is not None)
            pause(3.0)
            for k in copies:
                g, t, n = before[k.name]
                g2, t2, n2 = guards(k), tally(k), guns(k)
                scheck(f"{who}'s toys: the {k.name} has the same guards", g2 == g, f'{g[1]} -> {g2[1]}')
                scheck(f"{who}'s toys: the {k.name} counts no kill and no wound", t2 == t, f'{t} -> {t2}')
                scheck(f"{who}'s toys: the {k.name} has the same guns lying", sorted(n2) == sorted(n), f'{len(n)} -> {len(n2)}')
            scheck(f"{who}'s toys: nothing of them on the other's machine", not other.find(r'toys: figure', since[other.name]))
            shot(c, f'toys_{c.name}')
        # the game goes on in step: the host's next guards come to both
        cheat(host, 'spawn2', r'cheathook: spawn 2: [1-9]')
        pause(4.0)
        a, b = guards(host)[0], guards(client)[0]
        scheck('afterwards the same guards come to both', a == b and len(a) > len(before['host'][0][0]), f'{len(a)} and {len(b)}')

    def guardtracers():
        """guards the host runs fire at one player, the other looking on from beside it: each
        screen draws their tracers (owner 2026-12-20: "enemy tracers" online). Fresh guards each
        round, spawned by the host at its start and given rifles and the chase (chasenear: they
        run at the nearest player and fire); the target 10 m ahead into the level, facing back
        at them, the watcher a metre farther and 1.6 m aside: the shots cross its screen, and a
        guard who runs up to the target is not behind it"""
        invincible()
        sx, sy, sz, sang = where(host)
        ax, az = -math.sin(math.radians(sang)), math.cos(math.radians(sang))
        back = (sang + 180.0) % 360.0
        for target, watcher, tn, wn in ((host, client, 0, 1), (client, host, 1, 0)):
            label = f'guards fire at the {target.name}, the {watcher.name} watches'
            warp(host, sx, sy, sz, sang)
            cheat(host, 'spawn4', r'cheathook: spawn 4: [1-9]\d* guards')
            if not warp(target, sx + ax * 1000, sy, sz + az * 1000, back):
                scheck(f'{label}: the target stands 10 m ahead', False, 'no floor there')
                continue
            for side in (160, -160):
                if warp(watcher, sx + ax * 1100 + az * side, sy, sz + az * 1100 - ax * side, back):
                    break
            else:
                scheck(f'{label}: the watcher stands beside the target', False, 'no floor there')
                continue
            pause(2.0)
            base = [shot(watcher, f'guardtracers_{watcher.name}_base{n}') for n in range(3)]
            since = {c.name: len(c.lines) for c in copies}
            cheat(host, f'chasenear{tn}', r'cheathook: chase \d+: [1-9]\d* guards')
            pause(3.0)   # they arm, turn and open fire
            # a burst is half a second at 180 frames a second, and two or three guards' tracers
            # come a few times a second, each shown a few frames, none while they reload or run:
            # a burst misses about one time in three, so up to six bursts until one shows a streak,
            # not counting (nor keeping) one with no guard's shot in it (every fifth is logged)
            frames, seen, best, lines, drawn, held = [], [], [], [], [], []
            for attempt in range(16):
                name = f'guardtracers_{watcher.name}_fire{attempt}'
                at = len(watcher.lines)
                watcher.script(f'0 burst {name} 96')
                wait(f'{watcher.name}: the burst', lambda: watcher.find(rf'input script: wrote the burst {name}, \d+ frames', at), 30)
                held.append(burst_shots('\n'.join(watcher.lines[at:]), name, r"gunshot: guard \d+ hand \d's shot"))
                taken = sorted((watcher.dir / 'shots').glob(f'{name}_*.bmp'))
                pause(1.0)
                if not held[-1]:
                    for f in taken:
                        f.unlink()
                    continue
                frames += taken
                drawn = watcher.findall(GUARD_DRAWN.format(w=wn), since[watcher.name])
                lines = list(dict.fromkeys(tuple(float(v) for v in m.groups()[3:]) for m in drawn))[-8:]
                seen, best = tracer_seen(frames, lines, base)
                if seen or sum(n > 0 for n in held) == 6:
                    break
            hosts = host.findall(GUARD_MADE.format(where=''), since['host'])
            made = watcher.findall(GUARD_MADE.format(where='' if watcher is host else ' on the host'),
                                   since[watcher.name])
            scheck(f'{label}: the host\'s guards fire with tracers', bool(hosts), f'{len(hosts)} beam lines on the host')
            scheck(f'{label}: the {watcher.name}\'s machine makes their tracers', bool(made),
                   f'{len(made)} beam lines, guards {sorted(set(m.group(1) for m in made))}')
            scheck(f'{label}: the {watcher.name}\'s view draws them', bool(drawn), f'{len(drawn)} drawn lines')
            log(f'  {label}: lines {lines}, shots logged in each burst {held}, best orange on each line (pixels/length/spread) '
                + ', '.join(f'{n}/{along:.0f}/{across:.1f}' for n, along, across in best))
            scheck(f'{label}: a tracer\'s streak along a shot on the {watcher.name}\'s screen', bool(seen),
                   f'{len(seen)} of {len(frames)} frames: {", ".join(seen[:6]) or "none"}')
            # their gunfire is heard on both (owner 2026-12-23: the guest heard none of it): the last
            # count each machine logged of each guard's shots
            heard = {}
            for c in copies:
                per = {}
                for m in c.findall(r"gunshot: guard (\d+) hand (\d)'s shot (\d+) is heard here, volume (\d+)", since[c.name]):
                    per[m.group(1), m.group(2)] = int(m.group(3))
                heard[c.name] = per
            most = {k: max(v.values(), default=0) for k, v in heard.items()}
            scheck(f'{label}: the {watcher.name} hears the guards\' gunfire go on, not its first shot alone',
                   most[watcher.name] >= 5 and most[watcher.name] * 2 >= most[target.name], f'shots heard a guard {heard}')
            if os.environ.get('GEVR_KEEP_SHOTS'):   # a passing run's folder is deleted
                out = Path(os.environ['GEVR_KEEP_SHOTS'])
                out.mkdir(parents=True, exist_ok=True)
                for p in [base[0]] + [f for f in frames if f.name in seen[:1]] + ([] if seen else frames[48:49]):
                    shutil.copy2(p, out / p.name)
            # the next round's guards are new: these die where they stand
            cheat(host, 'kill3000', r'cheathook: kill 3000: \d+')
            pause(1.0)

    def leave():
        # #393: the client quits mid-mission; the host's screen names who went
        mark = len(host.lines)
        client.leaving = True
        client.script('0 quit')
        wait('the host notices the client is gone',
             lambda: host.find(r'notice: Client Agent DISCONNECTED', mark), 20)
        pause(0.5)
        log(f'  shot {shot(host, "leave_host")}')
        scheck('10. the host is told the client left, by its goodbye, not after its silence',
               not host.find(r'notice: Client Agent LOST CONNECTION', mark))

    def hostleave():
        # reports #62/#63: the host's game ends mid-mission (gone, not a clean quit) and the
        # client, taking the match over, died silently 5-50 s on. Here it plays on as the host:
        # armed guards fire at it, it kills them, more come, and it must still be running.
        cheat(client, 'invincible', r'cheathook: invincible \(\d+\) on')
        mark = len(client.lines)
        host.leaving = True
        host.proc.kill()
        host.proc.wait()
        wait('the client takes the match over',
             lambda: client.find(r'net: Host left: this headset \(slot \d+\) takes the match over', mark), 45)
        took = client.find(r'coop: the host \(slot \d+\) left: taking the mission over', mark)
        scheck('11. the client takes the mission over', took)
        for wave in range(3):
            cheat(client, 'spawn3 arm', r'cheathook: arm: \d+')
            pause(10.0)
            cheat(client, 'kill900', r'cheathook: kill 900: \d+')
            pause(5.0)
        log(f'  shot {shot(client, "hostleave_client")}')
        scheck('11. the new host plays on for 45 s', client.alive())

    def hostleavemenu():
        # report #63: the host's game went away at the party's menus; the client took the
        # match over, started the mission itself and ended with no record 5 s into it
        mark = len(client.lines)
        host.leaving = True
        host.proc.kill()
        host.proc.wait()
        wait('the client takes the match over',
             lambda: client.find(r'net: Host left: this headset \(slot \d+\) takes the match over', mark), 45)
        pause(2.0)
        wait('the new host is at the briefing', lambda: client.menu == 10, 30,
             step=lambda: menus(client))
        client.script('0 pad start 120')
        wait('the new host starts the mission', lambda: client.find(r'stage: switching to', mark), 30)
        wait('playing (the intro over)', lambda: client.intro == 4, 90)
        level_at[client.name] = len(client.lines)
        cheat(client, 'invincible', r'cheathook: invincible \(\d+\) on')
        cheat(client, 'spawn3 arm', r'cheathook: arm: \d+')
        pause(20.0)
        log(f'  shot {shot(client, "hostleavemenu_client")}')
        scheck('12. the new host starts the mission and plays on 20 s', client.alive())

    def gueststall():
        # 2026-12-27: a guest whose game froze for over six seconds was told YOU ARE THE HOST
        # NOW and played on alone, while the real host's match went on without it
        for c in copies:
            cheat(c, 'invincible', r'cheathook: invincible \(\d+\) on')
        alone = r'takes the match over|YOU ARE THE HOST NOW|HOST\) DISCONNECTED'

        def living(c):
            return int(cheat(c, 'chrs', r'cheathook: chrs: (\d+) \(').group(1))

        def together(part):
            # the match is one again: what the host's guards do shows on the client
            pause(4.0)   # a returning player's roster comes a second and a half on (COOP_ROSTER_DELAY_US)
            pairs = []
            for _ in range(4):
                pairs.append((living(host), living(client)))
                if pairs[-1][0] == pairs[-1][1]:
                    break
                pause(1.5)
            scheck(f'{part} the same guards live on both screens', pairs[-1][0] == pairs[-1][1] and pairs[-1][0] > 0,
                   ', '.join(f'{h} and {c}' for h, c in pairs))
            mark = len(client.lines)
            cheat(host, 'spawn3 arm', r'cheathook: arm: \d+')
            pause(3.0)
            h, c = living(host), living(client)
            scheck(f'{part} more guards the host is sent come on both', h == c and h > pairs[-1][0], f'{h} and {c}')
            end = time.time() + 25   # the client logs it every so many frames
            while not client.find(r'net: remote 0 at .* (on|off) screen', mark) and time.time() < end:
                pause(0.5)
            scheck(f'{part} the client sees the host', client.find(r'net: remote 0 at .* (on|off) screen', mark))

        # 8 s: longer than the six the host gives a silent guest, shorter than it keeps its place
        mark = {c.name: len(c.lines) for c in copies}
        client.script('0 stall 8000')
        wait('the host misses the client', lambda: host.find(r'notice: Client Agent LOST CONNECTION', mark['host']), 15)
        wait('the client is back in', lambda: host.find(r'notice: Client Agent IS BACK', mark['host']), 15)
        together('17.')
        scheck('17. after 8 s still the host\'s guest, on the link it had',
               not client.find(alone + '|going back to it', mark['client']) and not host.find(r'notice: Client Agent DISCONNECTED', mark['host']))

        # 40 s: the host has let the place go (26 s after the last word), and fights on alone
        mark = {c.name: len(c.lines) for c in copies}
        client.script('0 stall 40000')
        wait('the host lets the client\'s place go', lambda: host.find(r'notice: Client Agent DISCONNECTED', mark['host']), 40)
        cheat(host, 'kill900', r'cheathook: kill 900: \d+')
        cheat(host, 'spawn2 arm', r'cheathook: arm: \d+')
        wait('the client, awake, goes back to the host', lambda: client.find(r'going back to it \(slot 1\)', mark['client']), 30)
        wait('the client is in the match again', lambda: client.find(r'notice: RECONNECTED', mark['client']), 25)
        together('18.')
        scheck('18. after 40 s the same host\'s guest again, in its own place',
               not client.find(alone, mark['client']) and client.find(r'net: Connected! Assigned local slot: 1 ', mark['client']))
        log(f'  shot {shot(client, "gueststall_client")}')

    def hoststops():
        # owner 2026-12-26: the friend stopped hosting; back at the Quest its B opened "Joining",
        # still "Finding a connection to host...", and neither B nor Cancel left it
        def folder(c):
            """the folder's own lines (vr_log's file; gevr.log has none of them)"""
            try:
                return (c.dir / 'vr_debug.txt').read_text(errors='replace')
            except OSError:
                return ''

        def stop(c, others):
            # B to the Hosting page, B there: asked first with anyone in (on Keep Hosting)
            mark, was = len(c.lines), len(folder(c))
            b = lambda: c.press('b', every=1.5)
            if others:
                wait(f'{c.name}: asked whether to stop', lambda: 'coop: stop hosting?' in folder(c)[was:], 20, step=b)
                pause(0.5)
                c.script('0 pad dpup 120', '600 pad a 120')
            wait(f'{c.name}: the hosting stops', lambda: f'coop: stop hosting ({others} joined)' in folder(c)[was:], 20,
                 step=None if others else b)
            wait(f'{c.name}: the party ended', lambda: c.find(r'coop: the party ended from its menus', mark), 5)

        mark, was = len(client.lines), len(folder(client))
        stop(host, 1)
        wait('the client takes the party over',
             lambda: client.find(r'net: Host left: this headset \(slot \d+\) takes the match over', mark), 45)
        wait('and hosts it', lambda: client.find(r'net: Hosting the match from slot', mark), 10)
        pause(1.0)
        name = '13. B on the new host opens Hosting, and B there stops it'
        try:
            stop(client, 0)
        except Stop as e:
            log(f'  shot {shot(client, "hoststops_stuck")}')
            scheck(name, False, f'{e}; menu {client.menu}'
                   + (', on Joining' if 'online: join page up' in folder(client)[was:] else ''))
            return
        pause(1.0)
        log(f'  shot {shot(client, "hoststops_client")}')
        scheck(name, 'online: join page up' not in folder(client)[was:])
        # out of the party, the folder still answers: B, the page before it, and out
        for c in copies:
            was = len(folder(c))
            wait(f'{c.name}: out of the folder', lambda: 'online: folder closed' in folder(c)[was:], 15,
                 step=lambda: c.press('b', every=1.5))
        scheck('13. both are out of the party and out of the folder', all(c.alive() for c in copies))

    def hack_logs(c):
        """every run's text in c's folder: a restarted copy rotates gevr.log, vr_log appends"""
        text = ''
        for name in ('gevr.prev.log', 'gevr.log', 'vr_debug.txt'):
            for attempt in range(20):
                try:
                    p = c.dir / name
                    text += p.read_text(errors='replace') if p.exists() else ''
                    break
                except PermissionError:
                    time.sleep(0.1)
        return text

    def hack_restarted_copies_quit():
        """the copies' own restarts (gevrLeaveMatch) outlive the processes started here"""
        for c in copies:
            try:
                c.script('0 quit')
            except OSError:
                pass
        time.sleep(5)
        if os.name != 'nt':
            sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'port/tests'))
            from gevr_testcc import folder_pids
            for c in copies:
                for pid in folder_pids(c.dir):
                    try:
                        os.kill(pid, 9)
                    except OSError:
                        pass   # gone already
        else:
            for c in copies:
                subprocess.run(['powershell', '-NoProfile', '-Command',
                                f"Get-CimInstance Win32_Process | Where-Object {{ $_.ExecutablePath -like '{c.dir}\\*' }} | "
                                "ForEach-Object { Stop-Process -Id $_.ProcessId -Force }"], capture_output=True)

    def hack_stop(who):
        """the community hack exit (gevr_modpack.h): who's "hack data: " line, mid-mission. The
        host's ends the party's session (every guest told), a guest's only its own; each copy
        out says why once, at its next start, in GoldenEye with the hack's choice saved off"""
        out = [host, client] if who is host else [client]
        stay = [c for c in copies if c not in out]
        # a. first: each has the other on its screen, before the session ends
        wait('each copy tracks the other', lambda: all(
            c.find(r'net: remote \d+ at .* (on|off) screen', level_at.get(c.name, 0)) for c in copies), 60)
        for c in out:
            c.leaving = True   # each restarts itself (gevrLeaveMatch)
        mark = {c.name: len(c.lines) for c in copies}
        who.hook('gevr_hackdata.txt', 'test: an unsupported thing\ntest: a second line in the same frame')
        notice = 'notice: a community ROM hack stopped'
        try:
            end = time.time() + 90
            while time.time() < end and not all(hack_logs(c).count(notice) >= 1 for c in out):
                for c in stay:
                    if not c.alive():
                        raise Stop(f'{c.name} exited (code {c.proc.returncode})')
                time.sleep(1)
            pause(2.0)
            shots = {}
            for c in out:
                c.script(f'0 shot hack_notice_{args.scenario}_{c.name}')
            time.sleep(3)
            for c in copies:
                text = hack_logs(c)
                ini = (c.dir / 'goldeneye-vr.ini').read_text(errors='replace')
                mod = re.search(r'^CampaignMod=(.*)$', ini, re.M)
                if c in out:
                    why = 'unsupported hack data' if c is who else 'the host ended the session'
                    scheck(f'{c.name}: the session ends once ({why})', text.count('hack stop: ') >= 2
                           and len(re.findall(r'hack stop: .*; ending the session', text)) == 1 and why in text,
                           f"{len(re.findall(r'hack stop: .*; ending the session', text))} stops")
                    scheck(f'{c.name}: GoldenEye saved (CampaignMod empty)', mod is not None and mod.group(1).strip() == '',
                           mod.group(0) if mod else 'no CampaignMod line')
                    reason = 'data' if c is who else 'host'   # the notice's wording (vr_menus.cpp GEVR_NOTICE_HACK)
                    scheck(f'{c.name}: the message once, at its next start, as {reason}', text.count(notice) == 1
                           and f'stopped last run ({reason})' in text, f'{text.count(notice)} shown')
                    scheck(f'{c.name}: the new run plays GoldenEye', 'restarted to online' in text
                           and (c.dir / 'shots' / f'hack_notice_{args.scenario}_{c.name}.bmp').is_file())
                else:
                    scheck(f'{c.name}: plays on, no exit of its own', c.alive() and 'hack stop:' not in text
                           and notice not in text and mod is not None and mod.group(1).strip() == args.rom_pack.name)
            if who is client:
                scheck('host: told the guest left', bool(host.find(r'notice: Client Agent DISCONNECTED|net: .*disconnect',
                                                                   mark['host'])))
        finally:
            hack_restarted_copies_quit()

    def hackhost():
        hack_stop(host)

    def hackguest():
        hack_stop(client)

    # the test hook "animtrace" (chrai.c): each AI_PlayAnimation a level's list runs
    ANIM_RX = r'animtrace: (chr|aircraft) (-?\d+) plays (\d+) \((held|not held)\)'
    SKIP_RX = r'hack data: \w+ -?\d+ asked for animation -?\d+, which the table does not hold'
    GE_ANIMS = 183   # GoldenEye's own guard animations: a hack's start at this id

    def played(c, since, least):
        """(id, held) of each animation c's lists played from line since, id least and up"""
        return [(int(m.group(3)), m.group(4) == 'held') for m in c.findall(ANIM_RX, since) if int(m.group(3)) >= least]

    def cutscene_start():
        # on before the hack's cutscene reaches its own animations (Tower: ~40 s in)
        for c in copies:
            cheat(c, 'animtrace', r'cheathook: animtrace 1')
        return {c.name: len(c.lines) for c in copies}

    def cutscene():
        # #439: GoldenEye Tower's stage 33 opens on a cutscene whose list plays its own
        # animations (189-192); with 8 spare slots 0.6.4 read 191 past the table and crashed
        mark = cutscene_start()
        wait('the host plays the hack\'s animations past slot 190',
             lambda: played(host, mark['host'], 191), 120)
        pause(10.0)
        own = played(host, mark['host'], GE_ANIMS)
        scheck('13. the host plays the hack\'s own animations, each from the table', own and all(h for _, h in own),
               ', '.join(f'{i}{"" if h else " (not held)"}' for i, h in own))
        skipped = [c.find(SKIP_RX) for c in copies]
        scheck('13. no animation is skipped', not any(skipped),
               '; '.join(m.group(0) for m in skipped if m))
        scheck('13. both play on 10 s after the cutscene\'s last', host.alive() and client.alive())

    def cutscenehostleave():
        # reports #87/#88: the host crashed at 191; the client took the match over, ran the
        # same list on and crashed a second later. Here the host's game ends at the hack's
        # first own animation, before 191, so the client plays the rest as the new host.
        mark = cutscene_start()
        wait('the host starts the hack\'s own animations', lambda: played(host, mark['host'], GE_ANIMS), 120)
        before = played(host, mark['host'], GE_ANIMS)
        cheat(client, 'invincible', r'cheathook: invincible \(\d+\) on')
        since = len(client.lines)
        host.leaving = True
        host.proc.kill()
        host.proc.wait()
        host.poll()
        late = played(host, mark['host'], 191)
        scheck('14. the host left before the cutscene\'s animations past slot 190', not late,
               'host played ' + ', '.join(str(i) for i, _ in played(host, mark['host'], GE_ANIMS)))
        wait('the client takes the match over',
             lambda: client.find(r'net: Host left: this headset \(slot \d+\) takes the match over', since), 90)
        wait('the client plays the cutscene\'s animations past slot 190', lambda: played(client, since, 191), 60)
        pause(10.0)
        own = played(client, since, GE_ANIMS)
        scheck('14. the new host plays the rest of the hack\'s own animations, each from the table',
               own and all(h for _, h in own),
               'host played ' + ', '.join(str(i) for i, _ in before) + '; the client then '
               + ', '.join(f'{i}{"" if h else " (not held)"}' for i, h in own))
        m = client.find(SKIP_RX)
        scheck('14. no animation is skipped', not m, m.group(0) if m else '')
        scheck('14. the new host plays on 10 s after the cutscene\'s last', client.alive())

    # the test hook "jumptrace" (chrai.c): each AI list switch and return a level's lists make
    JUMP_RX = r'jumptrace: (chr|object) (-?\d+) (switches to|returns to) AI list (\w+) \((found|missing)\)'
    MISSING_RX = r'hack (?:data|note): (AI list \w+ names AI list \w+|\w+ -?\d+ jumped to AI list \w+)'

    def hacklist():
        # report 4f291d40: GoldenEye Tower's Runway (stage 35) has a background list that waits
        # for chr 16 to die and then jumps to global list 00fd, one the hack adds; 0.6.4 bound
        # only GoldenEye's own ids, found no list and the co-op host crashed
        for c in copies:
            cheat(c, 'jumptrace', r'cheathook: jumptrace 1')
        mark = {c.name: len(c.lines) for c in copies}
        cheat(host, 'kill100000', r'cheathook: kill 100000: \d+ guards')
        wait('the host\'s list jumps to 00fd', lambda: host.find(r'jumptrace: \w+ -?\d+ switches to AI list 00fd', mark['host']), 30)
        pause(10.0)
        hits = host.findall(JUMP_RX, mark['host'])
        who = next((m.group(2) for m in hits if m.group(4) == '00fd'), None)
        jumps = [m.groups()[2:] for m in hits if m.group(2) == who]
        found = ('switches to', '00fd', 'found') in jumps
        scheck('15. the host\'s list finds the hack\'s 00fd and returns to 0001',
               found and ('returns to', '0001', 'found') in jumps[jumps.index(('switches to', '00fd', 'found')):],
               f'{who}: ' + ', '.join(' '.join(j) for j in jumps[:4]))
        missing = [m.group(0) for c in copies for m in c.findall(MISSING_RX)]
        scheck('15. no list names one the tables lack, none jumps to one', not missing, '; '.join(missing[:4]))
        # an imported hack's first "hack data:" line ends its run (gevr_modpack.h)
        data = [m.group(0) for c in copies for m in c.findall(r'hack data: .*')]
        scheck('15. no copy logs hack data: the hack plays on', not data, '; '.join(data[:3]))
        scheck('15. both play on 10 s after it', host.alive() and client.alive())

    CHR_RX = (r'cheathook: chrs: chr (-?\d+) body (\d+) list (0x\w+) \+(\d+) at (\S+) (\S+) (\S+) room (-?\d+), '
              r'(\w+), alpha (\d+), sees players \[([\d,]*)\](, removed)?')

    def chrs(c):
        """c's characters: {chrnum: dict(body, list, offset, pos, room, alive, alpha, sees, removed)}. A
        kept body has given up its script ID (chr -1): those get keys -1, -2, ..."""
        since = len(c.lines)
        cheat(c, 'chrs', r'cheathook: chrs: \d+ \(\d+ slots free\)')
        out = {}
        for m in c.findall(CHR_RX, since):
            n = int(m.group(1))
            out[n if n >= 0 else -1 - sum(1 for k in out if k < 0)] = dict(body=int(m.group(2)), list=int(m.group(3), 16), offset=int(m.group(4)),
                                        pos=tuple(float(v) for v in m.groups()[4:7]), room=int(m.group(8)),
                                        alive=m.group(9) == 'alive', alpha=int(m.group(10)),
                                        sees={int(v) for v in m.group(11).split(',') if v}, removed=bool(m.group(12)))
        return out

    def control():
        # #428 (Control): Boris's exit and Natalya's sight of Bond, played by the level's own lists
        invincible()
        start = chrs(host)
        natalya = next((n for n, c in start.items() if c['list'] == 0x0401), None)
        boris = next((n for n, c in start.items() if c['list'] == 0x0411), None)
        log(f'  Natalya chr {natalya}, Boris chr {boris}')
        if args.explore:
            for pad in args.explore.split(','):
                who = host
                if pad.startswith('c'):   # c<x:y:z>: the client goes there instead
                    who, pad = client, pad[1:]
                if ':' in pad:   # x:y:z
                    x, y, z = (float(v) for v in pad.split(':'))
                    if not warp(who, x, y, z, 0):
                        log(f'  {pad}: no floor')
                        continue
                else:
                    mark = len(host.lines)
                    host.hook('gevr_warp.txt', str(int(pad, 0)))   # a pad number alone
                    wait(f'host at pad {pad}', lambda: host.find(r'warphook: pad -?\d+ (->|has no)', mark), 10)
                pause(0.5)
                now = chrs(host)
                me, other = where(host), where(client)
                n = now.get(natalya)
                log(f'  pad {pad}: host at {me[0]:.0f} {me[1]:.0f} {me[2]:.0f}, client at {other[0]:.0f} {other[1]:.0f} {other[2]:.0f}; '
                    f'Natalya at {n["pos"]} sees {sorted(n["sees"])}'
                    if n else f'  pad {pad}: no Natalya')
            return
        if natalya is None or boris is None:
            raise Stop('no Natalya (list 0x0401) or Boris (list 0x0411) at the start')

        # a. a living character's scripted exit (AI_RemoveMe) fades him out with Bodies stay on
        # (--ini BodiesStay=24): Boris sprints to the armory's pad and is removed (list 0x0412),
        # Natalya runs to hers (0x0404). Before the fix Bodies stay kept them standing for ever
        def gone(chr, list, label, secs):
            # found by body: a kept body gives up its script ID (chr -1) once the fade time is over
            body = start[chr]['body']
            def find(c):
                return next((v for v in chrs(c).values() if v['body'] == body), None)
            cheat(host, f'chrlist{chr}x{list:x}', r'cheathook: chr \d+ runs list ')
            last = None
            end = time.time() + secs
            while time.time() < end:
                pause(1.0)
                last = find(host)
                if last is None or last['removed']:
                    break
            def state(c):
                return ('gone' if c is None else 'removed' if c['removed'] else
                        f'kept at {c["pos"]}, alpha {c["alpha"]}, {"alive" if c["alive"] else "dead"}, '
                        f'list 0x{c["list"]:04x} +{c["offset"]}')
            scheck(f'a. {label} leaves the level (AI_RemoveMe) on the host', last is None or last['removed'], state(last))
            # and on the client's screen, a few seconds on (#428: the player saw him stay)
            seen = None
            end = time.time() + 8
            while time.time() < end:
                pause(1.0)
                seen = find(client)
                if seen is None or seen['removed'] or seen['alpha'] == 0:
                    break
            scheck(f'a. {label} leaves the client\'s screen too', seen is None or seen['removed'] or seen['alpha'] == 0,
                   state(seen))

        gone(boris, 0x0412, 'Boris, at the armory,', 60)

        # b. Natalya's door list (0x0415) opens her door and waits until she could see Bond. She
        # looks along +z: the host stands behind her (nearer, out of sight), the client ahead
        # (farther, seen). Before the fix only her one target counted, the nearer host, and she
        # waited for ever; the whole party is asked now (gevrStoryCharacter). Her sight test is a
        # clear line that ends on the player's own floor tile (chrCanSeeBond): 1.3 m behind her
        # it is cut, 2.1 m ahead and to her right it is clear
        nx, ny, nz = start[natalya]['pos']
        warp(host, nx + 60, 167, nz - 111, 0)
        warp(client, nx - 117, 167, nz + 177, 180)
        pause(1.0)
        seen = chrs(host)[natalya]['sees']
        scheck('b. Natalya sees the client ahead, not the nearer host behind her', seen == {1}, f'sees {sorted(seen)}')
        cheat(host, f'chrlist{natalya}x415', r'cheathook: chr \d+ runs list ')
        moved = None
        end = time.time() + 12
        while time.time() < end and moved is None:
            pause(1.0)
            n = chrs(host)[natalya]
            if n['list'] != 0x0415 or n['offset'] > 12:
                moved = n
        scheck('b. she goes on when the client comes into sight (her door list past its sight test)', moved is not None,
               f'list 0x{moved["list"]:04x} +{moved["offset"]}' if moved else 'still waiting on her sight test')

        # her own exit, before her next list (0x0414) ends the level with Bond in her room
        gone(natalya, 0x0404, 'Natalya, at her pad,', 20)
    def camera():
        # #83: a mid-mission camera switch (AI_CameraSwitch) on the host; the client follows
        # it through the host's eye, placed by the camera's pad
        tags = [int(t, 0) for t in args.tags.split(',') if t]
        if not tags:
            raise Stop('--tags: the camera positions to switch to')
        invincible()
        for tag in tags:
            mark = {c.name: len(c.lines) for c in copies}
            cheat(host, f'camtag{tag}', r'cheathook: camera to tag ')
            on = host.find(r'cheathook: camera to tag \d+: on, pad (\d+)', mark['host'])
            scheck(f'camera {tag}: the host\'s camera switches to it', on, '' if on else 'no camera position')
            if not on:
                continue
            wait(f'camera {tag}: the client follows it',
                 lambda: client.find(r"the host's cutscene on \(camera the host's, pad %s\)" % on.group(1), mark['client']), 10)
            for n in range(3):
                pause(1.0)
                log(f'  shot {shot(client, f"camera{tag}_{n}_client")}')
            scheck(f'camera {tag}: the client lives through it', client.alive())
            # every slot on the client is placed by the host's camera: none is left without a
            # floor tile (bondview.c's stand-in, which kept #83 from crashing)
            bare = [c.find(r'camera: player \d+ has no floor tile.*', mark[c.name]) for c in copies]
            scheck(f'camera {tag}: every player\'s camera has a floor tile', not any(bare),
                   '; '.join(m.group(0) for m in bare if m))
            cheat(host, 'camback', r'cheathook: camera back to Bond')
            wait(f'camera {tag}: the client\'s cutscene ends',
                 lambda: client.find(r'seat \d cutscene ends', mark['client']), 15)
            scheck(f'camera {tag}: the client lives on after it', client.alive())

    def toptext():
        cheat(host, f'toptext{args.text}', r'cheathook: top text ')
        pause(1.0)
        for c in copies:
            log(f'  shot {shot(c, f"toptext_{c.name}")}')
        scheck('toptext: shown', True)

    def outro():
        # --at: where the mission's end is set off, "x y z degrees" or "pad N" (Dam: pad 330,
        # the bungee platform's room); the objectives count as complete (the objdone hook)
        if not args.at:
            raise Stop('--at: where the mission\'s end is set off')
        invincible()
        cheat(host, 'objdone', r'cheathook: objectives count as complete')
        mark = {c.name: len(c.lines) for c in copies}
        if args.at.startswith('pad'):
            host.hook('gevr_warp.txt', args.at.split()[1])
            wait('host: warped', lambda: host.find(r'warphook: pad -?\d+ (->|has no)', mark['host']), 10)
        else:
            x, y, z, ang = (float(v) for v in args.at.split())
            warp(host, x, y, z, ang)
        wait('the host\'s ending scene waits on a press', lambda: host.find(r'host view: .*stop_time_flag 1', mark['host']), 60)
        wait('the client follows it', lambda: client.find(r'seat \d cutscene (starts|on)', mark['client']), 10)
        for n in range(4):   # the scene as it plays: a shot of each screen every 2 s
            pause(2.0)
            for c in copies:
                log(f'  shot {shot(c, f"outro{n}_{c.name}")}')
        views = client.findall(r'coop: seat \d cutscene .*', mark['client'])
        for v in views[-3:]:
            log('  client: ' + v.group(0))
        hosts = host.findall(r'coop: host view: .*', mark['host'])
        for v in hosts[-2:]:
            log('  host: ' + v.group(0))
        # #404: Bond's own outro list fades back in (Dam, Surface 1, Bunker 1, Depot, Streets,
        # Bunker 2) and ends the stage, as solo plays it; before the fix his body stayed
        # hidden from chr_hide_all, the list never ran, and both screens stayed black for a press
        def lit():
            # once the ending camera is on (camera mode 7, CAMERAMODE_POSEND) and has faded to
            # black, it comes back below 0.1
            views = [(int(m.group(1)), float(m.group(2))) for m in
                     host.findall(r'coop: host view: camera mode (\d+), fade ([\d.]+)', mark['host'])]
            ending = [f for (mode, f) in views if mode == 7]
            dark = next((k for k, f in enumerate(ending) if f > 0.9), None)
            return dark is not None and any(f < 0.1 for f in ending[dark:])

        end = time.time() + 45
        while time.time() < end and not all(c.find(r'stage: switching to', mark[c.name]) for c in copies):
            pause(0.5)
        ended = all(c.find(r'stage: switching to', mark[c.name]) for c in copies)
        for v in host.findall(r'coop: host view: .*', mark['host'])[-4:]:
            log('  host: ' + v.group(0))
        scheck('7. the ending scene fades back in on the host', lit())
        scheck('7. the ending scene ends the mission on its own, for both', ended)
        if not ended:   # free the run: the client's press still ends it (#379)
            since = {c.name: len(c.lines) for c in copies}
            client.press('b', every=0)
            wait('the client\'s press ends the scene on the host',
                 lambda: host.find(r'player 1 ends the scene: the screen fades out', since['host']), 10)
            wait('both leave the mission', lambda: all(c.find(r'stage: switching to', since[c.name]) for c in copies), 30)

    def pickup():
        """#380: the client knocks a gun lying near it, then walks onto it as its copy flies,
        slides and settles: it takes it. Every pickup refused near a gun is logged with its check."""
        invincible()
        hx, hy, hz, hang = armed_guards()
        mark = {c.name: len(c.lines) for c in copies}
        n = int(cheat(host, 'surrender900', r'cheathook: surrender 900: (\d+) guards').group(1))
        wait('the guns at rest on the host', lambda: len(rests(host, mark['host'])) >= n, 25)
        pause(2.0)
        took = 0
        back = (hx - math.sin(math.radians(hang)) * 700, hz - math.cos(math.radians(hang)) * 700)
        warp(client, back[0], hy, back[1], hang)
        for k, ((g, h), at) in enumerate(list(rests(host, mark['host']).items())):
            if host.find(rf"guard {g}'s gun \(hand {h}\) was taken", mark['host']):
                continue
            since = {c.name: len(c.lines) for c in copies}
            warp(client, at[0] + 250, at[1] + 60, at[2], facing(at[0] + 250, at[2], at[0], at[2]))
            cheat(client, 'knock', r'cheathook: knock: ')
            wait('the knock on the host', lambda: host.find(r"knocked by a shot at", since['host']), 10)
            wait('its rest on the host', lambda: host.find(REST_RX, since['host']), 20)
            m = host.findall(REST_RX, since['host'])[-1]
            g2, h2 = int(m.group(1)), int(m.group(2))
            rx, ry, rz = (float(v) for v in m.groups()[2:5])
            # onto it at once: its copy here may still be flying or sliding
            warp(client, rx, ry + 60, rz, hang)
            got = client.find(rf"player 1 took guard {g2}'s gun", since['client'])
            for _ in range(30):
                if got:
                    break
                pause(0.2)
                got = client.find(rf"player 1 took guard {g2}'s gun", since['client'])
            state = 'flying' if not client.find(rf"guard {g2}'s gun \(hand {h2}\) lies \S+ from the host's", since['client']) \
                else 'settled' if client.find(rf"guard {g2}'s gun \(hand {h2}\): this copy now lies", since['client']) else 'sliding'
            log(f'  knock {k}: guard {g2}\'s gun rests at {rx:.0f} {ry:.0f} {rz:.0f}; the client stepped on it '
                f'(its copy then {state}): {"taken" if got else "NOT taken"}')
            took += bool(got)
            warp(client, back[0], hy, back[1], hang)   # off the other guns
            pause(1.0)
        # every gun the client took, however: a knocked gun can land by another and one step
        # takes both, so the other is skipped above as taken already
        took = len({m.group(1) for m in client.findall(r"player 1 took guard (\d+)'s gun", mark['client'])})
        refused = client.findall(r'coop: player 1 does not pick up item \d+ \((.*?)\): ([^;]*);', mark['client'])
        why = sorted({m.group(2) for m in refused})
        scheck('5. the client takes each gun it walks onto after a knock', took == n, f'{took} of {n}')
        scheck('5. pickups refused near a gun name only expected checks',
               all(w in ('out of reach', 'still flying') for w in why), ', '.join(why) or 'none refused')

    SCENARIOS = {'probe': probe, 'surrender': surrender, 'keydrop': keydrop, 'keys': keys, 'keysjoin': keysjoin, 'launchdata': launchdata, 'shotpickup': shotpickup,
                 'latejoin': latejoin, 'door': door, 'outro': outro, 'pickup': pickup,
                 'toptext': toptext, 'hatch': hatch, 'leave': leave, 'hostleave': hostleave, 'hostleavemenu': hostleavemenu, 'gueststall': gueststall, 'hoststops': hoststops, 'chaselist': chaselist, 'faraway': faraway, 'padjoin': padjoin,
                 'guardaim': guardaim, 'control': control, 'camera': camera, 'playerdrop': playerdrop,
                 'hackhost': hackhost, 'hackguest': hackguest,
                 'cutscene': cutscene, 'cutscenehostleave': cutscenehostleave, 'hacklist': hacklist,
                 'tracers': tracers, 'guardtracers': guardtracers, 'blood': blood, 'diorama': diorama, 'toys': toys, 'watcherdrop': watcherdrop}

    # what the scenario reached: the checks below judge whatever it got to
    level_at = {}   # each copy's first log line in the level
    titles = {}     # each copy's window titles in the level
    shots = {}      # each copy's shot of its radar
    mark = {}       # each copy's first log line of the guns' part
    rest_rx = r"coop: guard (\d+)'s gun \(hand (\d)\) rests at (\S+) (\S+) (\S+)$"
    stopped = None
    try:
        # into a co-op match: A hosts, B joins (gevr_net.txt, the launcher's Host and Direct IP)
        host.start(env, args.scenario == 'blood')
        host.hook('gevr_net.txt', 'host coop')
        host.hook('gevr_level.txt', f'{level} {args.difficulty}')
        wait('the host is hosting', lambda: host.find(r'net: Multiplayer server hosted on port'), 40)
        # padjoin: the host alone, its own pads joining (no second copy)
        late = args.scenario in ('latejoin', 'keysjoin', 'padjoin', 'watcherdrop')
        if not late:
            join(client)
        wait('at the briefing', lambda: host.find(r'levelhook: ') and host.menu == 10 and (late or client.menu == 10),
             120, step=lambda: [menus(c) for c in copies if c.proc])
        pause(1.0)
        if args.scenario in ('hostleavemenu', 'hoststops'):
            (hostleavemenu if args.scenario == 'hostleavemenu' else hoststops)()
            raise Done()
        host.script('0 pad start 120')
        wait('the host starts the mission', lambda: host.find(r'net: co-op: the host starts'), 20)
        # played: GoldenEye Tower's stage 33 goes from the intro (4) to its own cutscene (7) within one log read
        wait('playing (the intro over)', lambda: host.played and (late or client.played), 90)
        level_at = {c.name: len(c.lines) for c in copies}
        pause(3.0)
        if args.scenario != 'guns':
            SCENARIOS[args.scenario]()
            raise Done()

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
            # at rest again, or taken: a knock can send the gun into a player, who picks it up
            # in flight (gone from both screens: the pickup's own check, not a fault)
            wait(f'{label}: at rest again on the host, or taken', lambda: host.find(rest_rx, before['host'])
                 or host.find(r"(took|was taken)", before['host']), 20)
            pause(2.5)

        knock(host, 'host knock')
        knock(client, 'client knock')
        pause(1.0)
    except Stop as e:
        stopped = str(e)
    except Done:
        pass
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
    if args.rom_pack:
        for c in copies:
            check(f'{c.name} built the selected ROM pack',
                  bool(c.find(r'mods: built ' + re.escape(args.rom_pack.name) + r"'s cartridge"))
                  and not c.find(r'did not start|did not bind'))
    check('the scenario ran to the end', not stopped, stopped or '')

    # a. both reached Dam, the host saw the client join and each has the other on its screen
    stage = [c.find(rf'stage: switching to {level}\b|net: Starting match on stage {level}!') for c in copies]
    joined = host.find(r'coop: slot 1 (joined|is back)')
    seen = [bool(level_at) and c.find(r'net: remote \d+ at .* (on|off) screen', level_at.get(c.name, 0)) for c in copies]
    if args.scenario in HOST_ONLY:
        check(f'a. the host reaches level {level}', bool(stage[0]), '')
    elif args.scenario == 'hoststops':
        check('a. the client joins', bool(client.find(r'net: Connected! Assigned local slot')), 'by its code' if args.by_code else '')
    elif args.scenario == 'hostleavemenu':
        # the host's "slot 1 joined" is logged in a level, and this host never reaches one
        connected = client.find(r'net: Connected! Assigned local slot')
        check(f'a. the client joins, then as the host reaches level {level}', bool(stage[1]) and bool(connected),
              f'joined {bool(connected)}, level {bool(stage[1])}')
    elif args.scenario == 'watcherdrop':
        # a watcher has no body for the host to see
        check(f'a. both copies reach level {level}, one to watch', all(stage) and joined and seen[1],
              f'level on host/client {bool(stage[0])}/{bool(stage[1])}, host saw the join {bool(joined)}, the client sees the host {bool(seen[1])}')
    else:
        check(f'a. both copies reach level {level} and see each other', all(stage) and joined and all(seen),
              f'level on host/client {bool(stage[0])}/{bool(stage[1])}, host saw the join {bool(joined)}, '
              f'remote player tracked on host/client {bool(seen[0])}/{bool(seen[1])}')
    if args.scenario != 'guns':
        for name, ok, detail in scenario_checks:
            check(name, ok, detail)

    # b. the guns: every rest the host said, the client's own flight ends within max_gap of
    # it and its copy then lies there; both knocks flew on the client too
    if args.scenario != 'guns':
        pass
    elif mark:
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
    for c in copies if args.scenario == 'guns' else ():
        if c.name in shots and shots[c.name].is_file():
            ok, detail = check_radar(shots[c.name])
            check(f'c. radar disc drawn ({c.name})', ok, detail)
            ok, detail = check_radar_ring(shots[c.name], c.lines)
            check(f'c. radar arcs keep their shape ({c.name})', ok, detail)
        else:
            check(f'c. radar disc drawn ({c.name})', False, 'no shot')

    # d. frame rate online
    for c in copies if args.scenario == 'guns' else ():
        got = titles.get(c.name, [])
        both = [(int(m.group(1)), int(m.group(2))) for m in (TITLE_RX.search(t) for t in got) if m]
        game, redraws = (sorted(n)[len(n) // 2] for n in zip(*both)) if both else (0, 0)
        check(f'd. frame rate online ({c.name})', len(both) >= 3 and redraws > 0,
              f'median {game} game frames and {redraws} redraws a second over {len(both)} of {len(got)} titles; '
              f'last "{got[-1] if got else "no window title"}"')

    # e. no crash, no unexpected errors
    for c in copies:
        if c.proc is None and args.scenario in HOST_ONLY:
            continue   # never started
        bad = []
        for line in c.lines:
            if not re.search(r'ERROR|assert|Assert|crash|FATAL|fatal error', line):
                continue
            if re.match(r'(\S+ \S+ )?version: ', line):
                continue   # the build's branch name (t3/suppress-hack-crash-reports) is no error
            if 'reports:' in line and 'crash' not in line.lower():
                continue
            if any(re.search(rx, line) for rx, _ in KNOWN_ERRORS):
                continue
            if args.scenario == 'gueststall' and c is client and re.search(r'ERROR: (watchdog|memory \(stall\))', line):
                continue   # the frame watchdog reports the standstill the scenario makes
            if args.scenario in ('hackhost', 'hackguest') and 'crashdl: crash test armed' in line and 'hack data' in line:
                continue   # the hack exit's own test hook (no crash: gevr_hackdata.txt's lines)
            bad.append(line)
        code = c.proc.returncode if c.proc else None
        if c is host and args.scenario in ('hostleave', 'hostleavemenu', 'cutscenehostleave'):
            code = 0   # killed on purpose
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
