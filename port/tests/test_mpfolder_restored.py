"""Jobs the v0.5.34 launcher did that the Multiplayer folder (src/game/gevr_online.c) does
again, played on the hidden PC build with a player's pad, against a fake lobby service
that keeps the real one's rules (services/lobbies: a flat input class leaves out VR-only
games and is refused their join):

  1. Open Games' "Hide Button Reload" row: a saved On hides a game where someone reloads
     with the button; the row turns it Off, the game shows, A joins it. LAN Games has the
     same rows; a VR player also gets "Hide Flat Players" (MpHideFlat) on both.
  2. A flat player's Open Games lists a VR-only game (asked with no input class, 255),
     marked to watch only; A watches it, the join sent with no class, so the service
     lets the watcher in (as the web page's Spectate did).
  2b. Play and watch are the host's two rules apart: a VR-only, hand-reload-only game whose host
     takes watchers is listed to a flat player who reloads with the button, and watched; a
     VR-only game whose host turns watchers away (allowSpectators false) is not offered.
  2c. Play or Watch (owner, 2026-12-08: "It should let me join as a spectator or as a player"):
     A on a game one can both play and watch asks which, and joins nothing yet; Watch below it
     watches. Test 1's join goes through the same page's Play.
  2d. Open Games has no WATCH tab (owner, 2026-12-10: "not sure why the top right tab says
     WATCH when joining a game... doesn't it ask after you select the match how you want to
     join?"): the page logs no tab; START on a game watches nothing, it asks Play or Watch
     as A does.
  3. FACE's Character row: Player 2 chosen, Character stepped: Guest2Chr saved (the
     launcher's guest table's), the seat's config handed on for their join.
  5. Host a Game's Favorites page (the launcher's): each map, then each weapon set, A marks
     one for Shuffle and Playlist, More to the next page; saved (MpFavStages, MpFavSets).
  6. Join by Address takes a 125-character hostname:port whole: typed, joined, kept among the
     recent servers, and joined whole from there (the launcher's Custom server took 127);
     and handed over whole by a keyboard window (Vision Pro's, the web page's field:
     input.c inputTextReplace), not through a buffer shorter than the box.
  7. Open Games pages its list (More, 16 games a page): forty games, the 33rd watched,
     after the list's automatic refreshes (the same forty) have kept page 3.
Needs a PC build and the ROM, found as test_split_playtest.py finds them. Nothing goes
online (127.0.0.1, GEVR_TEST_LOOPBACK).
"""
import http.server
import json
import re
import shutil
import sys
import tempfile
import threading
from pathlib import Path
from urllib.parse import parse_qs, urlparse

from test_boot_straight import run
from test_online_folder import LIFT, LROWS, ROW, TO_FACE, TO_FOLDER, kill_copies, on_page, script
from test_split_playtest import find_build, find_rom

ROOT = Path(__file__).resolve().parents[2]
# Open Games (the main sheet's third row), from Online's pages
# Open Games (Online's third row), its page waited for (pc_testinput.c "wait"): a busy computer's comes late
TO_LIST = TO_FOLDER + ['21000 pad dpdown 100', '21500 pad dpdown 100', '22300 pad a 100', on_page(22800, 'list')]


class FakeLobby(http.server.BaseHTTPRequestHandler):
    """the lobby service: the list of LOBBIES, a join answered; the real one's rules for
    "VR players only" (a flat inputClass, 1 to 3: no VR-only game listed, its join refused)"""

    LOBBIES = []
    seen = []     # "METHOD path", every request
    bodies = {}   # path: the JSON a POST sent

    def reply(self, body, status=200):
        data = body.encode()
        self.send_response(status)
        self.send_header('Content-Type', 'application/json')
        self.send_header('Content-Length', str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    @staticmethod
    def flat(value):
        return value is not None and str(value) in ('1', '2', '3')

    def do_GET(self):
        FakeLobby.seen.append(f'{self.command} {self.path}')
        query = parse_qs(urlparse(self.path).query)
        flat = self.flat((query.get('inputClass') or [None])[0])
        games = [g for g in FakeLobby.LOBBIES if not (g.get('vrOnly') and flat)]
        self.reply(json.dumps({'lobbies': games}))

    def do_POST(self):
        FakeLobby.seen.append(f'{self.command} {self.path}')
        raw = self.rfile.read(int(self.headers.get('Content-Length') or 0))
        try:
            body = json.loads(raw or b'{}')
        except ValueError:
            body = {}
        FakeLobby.bodies[urlparse(self.path).path] = body
        if self.path.endswith('/joins'):
            code = urlparse(self.path).path.split('/')[-2]
            game = next((g for g in FakeLobby.LOBBIES if g['code'] == code), None)
            if game and game.get('vrOnly') and self.flat(body.get('inputClass')):
                self.reply('{"error":"This game is for VR players only"}', 403)
            else:
                self.reply('{"id":"j1","joinToken":"t1"}')
        elif self.path.endswith('/quickplay'):
            self.reply('{"action":"host"}')
        else:
            self.reply('{}')

    do_PUT = do_POST
    do_DELETE = do_GET

    def log_message(self, *args):
        pass


class QuietServer(http.server.ThreadingHTTPServer):
    def handle_error(self, request, client_address):
        pass


def fake_lobby():
    server = QuietServer(('127.0.0.1', 0), FakeLobby)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    return server, {'GEVR_LOBBY_URL': f'http://127.0.0.1:{server.server_address[1]}/v1/lobbies'}


def game(code, **extra):
    return dict({'code': code, 'name': code.title(), 'stage': 0, 'weapons': 0, 'players': 1, 'maxPlayers': 8,
                 'phase': 'waiting'}, **extra)


def own(folder, name):
    p = Path(folder) / name
    return p.read_text(errors='replace') if p.exists() else ''


def start(lobbies):
    FakeLobby.LOBBIES = lobbies
    FakeLobby.seen.clear()
    FakeLobby.bodies.clear()


def filters(build, rom, folder, lobby):
    """1. Hide Button Reload: saved On, the button game hidden; the row turns it Off, A joins it"""
    start([game('BUTTON01', buttonPlayers=2)])
    lines = TO_LIST + ['25000 pad dpdown 100', '26000 pad a 100', '27500 pad dpdown 100', '28500 pad a 100', '29300 pad a 100', '32000 quit']
    code, log = run(build, rom, folder, script(lines), {'goldeneye-vr.ini': '[VR]\nFrameRate=60\nMpHideButton=1\n'},
                    env_extra=lobby)
    vr = own(folder, 'vr_debug.txt')
    assert 'online: hide games with button reload off' in vr, f'the row did not turn it off (exit {code})'
    assert re.search(r'^MpHideButton=0$', own(folder, 'goldeneye-vr.ini'), re.M), 'MpHideButton=0 not saved'
    assert 'POST /v1/lobbies/BUTTON01/joins' in FakeLobby.seen, f'the shown game was not joined: {FakeLobby.seen}'
    assert 'online: play or watch BUTTON01' in vr and 'online: join BUTTON01' in log, 'not joined by the Play or Watch page'
    # the VR player's other box, and LAN Games' rows (a flat PC has neither the VR row nor a LAN game here)
    source = (ROOT / 'src/game/gevr_online.c').read_text(encoding='utf-8')
    rows = source[source.index('static void onlineFilterRows'):]
    rows = rows[:rows.index('\n}\n')]
    assert re.search(r'if \(gevrOnlineLocalPlaysVr\(\)\) add\(rows, n, ROW_HIDEFLAT', rows), 'no VR-only Hide Flat Players row'
    for sheet in ('ONLINE_LIST', 'ONLINE_LAN'):
        case = source[source.index(f'case {sheet}:', source.index('static s32 onlineRows')):]
        case = case[:case.index('break;')]
        assert 'onlineFilterRows(rows, &n);' in case, f'{sheet} has no filter rows'
    return 'the saved filter shown and turned off, the game joined; the VR row and LAN Games have them'


def watch_vr_only(build, rom, folder, lobby):
    """2. a VR-only game on a flat PC: listed, A watches it, the join not refused"""
    start([game('VRONLY01', vrOnly=True)])
    lines = TO_LIST + ['25000 pad dpdown 100', '25500 pad dpdown 100', '26500 pad a 100', '31000 quit']
    code, log = run(build, rom, folder, script(lines), env_extra=lobby)
    lists = [r for r in FakeLobby.seen if r.startswith('GET /v1/lobbies?')]
    assert lists and all('inputClass=255' in r for r in lists), f'the list asked as a flat player: {lists}'
    assert 'online: watch VRONLY01' in log, f'A did not watch the VR-only game (exit {code}): {FakeLobby.seen}'
    body = FakeLobby.bodies.get('/v1/lobbies/VRONLY01/joins')
    assert body is not None and not FakeLobby.flat(body.get('inputClass')), f'the watch join sent a flat class: {body}'
    return 'listed to a flat player, A watches it, the service lets the watcher in'


def play_or_watch(build, rom, folder, lobby):
    """2c. A on a game to play or watch: asked which, nothing joined; Watch watches it"""
    start([game('CHOOSE01')])
    lines = TO_LIST + ['25000 pad dpdown 100', '25500 pad dpdown 100', '26500 pad a 100', '28000 shot asked',
                       '29000 pad dpdown 100', '30000 pad a 100', '34000 quit']
    asked_only = TO_LIST + ['25000 pad dpdown 100', '25500 pad dpdown 100', '26500 pad a 100', '31000 quit']
    code, log = run(build, rom, folder / 'asked', script(asked_only), env_extra=lobby)
    vr = own(folder / 'asked', 'vr_debug.txt')
    assert 'online: play or watch CHOOSE01' in vr, f'A did not ask Play or Watch (exit {code})'
    assert 'POST /v1/lobbies/CHOOSE01/joins' not in FakeLobby.seen, f'A joined before Play or Watch: {FakeLobby.seen}'
    FakeLobby.seen.clear()
    code, log = run(build, rom, folder / 'watched', script(lines), env_extra=lobby)
    assert 'online: watch CHOOSE01' in log and 'online: join CHOOSE01' not in log, f'Watch did not watch (exit {code})'
    assert 'POST /v1/lobbies/CHOOSE01/joins' in FakeLobby.seen, f'no watch join asked: {FakeLobby.seen}'
    return 'A asks Play or Watch and joins nothing; Watch watches the game'


def no_watch_tab(build, rom, folder, lobby):
    """2d. Open Games without the WATCH tab: none logged; START on a game joins nothing, it asks"""
    start([game('TABLESS1')])
    # START on the game: with no tab it is the pad's select, as A (frontPanelPad): it asks
    lines = TO_LIST + ['25000 pad dpdown 100', '25500 pad dpdown 100', '26500 pad start 100', '29000 quit']
    code, log = run(build, rom, folder, script(lines), env_extra=lobby)
    text = log + own(folder, 'vr_debug.txt')
    tabs = sorted(set(re.findall(r'folder: tab (\S+) on page (\d+)', text)))
    assert tabs and not any(word == 'WATCH' for word, _ in tabs), f'a WATCH tab (exit {code}): {tabs}'
    watched = 'online: watch TABLESS1' in text or 'POST /v1/lobbies/TABLESS1/joins' in FakeLobby.seen
    assert not watched, f'START watched the game: {FakeLobby.seen}'
    assert 'online: play or watch TABLESS1' in text, f'START did not ask Play or Watch, as A does (exit {code})'
    return 'no tab on Open Games; START watches nothing, it asks Play or Watch as A does'


def watch_rules(build, rom, folder, lobby):
    """2b. can play and can watch apart: the hand-reload-only VR game watched, the one that
    takes no watchers not offered"""
    start([game('NOWATCH1', vrOnly=True, allowSpectators=False),
           game('HANDVR01', vrOnly=True, handReloadOnly=True, allowSpectators=True)])
    lines = TO_LIST + ['25000 pad dpdown 100', '25500 pad dpdown 100', '26500 pad a 100', '31000 quit']
    code, log = run(build, rom, folder, script(lines), env_extra=lobby)
    watched = re.findall(r'online: (?:watch|join) (\S+)', log)
    assert 'POST /v1/lobbies/NOWATCH1/joins' not in FakeLobby.seen, f'offered a game that takes no watchers: {watched}'
    assert 'online: watch HANDVR01' in log, f'the hand-reload-only VR game was not watched (exit {code}): {watched}'
    assert 'POST /v1/lobbies/HANDVR01/joins' in FakeLobby.seen, f'no watch join asked for it: {FakeLobby.seen}'
    return 'the game that takes watchers listed and watched past its reload rule; the one that takes none not offered'


def guest_character(build, rom, folder):
    """3. FACE: Player 2, then Character stepped: saved as Guest2Chr"""
    # FACE's rows (window thousandths): Player the first, Character the seventh (no photos: no Remove)
    player, character = 383 - LIFT, 747 - LIFT   # nine rows: lifted
    lines = TO_FACE + [f'21000 mouse 290 {player}', f'21300 mouse 291 {player + 1}', '22000 pad dpright 100',
                              f'23000 mouse 290 {character}', f'23300 mouse 291 {character + 1}', '24000 pad dpright 100',
                              '25500 quit']
    ini = '[VR]\nFrameRate=60\nGuest2Chr=1\n'
    code, log = run(build, rom, folder, script(lines), {'goldeneye-vr.ini': ini})
    vr = own(folder, 'vr_debug.txt')
    assert "face: player 2's character is" in vr, f'no Character row stepped for player 2 (exit {code})'
    saved = own(folder, 'goldeneye-vr.ini')
    assert re.search(r'^Guest2Chr=2$', saved, re.M), 'Guest2Chr=2 not saved: ' + ' '.join(re.findall(r'Guest\dChr=\d+', saved))
    return "player 2's character chosen on FACE and saved"


def favorites(build, rom, folder):
    """5. Host a Game's Favorites: a map marked on its first page, a weapon set on the next"""
    host, seventh = ROW['host'], LROWS[6]   # Online's Host a Game; Favorites' seventh row (17 rows: lifted)
    # Host Options (docs/in-game-launcher.md step 9): the pointer that chose Host leaves the cursor on
    # Scenario and is moved off; up twice is the START tab, up again Start Hosting, up again Favorites.
    # Each step waits for the page or mark it follows (pc_testinput.c "wait"; the full suite,
    # 2026-12-18: nothing marked, the presses ahead of a busy computer's pages)
    lines = TO_FOLDER + [f'21000 mouse 300 {host}', f'21300 mouse 301 {host + 1}', '22000 pad a 100', on_page(22300, 'host'),
                         '22600 mouse 30 960'] + [f'{23000 + 400 * k} pad dpup 100' for k in range(4)] + [
                         '24800 pad a 100', on_page(25100, 'favorites'),
                         # the pointer on the Favorites page's seventh row (the seventh map): A marks it
                         f'25300 mouse 300 {seventh}', f'25600 mouse 301 {seventh + 1}', '26000 pad a 100',
                         '26500 wait favorites: map ']
    # up seven: past the first map to the page's last row, More; A: page 2 on its first item;
    # up: More again, A: page 3 (the 33 maps' last, then the weapon sets); down: the first set, A
    lines += [f'{27000 + 400 * k} pad dpup 100' for k in range(7)] + ['30000 pad a 100', '30500 wait online: page 2 of',
                                                                       '31000 pad dpup 100', '31800 pad a 100',
                                                                       '32300 wait online: page 3 of', '32800 pad dpdown 100',
                                                                       '33500 pad a 100', '35000 quit']
    code, log = run(build, rom, folder, script(lines), {'goldeneye-vr.ini': '[VR]\nFrameRate=60\nMpMode=0\n'})
    vr = own(folder, 'vr_debug.txt')
    marked = re.findall(r'favorites: (map|weapon set) (.+) on', vr)
    assert [k for k, _ in marked] == ['map', 'weapon set'], f'not a map then a weapon set marked (exit {code}): {marked}'
    ini = own(folder, 'goldeneye-vr.ini')
    assert re.search(r'^MpFavStages=64$', ini, re.M), 'the seventh map not saved: ' + ' '.join(re.findall(r'MpFav\w+=\d+', ini))
    assert re.search(r'^MpFavSets=1$', ini, re.M), 'the first weapon set not saved'
    return f'marked {marked[0][1]} and {marked[1][1]} before hosting, both saved'


# a dedicated server's long name and port: 125 characters (the launcher's box took 127)
LONG_ADDRESS = 'g' * 55 + '.' + 'h' * 55 + '.invalid:27999'
# Join by Address: Online's ninth row
TO_ADDRESS = TO_FOLDER + [f'{20700 + 300 * k} pad dpdown 100' for k in range(8)] + ['23800 pad a 100']


def long_address(build, rom, folder):
    """6. a 125-character server address: typed whole, joined whole, kept whole among the
    recent servers; a run with it saved joins it whole from the recents"""
    chunks = [LONG_ADDRESS[i:i + 25] for i in range(0, len(LONG_ADDRESS), 25)]   # an SDL text event holds 31
    lines = TO_ADDRESS + ['25000 pad a 100'] + [f'{26000 + 300 * k} text {c}' for k, c in enumerate(chunks)] + [
        '28500 key Return 100', '31000 quit']
    code, log = run(build, rom, folder / 'typed', script(lines))
    joined = re.findall(r'online: join address (\S+)', own(folder / 'typed', 'vr_debug.txt'))
    assert joined == [LONG_ADDRESS], f'the typed address was not joined whole (exit {code}): {joined}'
    saved = re.search(r'^MpCustomServers=(.*)$', own(folder / 'typed', 'goldeneye-vr.ini'), re.M)
    assert saved and saved.group(1) == LONG_ADDRESS, f'not kept whole among the recent servers: {saved and saved.group(1)}'
    # the next run: the recent server (Address, Join, Watch, then it), A joins it
    lines = TO_ADDRESS + ['25000 pad dpdown 100', '25500 pad dpdown 100', '26000 pad dpdown 100', '27000 pad a 100',
                          '30000 quit']
    code, log = run(build, rom, folder / 'recent', script(lines),
                    {'goldeneye-vr.ini': f'[VR]\nFrameRate=60\nMpCustomServers={LONG_ADDRESS}\n'})
    joined = re.findall(r'online: join address (\S+)', own(folder / 'recent', 'vr_debug.txt'))
    assert joined == [LONG_ADDRESS], f'the recent server was not joined whole (exit {code}): {joined}'
    # a keyboard window's whole text (Vision Pro's, the mobile web page's field), then its Return
    lines = TO_ADDRESS + ['25000 pad a 100', f'26000 keyboard {LONG_ADDRESS}', '27500 key Return 100', '30000 quit']
    code, log = run(build, rom, folder / 'window', script(lines))
    joined = re.findall(r'online: join address (\S+)', own(folder / 'window', 'vr_debug.txt'))
    assert joined == [LONG_ADDRESS], f'the keyboard window\'s address was not joined whole (exit {code}): {joined}'
    return (f'a {len(LONG_ADDRESS)}-character address typed, joined, kept and joined again from the recents, '
            'and handed over whole by a keyboard window')


def paging(build, rom, folder, lobby):
    """7. forty open games: More pages through them; the list refreshed (the same forty, read
    over more than one frame: 32 lobby events a frame) keeps page 3; the 33rd watched there"""
    start([game(f'GAME{k:04d}') for k in range(1, 41)])
    # rows: Servers, Hide Button Reload, a page of 16 games, More, Refresh (no tab: 2d): up two
    # is More; A pages on (the cursor on the page's first game); up four is More again
    ups = [f'{25000 + 400 * k} pad dpup 100' for k in range(2)]
    ups2 = [f'{28000 + 400 * k} pad dpup 100' for k in range(4)]
    # A after two of the list's automatic refreshes (every 8 s) on page 3: Play or Watch, Watch
    lines = TO_LIST + ups + ['26500 pad a 100'] + ups2 + ['30500 pad a 100', '50000 pad a 100', '51000 pad dpdown 100',
                                                          '51600 pad a 100', '55000 quit']
    code, log = run(build, rom, folder, script(lines), env_extra=lobby)
    vr = own(folder, 'vr_debug.txt')
    assert 'online: page 2 of 3' in vr and 'online: page 3 of 3' in vr, f'More did not page on (exit {code})'
    lists = [r for r in FakeLobby.seen if r.startswith('GET /v1/lobbies?')]
    assert len(lists) >= 4, f'the list was not refreshed on page 3: {lists}'
    assert 'online: watch GAME0033' in log, 'the 33rd game was not watched after the refreshes: ' + ' | '.join(
        l for l in log.splitlines() if 'online: watch' in l or 'online: join' in l)
    assert 'POST /v1/lobbies/GAME0033/joins' in FakeLobby.seen, f'no join asked for it: {FakeLobby.seen}'
    return (f'every open game reachable: More to page 3, kept through {len(lists) - 1} refreshes of the same forty, '
            'its first game (the 33rd) watched')


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('SKIP: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 0
    temp = Path(tempfile.mkdtemp(prefix='gevr-mpfolder-'))
    failed = []

    def check(name, fn, *args):
        try:
            detail = fn(*args)
            print(f'PASS {name}. {detail}', flush=True)
        except AssertionError as e:
            print(f'FAIL {name}. {e}', flush=True)
            failed.append(name)
        finally:
            kill_copies(temp)

    server, lobby = fake_lobby()
    try:
        check('1', filters, build, rom, temp / 'filters', lobby)
        check('2', watch_vr_only, build, rom, temp / 'vronly', lobby)
        check('2b', watch_rules, build, rom, temp / 'watchrules', lobby)
        check('2c', play_or_watch, build, rom, temp / 'playorwatch', lobby)
        check('2d', no_watch_tab, build, rom, temp / 'nowatchtab', lobby)
        check('3', guest_character, build, rom, temp / 'guestchr')
        check('5', favorites, build, rom, temp / 'favorites')
        check('6', long_address, build, rom, temp / 'address')
        check('7', paging, build, rom, temp / 'paging', lobby)
    finally:
        server.shutdown()
    if failed:
        print(f'run folders kept: {temp}')
    else:
        shutil.rmtree(temp, ignore_errors=True)
    print('FAIL' if failed else 'PASS: the Multiplayer folder does the launcher\'s jobs again')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
