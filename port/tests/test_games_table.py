"""Open Games as a table (issue #447; src/game/front.c frontFolderTableDraw, gevr_online.c
onlineGamesDraw): Game, Mode, Map, State, Players and Ping in columns, on the folder's own paper.
Played on the hidden PC build against a fake lobby service with eleven games, long names, full
ones and ones to watch only among them; on a 4:3 screen and a 16:9 one, at once:

  a. the columns stand in order inside the paper, each with room for its words; a lobby service
     that says no ping (one from before it) gets no column for it;
  b. in the picture nothing written in one column runs into the next, and every column of
     every game says something (a map cut to "." was the first draft's bug);
  c. eight games a page: the pad's down goes from the page's own rows onto the games and past
     the eighth to page 2, whose own rows stay on top;
  d. the wheel and the arrows at the foot turn the pages, choosing nothing;
  e. the mouse on a game lights that game, and A asks Play or Watch for it; so does a finger;
  f. the keyboard's Down and Enter do too.

Needs a PC build and the ROM. Nothing goes online (127.0.0.1).
"""
import re
import sys
import tempfile
import threading
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from PIL import Image

from test_boot_straight import run
from test_mpfolder_restored import TO_LIST, FakeLobby, QuietServer, game, start
from test_online_folder import TROWS, kill_copies, script
from test_split_playtest import find_build, find_rom

# the weapon sets differ from row to row: the info line says whose row is lit
GAMES = [
    game('CTFGAME1', name='Ops Room', stage=29, weapons=14, players=3, maxPlayers=8, scenario=13, phase='in_progress'),
    game('COOPGAM1', name="Bond's Coop Campaign", stage=0x80 | 33, weapons=1, players=1, maxPlayers=2, phase='in_progress'),
    game('HORDEGM1', name='Wave Night', stage=0x7F, weapons=34, players=2, maxPlayers=4, phase='lobby'),
    game('GOLDGUN1', name='The Really Quite Long Game Name', stage=36, weapons=12, players=11, maxPlayers=16, scenario=3, phase='lobby'),
    game('DEDICAT1', name='GoldenEye VR Server 1', stage=34, weapons=3, players=0, maxPlayers=8, scenario=0, dedicated=True, phase='warmup'),
    game('FULLGAM1', name='Full House', stage=36, weapons=10, players=4, maxPlayers=4, scenario=3, phase='in_progress'),
    game('GUNGAME1', name='WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW', stage=31, weapons=0, players=5, maxPlayers=8, scenario=10, phase='lobby'),
    game('WATCHONL', name='Headsets Only', stage=24, weapons=5, players=2, maxPlayers=8, scenario=1, vrOnly=True, phase='in_progress', spectators=1),
    game('PAGETWO1', name='A', stage=23, weapons=6, players=1, maxPlayers=2, scenario=0, phase='lobby'),
    game('PAGETWO2', name='Second Page', stage=22, weapons=7, players=1, maxPlayers=4, scenario=0, phase='lobby'),
    game('PAGETWO3', name='Third', stage=38, weapons=2, players=1, maxPlayers=4, scenario=0, phase='lobby'),
]
FIRST_GAME = 3   # TROWS: Servers, Hide Button Reload, the columns' names, then the games
UP, DOWN = (648, 869), (731, 869)   # the foot's arrows, window thousandths
PAPER = (0x2c, 0x17e)
COLS = ('game', 'mode', 'map', 'state', 'players', 'ping')
PINGS = (25, 105, 45, None, 5, 250, 999, 60, 35, 80, 120)   # the service's estimates, one not known


class OldService(FakeLobby):
    """the lobby service from before the ping"""
    def reply(self, body, status=200):
        super().reply(re.sub(r', "ping": (\d+|null)', '', body), status)


def service(handler):
    server = QuietServer(('127.0.0.1', 0), handler)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    return server, {'GEVR_LOBBY_URL': f'http://127.0.0.1:{server.server_address[1]}/v1/lobbies'}


def hover(at, x, y):
    return [f'{at} mouse {x} {y}', f'{at + 250} mouse {x + 1} {y + 1}']


# the pad: down to the first game, a picture; down past the page's last game; the wheel back up,
# the arrows both ways; the mouse on the third game, A: Play or Watch
PADS = (TO_LIST + ['25000 pad dpdown 100', '25500 pad dpdown 100', '26200 shot table']
        + [f'{26700 + 400 * k} pad dpdown 100' for k in range(8)] + ['30500 shot page2', '31000 wheel 1', '31800 wheel -1', '32600 wheel 1']
        + hover(33200, *DOWN) + ['33800 click 120'] + hover(34600, *UP) + ['35200 click 120']
        + hover(36000, 420, TROWS[FIRST_GAME + 3]) + ['36800 shot hover', '37000 pad a 100', '38500 shot ask', '39000 quit'])
# the keyboard to the second game, Enter, E (the pad's B); then a finger on the fifth
KEYS = (TO_LIST + [f'{25000 + 500 * k} key Down 100' for k in range(3)] + ['26600 shot table', '27000 key Return 100', '28500 key E 100',
        f'30500 touch down 420 {TROWS[FIRST_GAME + 4]}', f'30600 touch up 420 {TROWS[FIRST_GAME + 4]}', '32500 shot ask', '33000 quit'])


def columns(log):
    """the first page's line: (first row, last, rows, page, pages, own rows, [columns' lefts], the right end)"""
    out = []
    for m in re.finditer(r'folder: table rows (\d+) to (\d+) of (\d+), page (\d+) of (\d+), under (\d+); columns at ([\d ]+) to (\d+)', log):
        n = [int(v) for v in m.groups()[:6]]
        out.append((*n, [int(v) for v in m.group(7).split()], int(m.group(8))))
    return out


def said_and_asked(log):
    """where Play or Watch came up, and the games' info lines before it: [place], [(place, words)]"""
    return ([m.start() for m in re.finditer(r'folder: rows on page 24: Play; Watch', log)],
            [(m.start(), m.group(1)) for m in re.finditer(r'folder: info "([^"]*)"', log) if 'Play or watch' in m.group(1)])


def ink(im, x0, x1, row):
    """the darkest pixel's brightness in canvas columns x0..x1 of the table's row (the menu is 440 x 330 in the
    window's middle)"""
    scale = im.height / 330.0
    left = (im.width - 440 * scale) / 2
    mid = TROWS[row] * im.height / 1000.0
    px = im.load()
    return min(px[x, y] for x in range(round(left + x0 * scale), round(left + x1 * scale) + 1)
               for y in range(round(mid - 6 * scale), round(mid + 6 * scale)))


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    temp = Path(tempfile.mkdtemp(prefix='gevr-games-table-'))
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    (server, env), (old, oldenv) = service(FakeLobby), service(OldService)
    start([dict(g, ping=ping) for g, ping in zip(GAMES, PINGS)])

    def play(tag, shape, lines, env=env):
        folder = temp / tag
        code, log = run(build, rom, folder, script(lines),
                        {'goldeneye-vr.ini': f'[VR]\nFrameRate=60\nScreenShape={shape}\nMpHideButton=0\nMpServerFilter=0\n'}, env_extra=env)
        kill_copies(folder)
        # the game's own two logs, once each (run's has the copy's output too): the table's lines in one, the page's in the other
        log = '\n'.join((folder / n).read_text(errors='replace') for n in ('gevr.log', 'vr_debug.txt') if (folder / n).exists())
        return code, log, {p.stem: p for p in (folder / 'shots').glob('*.bmp')}

    try:
        with ThreadPoolExecutor(3) as pool:
            pads = pool.submit(play, 'pads43', 0, PADS)
            keys = pool.submit(play, 'keys169', 1, KEYS)
            before = pool.submit(play, 'old43', 0, TO_LIST + ['26200 shot table', '27000 quit'], oldenv)
            pads, keys, before = pads.result(), keys.result(), before.result()
    finally:
        server.shutdown()
        old.shutdown()

    for tag, (code, log, shots), want, cols in (('4:3', pads, 4, 6), ('16:9', keys, 2, 6), ('an older service', before, 1, 5)):
        lines = columns(log)
        check(f'{tag}: ran to the end', code == 0 and len(shots) == want and lines, f'exit {code}, shots {sorted(shots)}, {lines[:1]}')
        if not lines or 'table' not in shots:
            continue
        at, end = lines[0][6], lines[0][7]
        room = [b - a for a, b in zip(at, at[1:] + [end])]
        check(f'a. {tag}: {cols} columns in order inside the paper', len(at) == cols and at == sorted(at) and PAPER[0] <= at[0] and end <= PAPER[1], f'{at} to {end}')
        check(f'a. {tag}: each has room', room[0] >= 0x4c and min(room[1:4]) >= 0x32 and min(room[4:]) >= 0x18, f'{dict(zip(COLS, room))}')
        im = Image.open(shots['table']).convert('L')
        for k, g in enumerate(GAMES[:8]):
            row = FIRST_GAME + k
            run_in = {COLS[c]: ink(im, at[c] - 4, at[c] - 2, row) for c in range(1, cols)}
            said = {COLS[c]: ink(im, at[c], min(at[c] + 24, (at + [end])[c + 1]), row) for c in range(cols) if not (c == 1 and 'scenario' not in g and g['stage'] < 0x7F)}
            check(f'b. {tag}: {g["name"][:14]}: no column runs into the next', min(run_in.values()) > 95, f'{run_in}')
            check(f'b. {tag}: {g["name"][:14]}: every column says something', max(said.values()) < 140, f'{said}')

    code, log, shots = pads
    pages = [(l[3], l[0], l[1], l[4], l[5]) for l in columns(log)]
    check('c. eight games a page, the page\'s own two rows above', pages[:1] == [(1, 1, 8, 2, 2)], f'{pages}')
    check('c. down past the eighth game: page 2', pages[1:2] and pages[1][0] == 2 and pages[1][1] == 9, f'{pages}')
    check('d. the wheel up, down, up: pages 1, 2, 1', [p[0] for p in pages[2:5]] == [1, 2, 1], f'{pages}')
    check('d. the arrows: page 2, then 1', [p[0] for p in pages[5:7]] == [2, 1], f'{pages}')
    asks, infos = said_and_asked(log)
    check('d. none of it chose a game: asked once, at the end', len(asks) == 1 and 'joining' not in log.lower(), f'{len(asks)} asked')
    lit = [w for p, w in infos if asks and p < asks[0]][-1:]
    check('e. the mouse on the fourth game lights it and A asks for it', lit and re.search(r'In lobby', lit[0]) and shots.get('ask'), f'{lit}')

    code, log, shots = keys
    asks, infos = said_and_asked(log)
    check('f. the keyboard asks for the second game, a finger for the fifth', len(asks) == 2, f'{len(asks)} asked')
    if len(asks) == 2:
        first = [w for p, w in infos if p < asks[0]][-1]
        second = [w for p, w in infos if asks[0] < p < asks[1]][-1]
        check('f. Down three times and Enter: Bond\'s, a co-op game', 'Secret Agent' in first, first)
        check('e. the finger\'s: the server', 'Server' in second, second)

    if failed:
        print(f'run folders kept: {temp}')
    print('FAIL' if failed else 'PASS: Open Games reads as a table, and every way of pointing works on it')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
