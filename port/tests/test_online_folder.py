"""The Multiplayer folder (docs/in-game-launcher.md, src/game/gevr_online.c), played on
the hidden PC build with a player's pad and pointer:

  a. Multiplayer's first page has Online Multiplayer, which opens its pages;
  b. Host a Game, then START: hosting, the pre-match lobby loaded once (the title
     stage, one switch), its screen up (menu 26);
  c. Join with a Code: the code typed as a keyboard types it (lower case, a word
     in one go as a phone's keyboard commits it), Return joins it, upper case;
  d. B (PREVIOUS) goes back to Multiplayer's first page, B again out to the mode
     select;
  e. a match left restarts the game to the folder (gevr_resume.txt "online",
     gevrLeaveMatch): Multiplayer's page, the folder open, no press;
  f. Join by Address: another copy hosting, its address typed, Return: in its
     match, and the address kept among the recent servers;
  g. LAN Games: that copy's game listed (its beacon), A on it: in its match;
  h. Quick Play, then B (Cancel) before the lobby service answers: its late
     answer (host one) is dropped, nothing hosted;
  i. a code's join cancelled the same way: the late JOINED is dropped, no
     connection begun. A fake lobby service here answers 4 s late;
  j. typing a code, a pad's B ends the typing (the pads reach nothing else while
     a box takes text): B again to the main sheet, again out of the folder;
  k. typing a code, PREVIOUS clicked: the typing ends and the sheet goes back;
     B to Multiplayer's first page and out;
  l. a restart for a game (gevr_resume.txt "online ... join:CODE"): the new run
     joins it at the title, the folder open;
  m. another campaign's game in Open Games (Goldfinger 64's, its ROM installed):
     A asks Play or Watch (2026-12-10: no WATCH tab, A asks for any game one may watch),
     Play chooses that campaign and restarts, and the new run joins the game;
  o. Coop Campaign, On This Screen (its first row), START: couch
     co-op's join page; B: the Coop page again; out;
  p. Coop Campaign, Host Online: Host Options, on Co-op; HOST: hosting co-op;
  q. Local Multiplayer: versus's join page; B: Multiplayer's first page; out;
  r. Names: Your Name and Player 2's typed, Return closing each box once (Return is
     the keyboard's A too), both saved, and player 2 joining couch co-op has the name;
  s. Coop Campaign hosted online: the Hosting page at once (the save chosen on the
     way, not the folders again), A on the code copies it (the lobby service's), the
     Players page, START to the party's mission select, its PREVIOUS back to Hosting,
     Stop Hosting: the session ends, the Coop Campaign page again with no restart
     (test_coop_back.py: Back on Hosting, a player in, couch co-op).
  t. Practice: its page (Scenario, Level, Bots, Bot Skill, Weapons, Length, Cheats), Bots
     stepped to 4, Cheats' Turbo mode and No radar on, START: hosted on this machine
     only (nothing to the lobby service), the map loaded once, straight into play, four
     bots, the match's rules No radar, GoldenEye's fast Bond each round; the choices
     saved, the Host page's own (players, bot mode, lobby, rules) untouched; the pause window (START, then A:
     the pause page's OPTIONS) and its Restart match (clicked) load it again into play, and the pad's START
     then pauses again (the
     clicks are not the keyboard playing: no second player); Leave match restarts the
     game onto the Practice page.
  u. one join at a time: a game in Open Games, A on it, then A again, START and A while
     its join waits on the lobby service: one join asked, the others ignored (owner 2026-12-07:
     Watch, Watch, then the game, each began over and none got through). The join has the
     folder meanwhile (the Joining page: the game's name, how it goes, the time, Cancel; owner
     2026-12-09: "it just loads in the background without the user knowing"): A there keeps
     the join, B cancels it and the folder is back on Open Games.
Needs a PC build and the ROM, found as test_split_playtest.py finds them; without
them it skips. Nothing goes online (127.0.0.1, GEVR_TEST_LOOPBACK): the code's
lookup fails, which is not what is checked.
"""
# gevr_run_tests: hosts on the game's port
import http.server
import os
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

from gevr_testcc import folder_pids
from test_boot_straight import TITLE, logs, prepare, run
from test_split_playtest import find_build, find_rom

# the title's START presses to Multiplayer (the mode select's second row): the folder's first
# page (Coop Campaign, Online Multiplayer, Local Multiplayer). Each step waits for the screen it
# acts on (TITLE; pc_testinput.c "wait"): the mode select, then the folder's page
TO_MULTIPLAYER = TITLE + ['14500 wait after menu=6 sched', '16000 mouse 490 780', '16300 mouse 491 781', '17000 pad a 100',
                          '17500 wait multiplayer: folder open']
# Bean's folder puts the mode select's rows where the release does (front.c MODESEL_ROW: 125, 27
# apart, of 330), so Multiplayer is higher up: its row's middle, 158, is 479 thousandths. The last
# row (Achievements) takes every point below its own, GoldenEye's 780 among them.
BEAN_MULTIPLAYER = ('16000 mouse 490 780', '16000 mouse 490 479'), ('16300 mouse 491 781', '16300 mouse 491 480')


def bean_steps(steps):
    """steps through the mode select made for Bean's folder (BEAN_MULTIPLAYER)"""
    swap = dict(BEAN_MULTIPLAYER)
    return [swap.get(s, s) for s in steps]
# the first page's three big rows (front.c frontFolderFirstPageDraw, the mode select's places:
# 0xCC, 0x1C apart, of 330), under the Bond photo; window thousandths
FIRST_X = 452
FIRST = {'coop': 639, 'online': 724, 'local': 809}
# a sub-page's rows: menu0E's places (front.c frontFolderOptionsDraw), under its title from
# 0x79, 0x14 apart; a list longer than eight rows (Online's ten, Practice's nine) sits LIFT
# higher, 0x1B of 330 (front.c FOLDER_LIFT, owner 2026-12-15: all ten on one page). Online's
# fifth to seventh are GE32's Practice, Name and Face
LIFT = 82
MAIN = {'practice': 630 - LIFT, 'name': 691 - LIFT, 'face': 752 - LIFT}
# Online's Host a Game and Join with a Code; the code page's box; Practice's Bots (its fourth
# row, under Mode) and Music (its eighth; Cheats, the ninth, on the same page)
ROW = {'host': 448 - LIFT, 'code': 570 - LIFT, 'box': 388, 'bots': 570 - LIFT, 'music': 814 - LIFT,
       'turbo': 321, 'noradar': 382}   # Cheat Options' third and fourth (front.c, from y 0x35, 0x14 apart)
# then Online Multiplayer (the first page's second row): the pointer there and A; window thousandths.
# The pointer, still pointing, takes the next page's row under it: it goes where the pages
# had it before the first page's rows grew (just over Online's first row, Quick Play, lifted)
PARK = 370 - LIFT
# a sub-page's rows by the pointer (window thousandths, 0x14 apart): eight or fewer from 387; a
# longer page sits LIFT higher and shows ten (front.c FOLDER_LIFT): Practice's nine, FACE's
# nine, Host Options' and the long lists' ten a page
ROWS = [387 + 61 * k for k in range(8)]
LROWS = [387 - LIFT + 61 * k for k in range(10)]
# the games lists' table (front.c frontFolderTableDraw): from LROWS' first, 0x10 apart; the page's
# own rows, the columns' names, then the games
TROWS = [LROWS[0] + round(48.5 * k) for k in range(11)]


# gevr_online.c's sheets (its enum), for a step that waits for its page: the folder logs "folder:
# rows on page N: ..." as a page comes up (and again when its rows change: the first is the page)
SHEET = {'main': 0, 'host': 1, 'list': 2, 'code': 3, 'pick': 7, 'coop': 8, 'names': 9, 'hosting': 10,
         'practice': 12, 'face': 13, 'favorites': 17}


def on_page(at, sheet):
    """a script line: at `at`, wait for the sheet's page (pc_testinput.c "wait")"""
    return f'{at} wait folder: rows on page {SHEET[sheet]}:'


def park(at, y=PARK):
    return [f'{at} mouse 290 {y}', f'{at + 200} mouse 291 {y + 1}']


TO_FOLDER = TO_MULTIPLAYER + [f'18500 mouse {FIRST_X} {FIRST["online"]}', f'18800 mouse {FIRST_X + 1} {FIRST["online"] + 1}',
                              '19500 pad a 100', '19700 wait online: folder open'] + park(19800)


def to_online_row(y, parked, page):
    """Online's row at y (thousandths) chosen, the pad's A at 19500 as TO_FOLDER's; the pointer
    then parked at parked (the first page's old row's place: the next page's row there as before).
    Online's page is waited for before the pointer goes to the row, and the row's page (the sheet
    numbered page, gevr_online.c's enum) before the park: parked before it was up, a slow frame (a
    busy computer, Linux, 2026-12-15) took the A after the pointer had moved, on the row under the
    park (Join with a Code, not Practice). 20400 is still before any test's next step (20500 at
    the earliest)."""
    return TO_MULTIPLAYER + [f'17800 mouse {FIRST_X} {FIRST["online"]}', f'18000 mouse {FIRST_X + 1} {FIRST["online"] + 1}',
                             '18300 pad a 100', '18800 wait online: folder open', f'19000 mouse 290 {y}', f'19200 mouse 291 {y + 1}',
                             '19500 pad a 100', f'20300 wait folder: rows on page {page}:'] + park(20400, parked)


# Practice's, Names' and FACE's pages, through Online (gevr_online.c's sheets 12, 9 and 13)
TO_PRACTICE = to_online_row(MAIN['practice'], 548 - LIFT, 12)   # Practice is lifted too
TO_NAMES = to_online_row(MAIN['name'], 492, 9)
TO_FACE = to_online_row(MAIN['face'], 606, 13)
PREVIOUS = (797, 848)   # the folder's own PREVIOUS tab, bottom right
# Host a Game's page (Host Options, sheet 1), up; HOST: its START. The code's page (3) is waited
# for before its box
TO_HOST_PAGE = TO_FOLDER + [f'21000 mouse 300 {ROW["host"]}', f'21300 mouse 301 {ROW["host"] + 1}', '22000 pad a 100',
                            on_page(22500, 'host')]
HOST = TO_HOST_PAGE + ['23500 pad start 100', '30000 quit']
CODE = TO_FOLDER + [f'21000 mouse 300 {ROW["code"]}', f'21300 mouse 301 {ROW["code"] + 1}', '22000 pad a 100',
                    '22500 wait folder: rows on page 3:', f'23500 mouse 300 {ROW["box"]}', f'23800 mouse 301 {ROW["box"] + 1}', '24500 pad a 100', '25500 text abcd', '25700 text 2345',
                    '26500 key Return 100', '28000 quit']
# B: Multiplayer's first page, B again: out to the mode select
BACK = TO_FOLDER + ['21500 pad b 100', '22500 pad b 100', '24000 quit']
# Coop Campaign's page (sheet 8: On This Screen, Host Online, Open Games, Join with a Code, Your
# Name). The pointer stays where it chose Coop Campaign, now over Your Name: the first row has the band
TO_COOP = TO_MULTIPLAYER + [f'18500 mouse {FIRST_X} {FIRST["coop"]}', f'18800 mouse {FIRST_X + 1} {FIRST["coop"] + 1}', '19500 pad a 100',
                            on_page(19700, 'coop')]
# On This Screen (no tab here: START is A, on the row): couch co-op's join page; B: back on the
# Coop page; B, B: out
COUCH = TO_COOP + ['21000 pad start 100', '23000 pad b 100', '24500 pad b 100', '25500 pad b 100', '27000 quit']
# the mouse, not moved since it chose Coop Campaign: a click is the row it points at (Your Name, the
# fifth), though the band is on the first, where Enter and the pad's A go (COUCH)
CLICKED = TO_COOP + ['21000 click 100', '22000 text Zed', '23000 key Return 100', '24500 quit']
# Host Online, the row under it: Host Options, on Co-op; START (HOST): hosting co-op
COOP_HOST = TO_COOP + ['20300 pad dpdown 100', '20800 pad a 100', on_page(21000, 'host'), '21500 pad start 100', '30000 quit']
# Host Online, an option of its page stepped (saved), and B without hosting: Host a Game's own mode is kept
COOP_BACK = TO_COOP + ['20300 pad dpdown 100', '20800 pad a 100', on_page(21000, 'host'), '21500 pad dpdown 100', '22000 pad dpright 100',
                       '23000 pad b 100', '24500 quit']
# Local Multiplayer: the join page (versus); B: back on Multiplayer's page; B: out
LOCAL = TO_MULTIPLAYER + [f'18500 mouse {FIRST_X} {FIRST["local"]}', f'18800 mouse {FIRST_X + 1} {FIRST["local"] + 1}', '19500 pad a 100',
                          '21000 pad b 100', '22500 pad b 100', '24000 quit']
# Names (Online's Name row, on a flat game its page): Your Name typed (after the name there), Return, the pad
# down to Player 2, A, typed, Return (Return is the keyboard's A: a closed box must not open again); B to
# Online, B to the first page, Coop Campaign, On This Screen, pad 2 joins, START: the party
NAMES = (['0 axis2 leftx 0 1'] + TO_NAMES
         + [f'21000 mouse 300 {ROW["box"]}', f'21300 mouse 301 {ROW["box"] + 1}', '22000 pad a 100',
            '22800 text Bond', '23500 key Return 100', '24500 pad dpdown 100', '25500 pad a 100',
            '26500 text Moneypenny', '27500 key Return 100', '28500 pad b 100', '29000 pad b 100',
            f'29500 mouse {FIRST_X} {FIRST["coop"]}', f'29800 mouse {FIRST_X + 1} {FIRST["coop"] + 1}', '30500 pad a 100', on_page(30700, 'coop'),
            '32000 pad start 100', '34000 pad2 a 100', '36000 pad start 100', '40000 quit'])
# Coop Campaign, Host Online, HOST: the Hosting page (Choose the Mission, Invite, Voice, Settings
# and Friends, Faces, Drop Weapon, Stop Hosting, then the players' table); A on Invite copies the
# link; up past the first line and the START tab to the last, the host's own in the table: A, their page, and back;
# START: the mission select; its PREVIOUS (B): Hosting again, on its first line; down to Stop Hosting, A
HOSTING = COOP_HOST[:-1] + ['22000 wait coop: hosting: folder open', '27000 shot hosting', '27500 pad dpdown 100', '28000 pad a 100', '29000 shot copied',
                            '29400 pad dpup 100', '29800 pad dpup 100', '30200 pad dpup 100', '30800 pad a 100', '32000 shot players', '33000 pad b 100',
                            '34000 pad start 100', '37000 shot missions', '38000 pad b 100', '40000 shot back',
                            *[f'{41000 + 500 * k} pad dpdown 100' for k in range(6)], '44500 pad a 100', '60000 quit']
# Practice (Online's fifth row): the pointer on Bots (the fourth row), right: 4; Music, down
# to Cheats (the ninth): GoldenEye's Cheat Options page, Turbo mode and No radar on, B back to the folder; START plays. In the match: START opens the pause
# window, its Restart match (canvas units, as LEAVE's) is clicked; START again, Leave match... and
# the question's Leave
PRACTICE = TO_PRACTICE + ['21000 shot page', f'21500 mouse 300 {ROW["bots"]}', f'21800 mouse 301 {ROW["bots"] + 1}', '22500 pad dpright 100',
                             '23500 shot bots', f'24000 mouse 300 {ROW["music"]}', f'24300 mouse 301 {ROW["music"] + 1}', '24700 pad dpdown 100', '25000 pad a 100',
                             f'26500 mouse 300 {ROW["turbo"]}', f'26800 mouse 301 {ROW["turbo"] + 1}', '27500 pad a 100',
                             f'28000 mouse 300 {ROW["noradar"]}', f'28300 mouse 301 {ROW["noradar"] + 1}', '29000 pad a 100',
                             '30000 shot cheats', '31000 pad b 100', '32000 shot cheatsback',
                             '33000 pad start 100', '33500 wait round: loaded, into play', '38500 shot match', '39500 pad start 100',
                             '40000 pad a 100', '40300 wait pause face: options',
                             '40500 shot pause', '41000 point 400 880', '41500 point 432 912', '42000 click 80',
                             '42500 wait round: loaded, into play', '48500 pad start 100', '49200 pad a 100',
                             '49500 wait pause face: options', '50000 point 1000 850', '50500 point 1059 893', '51000 click 80', '52500 point 960 515',
                             '52900 point 966 520', '53500 click 80', '68500 quit']
# Online's rows by the pad: Join by Address is the ninth, LAN Games the eighth (after Practice, Name, Face).
# From 22000, 400 ms apart: from 20700, 300 apart, a busy computer (the full suite, 2026-12-15) had the
# Online page up after the first two, and the A landed two rows short (Hide Button Reload)
DOWN = [f'{22000 + 400 * k} pad dpdown 100' for k in range(7)]
ADDRESS = TO_FOLDER + DOWN + ['24800 pad dpdown 100', '25800 pad a 100', '27000 pad a 100', '28000 text 127.0.0.1',
                              '28500 key Return 100', '42000 quit']
# LAN Games: the first game is under the Hide Button Reload row (a flat game's one filter row)
LAN = TO_FOLDER + DOWN + ['25200 pad a 100', '30000 shot lan', '30300 pad dpdown 100', '30800 pad a 100', '31600 pad a 100', '42000 quit']
JOINED = 'net: Connected! Assigned local slot'
# Quick Play (the main sheet's first row) and B at once: Cancel; a code's Return, then B
# twice (the code's sheet, then Cancel on the main one)
TYPING = CODE[:CODE.index('25500 text abcd') + 1]
TYPED_B = TYPING + ['26500 pad b 100', '27500 pad b 100', '28500 pad b 100', '29500 pad b 100', '31000 quit']
TYPED_CLICK = TYPING + [f'26300 mouse {PREVIOUS[0]} {PREVIOUS[1]}', f'26600 mouse {PREVIOUS[0] + 1} {PREVIOUS[1] + 1}', '27000 click 100', '28500 pad b 100', '29500 pad b 100', '31000 quit']
QUICK_CANCEL = TO_FOLDER + ['21000 pad a 100', '22000 pad b 100', '32000 quit']
CODE_CANCEL = CODE[:-1] + ['27500 pad b 100', '28200 pad b 100', '36000 quit']
# the hosted lobby's PREVIOUS clicked, then Leave, the first line of the page that asks: the
# pointer moved there first as a hand would
LEAVE = HOST[:-1] + ['24000 wait after menu=26 sched', f'26000 mouse {PREVIOUS[0]} {PREVIOUS[1]}', f'26500 mouse {PREVIOUS[0] + 1} {PREVIOUS[1] + 1}',
                     '27000 click 80', '28500 shot asked', f'29000 mouse 300 {ROWS[0]}', f'29400 mouse 301 {ROWS[0] + 1}', '30000 click 80', '45000 quit']


class SlowLobby(http.server.BaseHTTPRequestHandler):
    """the lobby service, answering Quick Play and a join 4 s late (the service's queue
    answers them before a cancel's stop)"""

    def reply(self, body):
        data = body.encode()
        self.send_response(200)
        self.send_header('Content-Type', 'application/json')
        self.send_header('Content-Length', str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    LOBBIES = '[]'   # the open games the list gets (JSON)

    def do_GET(self):
        SlowLobby.seen.append(f'{self.command} {self.path}')
        self.reply('{"lobbies":%s}' % SlowLobby.LOBBIES)

    seen = []   # "METHOD path", every request

    def do_POST(self):
        SlowLobby.seen.append(f'{self.command} {self.path}')
        self.rfile.read(int(self.headers.get('Content-Length') or 0))
        if self.path.endswith('/quickplay'):
            time.sleep(4)
            self.reply('{"action":"host"}')
        elif self.path.endswith('/joins'):
            time.sleep(4)
            self.reply('{"id":"j1","joinToken":"t1"}')
        elif self.path.rstrip('/').endswith('/v1/lobbies'):
            self.reply('{"code":"HOST4321","ownerToken":"o1"}')   # a game hosted: its code
        else:
            self.reply('{}')

    do_PUT = do_POST
    do_DELETE = do_GET

    def log_message(self, *args):
        pass


class QuietServer(http.server.ThreadingHTTPServer):
    def handle_error(self, request, client_address):
        pass   # a copy quitting while its request waits: nothing to report


def slow_lobby():
    server = QuietServer(('127.0.0.1', 0), SlowLobby)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    return server, {'GEVR_LOBBY_URL': f'http://127.0.0.1:{server.server_address[1]}/v1/lobbies'}


def with_host(build, rom, folder, client):
    """client's run while another copy hosts a deathmatch (the net hook, as the Host button)"""
    cmd, env, flags = prepare(build, rom, folder / 'host', '0 axis leftx 0 1\n70000 quit\n',
                              {'gevr_net.txt': 'host deathmatch\n'})
    with open(folder / 'host' / 'out.txt', 'wb') as out:
        host = subprocess.Popen(cmd, cwd=folder / 'host', env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags)
        try:
            code, log = run(build, rom, folder / 'client', script(client))
        finally:
            host.kill()
            host.wait()
    return code, log, logs(folder / 'host')


def script(lines):
    return '\n'.join(lines) + '\n'


def find_gf():
    for p in (os.environ.get('GEVR_GF_ROM'),
              Path(os.environ.get('USERPROFILE', '~')) / 'Documents/other_projects/goldfinger64/goldfinger64.z64'):
        if p and Path(p).is_file():
            return Path(p)
    return None


# Open Games (the main sheet's third row), then the first game (below Servers and Hide Button Reload) and A
OTHER = TO_FOLDER + ['21000 pad dpdown 100', '21500 pad dpdown 100', '22300 pad a 100', '22800 wait folder: rows on page 2:', '25000 pad dpdown 100',
                     '25500 pad dpdown 100', '26000 pad a 100', '27000 pad a 100', '45000 quit']   # A; Play


def kill_copies(folder):
    """a restarted copy outlives the run that started it: ended here"""
    if os.name != 'nt':
        for pid in folder_pids(folder):
            try:
                os.kill(pid, signal.SIGKILL)
            except OSError:
                pass   # gone already
        return
    subprocess.run(['powershell', '-NoProfile', '-Command',
                    f"Get-CimInstance Win32_Process | Where-Object {{ $_.ExecutablePath -like '{folder}\\*' }} | "
                    "ForEach-Object { Stop-Process -Id $_.ProcessId -Force }"], capture_output=True)


def leave_clicked(build, rom, folder):
    """n. the lobby's PREVIOUS and Leave, clicked: the goodbye, then the restart that
    opens the folder again (gevrLeaveMatch)"""
    try:
        code, first = run(build, rom, folder, script(LEAVE))
        assert 'online: host' in first, f'not hosting (exit {code})'
        assert 'resume: the next run opens online' in first, 'Leave match was not clicked through'
        end = time.time() + 60
        while time.time() < end and logs(folder).count('online: folder open') < 2:
            time.sleep(1)
        later = logs(folder)
        assert 'resume: restarted to online' in later, 'no restart to the folder'
        assert later.count('online: folder open') >= 2, 'the new run did not open the folder'
    finally:
        kill_copies(folder)
    return "the lobby's PREVIOUS and Leave, clicked: the match left, the folder again"


def hosting(build, rom, folder, lobby):
    """s. co-op hosted from the folder: the Hosting page, the code copied, START to the
    missions and back, Stop Hosting"""
    clip = Path(folder) / 'clipboard.txt'
    try:
        code, log = run(build, rom, folder, script(HOSTING), env_extra=dict(lobby, GEVR_TEST_CLIPBOARD=str(clip)))
        vr = (Path(folder) / 'vr_debug.txt').read_text(errors='replace')
        assert 'online: host (mode 1)' in vr, f'not hosting (exit {code})'
        assert vr.count('coop: hosting: folder open') == 2, 'the Hosting page, then again from the missions: ' \
            f'{vr.count("coop: hosting: folder open")} time(s)'
        # the invite link, as v0.5.34's Copy Invite Link: a friend's click joins (the web page's ?join=)
        link = 'https://play.goldeneyevr.com/?join=HOST4321'
        assert f'coop: invite link {link} copied' in vr and clip.exists() and clip.read_text() == link, \
            'the invite link not copied: ' + (clip.read_text() if clip.exists() else 'nothing')
        assert 'coop: to the missions' in vr and 'after menu=7' in log, 'START did not reach the mission select'
        assert 'coop: stop hosting (0 joined)' in vr and 'coop: the party ended from its menus' in log, 'Stop Hosting did not end it'
        assert 'coop: folder open' in vr[vr.find('coop: stop hosting'):], 'Stop Hosting did not go back to the Coop page'
        assert 'resume: the next run opens online' not in log, 'Stop Hosting restarted the game'
    finally:
        kill_copies(folder)
    return 'co-op hosted: the Hosting page, the code copied, the missions and back, Stop Hosting'


def invincible_each_round(folder, stop):
    """gevr_cheat.txt's invincible, written as each round comes into play: a bot's kill
    closes the pause window (mpmenu.c, GoldenEye's own: a dead player's menu goes off), and
    on a busy computer (the full suite, 2026-12-17) one landed between Leave match... and the
    question's Leave, whose click then went to the game as a shot"""
    rounds = 0
    while not stop.wait(0.5):
        path = folder / 'gevr.log'
        n = path.read_text(errors='replace').count('round: loaded, into play') if path.exists() else 0
        if n > rounds:
            rounds = n
            (folder / 'gevr_cheat.txt').write_text('invincible\n')


def practice(build, rom, folder, lobby):
    """t. Practice: the page, Bots stepped, Cheats on, START: against four bots, straight into play"""
    SlowLobby.seen.clear()
    # the Host page's own choices, which Practice must leave alone
    ini = '[VR]\nFrameRate=60\nMpMaxPlayers=6\nMpBotMode=1\nMpBotCount=3\nMpLobby=1\n'
    stop = threading.Event()
    guard = threading.Thread(target=invincible_each_round, args=(folder, stop), daemon=True)
    try:
        guard.start()
        try:
            code, log = run(build, rom, folder, script(PRACTICE), {'goldeneye-vr.ini': ini}, env_extra=lobby)
        finally:
            stop.set()
            guard.join()
        # bondview2.c deletes the file once it has turned the cheat on
        assert not (folder / 'gevr_cheat.txt').exists(), 'the invincible cheat was never read'
        vr = (folder / 'vr_debug.txt').read_text(errors='replace') if (folder / 'vr_debug.txt').exists() else ''
        assert 'practice: start' in vr, f'Practice START not reached (exit {code})'
        assert re.search(r'practice: [^,]+, [^,]+, 4 bot\(s\)', log), 'not four bots: ' + ' | '.join(
            l for l in log.splitlines() if 'practice:' in l or 'bots:' in l)
        assert 'bots: 4 of 4' in log, 'the bots were not seated'
        assert not any(r.startswith('POST /v1/lobbies') for r in SlowLobby.seen), f'listed: {SlowLobby.seen}'
        # the game's own log (logs() runs three files together): the first load and Restart match's,
        # each into play. Leave match restarts the game (to online), and the new run moves gevr.log
        # to gevr.prev.log as it starts: once it has (a busy computer, 2026-12-14, Linux), the
        # match is in gevr.prev.log and gevr.log is the new run's few lines. The folder is this
        # test's own, so a gevr.prev.log is that restart's: both, in order.
        lines = []
        for name in ('gevr.prev.log', 'gevr.log'):
            path = folder / name
            lines += path.read_text(errors='replace').splitlines() if path.exists() else []
        launched = next((i for i, l in enumerate(lines) if 'Match launched' in l), None)
        assert launched is not None, 'no match launched'
        own = '\n'.join(lines[launched:])
        switches = [l.split('switching to ')[1].strip() for l in lines[launched:] if 'stage: switching to' in l]
        assert len(switches) == 2 and '90' not in switches, f'not the map, then Restart match\'s: {switches}'
        assert own.count('round: loaded, into play (5 players)') == 2, 'not straight into play, both times'
        assert own.count('practice: the next round') == 1, 'Restart match did not restart it'
        ini = (folder / 'goldeneye-vr.ini').read_text(errors='replace')
        for key in ('MpBotCount=4', 'MpMaxPlayers=6', 'MpBotMode=1', 'MpLobby=1', 'MpFunFlags=0',
                    'PracticeCheats=272'):   # its own Cheats (Turbo mode 0x100, No radar 0x10), the host's rules kept
            assert re.search(rf'^{key}$', ini, re.M), f'{key} not in the ini'
        # the Cheats page's Turbo mode and No radar: the match's rules, GoldenEye's fast Bond each round
        assert 'practice: Turbo Mode On' in vr and 'practice: No Radar On' in vr, 'the Cheats were not toggled'
        assert re.search(r'practice: .*, rules 0x10, Turbo mode', own), 'the Cheats were not played: ' + ' | '.join(
            l for l in own.splitlines() if 'practice:' in l)
        assert own.count('practice: turbo mode on') == 2, 'Turbo mode not on in both rounds'
        assert 'resume: the next run opens online' in log, 'Leave match was not clicked through'
        end = time.time() + 60
        while time.time() < end and 'practice: folder open' not in logs(folder):
            time.sleep(1)
        assert 'practice: folder open' in logs(folder), 'the new run did not open the Practice page'
    finally:
        kill_copies(folder)
    return ('Practice: four bots, hosted here only, into play; Cheats played (Turbo mode, No radar); Restart match; '
            'saved; Leave: its page again')


def other_campaign(build, rom, gf, folder, lobby):
    """m. Goldfinger 64's party in GoldenEye's Open Games, its ROM installed: A chooses that
    campaign and restarts; the new run (the PC's own restart) boots it and joins the party"""
    SlowLobby.LOBBIES = ('[{"code":"GFPARTY1","name":"Gold Party","stage":0,"weapons":0,"players":1,'
                         '"maxPlayers":4,"phase":"waiting","campaign":1}]')
    SlowLobby.seen.clear()
    folder.mkdir(parents=True)
    (folder / 'data').mkdir()
    shutil.copy2(gf, folder / 'data' / 'goldfinger64.z64')   # data/, which the loader reads too (gevrCampaignRomFile)
    try:
        code, first = run(build, rom, folder, script(OTHER), env_extra=lobby)
        assert 'online: join GFPARTY1 in Goldfinger 64: restarting into it' in first, f'no restart (exit {code})'
        end = time.time() + 90
        while time.time() < end and 'POST /v1/lobbies/GFPARTY1/joins' not in SlowLobby.seen:
            time.sleep(1)
        later = logs(folder)
        assert 'resume: restarted to online, to join:GFPARTY1' in later, 'the new run did not take the join'
        assert 'POST /v1/lobbies/GFPARTY1/joins' in SlowLobby.seen, 'the new run asked no join'
        assert 'Campaign=1' in (folder / 'goldeneye-vr.ini').read_text(), 'the campaign was not chosen'
    finally:
        kill_copies(folder)
        SlowLobby.LOBBIES = '[]'
    return "another campaign's game: A restarts into it, the new run joins it"


# Open Games, the first game (as OTHER), A; again A, START and A while its join waits 4 s;
# the Joining page shot; B cancels; the folder shot again
TWICE = TO_FOLDER + ['21000 pad dpdown 100', '21500 pad dpdown 100', '22300 pad a 100', '22800 wait folder: rows on page 2:',
                     '25000 pad dpdown 100',
                     '25500 pad dpdown 100', '26000 pad a 100', '27000 pad a 100', '27600 pad start 100',
                     '28200 pad a 100', '29500 shot joining', '30500 pad b 100', '32000 shot cancelled', '34000 quit']


def join_twice(build, rom, folder, lobby):
    """u. a second Join, Watch or A while a join is under way: ignored, the first one stands"""
    SlowLobby.LOBBIES = ('[{"code":"ONCE2345","name":"One Game","stage":0,"weapons":0,"players":1,'
                         '"maxPlayers":4,"phase":"waiting","campaign":0,"spectators":true}]')
    SlowLobby.seen.clear()
    try:
        code, log = run(build, rom, folder, script(TWICE), env_extra=lobby)
        asked = [r for r in SlowLobby.seen if r.startswith('POST /v1/lobbies/ONCE2345/joins')]
        assert 'online: join ONCE2345' in log, f'no join (exit {code})'
        assert len(asked) == 1, f'{len(asked)} joins asked: {asked}'
        assert 'online: join page up (from page 2)' in log, 'no Joining page while the join went on'
        assert 'online: A on the join page ignored: a join is under way' in log, 'A on the Joining page was not turned away'
        up = log.index('online: join page up')
        down = log.find('online: join page down', up)
        assert down > up, 'the Joining page never went (B did not cancel the join)'
        assert 'online: join ONCE2345' not in log[up:], 'a second join began'
        for name in ('joining', 'cancelled'):
            assert (folder / 'shots' / f'{name}.bmp').exists(), f'no {name} shot'
    finally:
        SlowLobby.LOBBIES = '[]'
    return ('one join at a time: A, START and A again during a join are ignored; the Joining page '
            'meanwhile, B cancels it back to Open Games')


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('SKIP: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 0
    temp = Path(tempfile.mkdtemp(prefix='gevr-online-folder-'))
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    code, log = run(build, rom, temp / 'host', script(HOST))
    check('a. Online opens the folder', 'online: folder open' in log, f'exit {code}')
    # gevr.log alone (its lines are in out.txt too): each load counted once, two loads twice
    gevrlog = temp / 'host' / 'gevr.log'
    lines = gevrlog.read_text(errors='replace').splitlines() if gevrlog.exists() else []
    hosted = next((i for i, l in enumerate(lines) if 'Match launched' in l), None)
    switches = [l.split('switching to ')[1].strip() for l in lines[hosted or 0:] if 'stage: switching to' in l]
    check('b. Host a Game, START: hosting', hosted is not None and 'online: host' in log)
    check('b. the lobby loads once', switches == ['90'], f'switches after hosting: {", ".join(switches) or "none"}')
    check('b. the lobby\'s screen is up', 'after menu=26' in log)
    try:
        check('n. ' + leave_clicked(build, rom, temp / 'leave'), True)
    except AssertionError as e:
        check(f'n. {e}', False)
    server, lobby = slow_lobby()
    try:
        code, log = run(build, rom, temp / 'code', script(CODE), env_extra=lobby)
    finally:
        server.shutdown()
    check('c. the typed code, Return: the lobby service asked to join it, upper case',
          'online: join ABCD2345' in log and 'POST /v1/lobbies/ABCD2345/joins' in SlowLobby.seen, f'exit {code}')
    def own(folder, name):
        """one log file's lines (logs() runs three together, so a line can be there twice)"""
        p = folder / name
        return p.read_text(errors='replace') if p.exists() else ''

    # the mode select is entered once on the way in (gevr.log's menu-pump), again on the way out
    code, log = run(build, rom, temp / 'back', script(BACK))
    check('d. B: Multiplayer\'s first page; B again leaves the folder',
          own(temp / 'back', 'vr_debug.txt').count('online: folder closed') == 1
          and own(temp / 'back', 'gevr.log').count('after menu=6 ') == 2 and 'Match launched' not in log, f'exit {code}')
    code, log = run(build, rom, temp / 'couch', script(COUCH))
    vr = own(temp / 'couch', 'vr_debug.txt')
    check('o. Coop Campaign, On This Screen: couch co-op\'s join page; B: the Coop page again; out',
          'coop: this screen' in vr and 'input: join page open' in log and vr.count('coop: folder open') == 1
          and own(temp / 'couch', 'gevr.log').count('after menu=6 ') == 2, f'exit {code}')
    code, log = run(build, rom, temp / 'clicked', script(CLICKED))
    check('o. a click with the mouse unmoved is the row it points at, not the lit one',
          re.search(r'folder: rows on page 8: .*Your Name: [^;]*Zed', log) and 'input: join page open' not in log,
          f'exit {code}; {re.findall(r"folder: rows on page 8: (.*)", log)[-1:]}')
    code, log = run(build, rom, temp / 'coophost', script(COOP_HOST))
    check('p. Coop Campaign, Host Online: Host Options on Co-op, HOST: hosting co-op',
          'folder: rows on page 1: Mode: Co-op;' in log and 'online: host (mode 1)' in log and 'Match launched' in log, f'exit {code}')
    code, back = run(build, rom, temp / 'coopback', script(COOP_BACK), {'goldeneye-vr.ini': '[VR]\nFrameRate=60\nMpMode=2\n'})
    kept = re.findall(r'^MpMode=(\d)', own(temp / 'coopback', 'goldeneye-vr.ini'), re.M)
    check('p. Host Online left without hosting: Host a Game keeps its own mode', 'folder: rows on page 1: Mode: Co-op;' in back and kept == ['2'],
          f'exit {code}; {kept}')
    rows = re.findall(r'folder: rows on page 8: (.*)', log)
    check('p. the Coop Campaign page: each row goes where it says, no switch between two pages (#443)',
          rows and re.match(r'On This Screen; Host Online; Open Games; Join with a Code; Your Name: [^;]*$', rows[0])
          and 'folder: tab none on page 8' in log, str(rows[:2]))
    code, log = run(build, rom, temp / 'local', script(LOCAL))
    vr = own(temp / 'local', 'vr_debug.txt')
    check('q. Local Multiplayer: the join page; B: Multiplayer\'s page; B: out',
          'multiplayer: local' in vr and 'input: join page open' in log and vr.count('multiplayer: folder open') == 2
          and own(temp / 'local', 'gevr.log').count('after menu=6 ') == 2, f'exit {code}')
    code, log = run(build, rom, temp / 'names', script(NAMES))
    vr = own(temp / 'names', 'vr_debug.txt')
    ini = temp / 'names' / 'goldeneye-vr.ini'
    ini = ini.read_text(errors='replace') if ini.exists() else ''
    check('r. Names: Your Name and Player 2 typed, each Return closes its box once; saved; player 2 '
          'joins couch co-op with the name',
          vr.count('names: you are "') == 1 and 'Bond"' in vr and vr.count('names: player 2 is "Moneypenny"') == 1
          and re.search(r'^PlayerName=.*Bond$', ini, re.M) and 'Guest2Name=Moneypenny' in ini
          and "local guest 'Moneypenny'" in log, f'exit {code}')
    code, log = run(build, rom, temp / 'resume', '9000 quit\n', {'gevr_resume.txt': f'online {int(time.time())}\n'})
    check('e. a restart to "online": the folder on Multiplayer\'s page',
          'resume: restarted to online' in log and 'online: folder open' in log and 'after menu=14' in log
          and 'after menu=6' not in log and 'launcher: open' not in log, f'exit {code}')
    code, log, hostlog = with_host(build, rom, temp / 'address', ADDRESS)
    check('f. Join by Address: in the hosting copy\'s match',
          'nethook: host' in hostlog and 'online: join address 127.0.0.1' in log and JOINED in log, f'exit {code}')
    ini = temp / 'address' / 'client' / 'goldeneye-vr.ini'
    check('f. the address is a recent server', 'MpCustomServers=127.0.0.1' in (ini.read_text() if ini.exists() else ''))
    code, log, hostlog = with_host(build, rom, temp / 'lan', LAN)
    check('g. LAN Games: the hosting copy listed, A joins it', 'online: join LAN game' in log and JOINED in log, f'exit {code}')
    # its ping is measured (net_discovery.c), and has the table's last column
    ping = re.search(r'lan: .* answers in (\d+) ms', log)
    check('g. LAN Games: the hosting copy\'s ping', ping and int(ping.group(1)) < 1000 and re.search(r'columns at(?: \d+){6} to', log),
          ping.group(0) if ping else 'no answer')
    for name, lines in (("j. typing, a pad's B: out of the box, then the sheet, then the folder", TYPED_B),
                        ('k. typing, PREVIOUS clicked: out of the box and back a sheet; B out of the folder', TYPED_CLICK)):
        code, log = run(build, rom, temp / name[0], script(lines))
        check(name, 'online: folder closed' in log and 'online: join' not in log, f'exit {code}')
    server, lobby = slow_lobby()
    try:
        code, log = run(build, rom, temp / 'quickcancel', script(QUICK_CANCEL), env_extra=lobby)
        check('h. Quick Play cancelled: the late answer dropped, nothing hosted',
              'Quick Play was cancelled' in log and 'Match launched' not in log, f'exit {code}')
        code, log = run(build, rom, temp / 'codecancel', script(CODE_CANCEL), env_extra=lobby)
        check("i. a code's join cancelled: the late JOINED dropped",
              'online: join ABCD2345' in log and 'the join was cancelled' in log and 'into the match' not in log,
              f'exit {code}')
        # l. a restart that was for a game: the new run joins it at the title, the folder open
        SlowLobby.seen.clear()
        code, log = run(build, rom, temp / 'resumejoin', '12000 quit\n', {'gevr_resume.txt': f'online {int(time.time())} join:ABCD2345\n'},
                        env_extra=lobby)
        check('l. a restart to "online, join:CODE": the game joined at the title',
              'resume: restarted to online, to join:ABCD2345' in log and 'online: join ABCD2345' in log
              and 'POST /v1/lobbies/ABCD2345/joins' in SlowLobby.seen and 'online: folder open' in log, f'exit {code}')
        check('s. ' + hosting(build, rom, temp / 'hosting', lobby), True)
    except AssertionError as e:
        check(f's. {e}', False)
    try:
        check('t. ' + practice(build, rom, temp / 'practice', lobby), True)
    except AssertionError as e:
        check(f't. {e}', False)
    try:
        check('u. ' + join_twice(build, rom, temp / 'jointwice', lobby), True)
    except AssertionError as e:
        check(f'u. {e}', False)
    try:
        gf = find_gf()
        if gf:
            check('m. ' + other_campaign(build, rom, gf, temp / 'othercampaign', lobby), True)
        else:
            print('SKIP m. no Goldfinger 64 ROM (GEVR_GF_ROM)')
    except AssertionError as e:
        check(f'm. {e}', False)
    finally:
        server.shutdown()
    if failed:
        print(f'run folders kept: {temp}')
    else:
        shutil.rmtree(temp, ignore_errors=True)
    print('FAIL' if failed else 'PASS: the Online folder hosts into the lobby, joins a typed code, an address and a LAN game, '
          'and a match left comes back to it')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
