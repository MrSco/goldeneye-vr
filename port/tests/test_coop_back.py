"""Back out of a co-op party's menus (owner 2026-12-20, the Quest and the PC playing
co-op): "once you hit start or host a game ... if you hit back ... it goes all the way
back to the file menu", and a folder chosen there was the Hosting page again, so there
was no way back to Solo or Multiplayer. Played on the hidden PC build with a pad:

  a. Coop Campaign hosted online, its Hosting page, B: the hosting stops (the session
     torn down, no restart, no folders), the Coop Campaign page is up again; HOST there
     hosts again (the Hosting page again); its Stop Hosting row: the same; then B, B out
     to the mode select, and Solo's mission select with no session;
  b. couch co-op (Coop Campaign on This Screen, START, a second pad joins, START): the
     party's mission select, B: the party ends, the Coop Campaign page again (not the
     folders); START, the second pad, START: the party again;
  c. a second copy joined to the hosted game: B on Hosting asks "Stop Hosting?", B there
     keeps hosting (the other copy still in); B again and Stop Hosting: the hosting
     stops, back on the Coop page, and the other copy hears the host go and plays on
     as the party's host (host migration, as v0.6.4's Stop Hosting gave it), alive;
  d. the class: no copy above logged "menu: to the folders with a co-op party live"
     (front.c frontChangeMenu), and in the source every way into the folders
     (frontChangeMenu(MENU_FILE_SELECT...)) is on a screen a party never reaches.

Each run's shots are in its folder's shots/, kept on a failure or with GEVR_KEEP_RUNS (a folder:
the runs are made there, outside the test runner's temporary folder, which it deletes).
Needs a PC build and the ROM, found as test_split_playtest.py finds them.
"""
# gevr_run_tests: hosts on the game's port
# gevr_run_tests: timeout 900
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from test_boot_straight import logs, prepare, run
from test_online_folder import COOP_HOST, FIRST, FIRST_X, TO_MULTIPLAYER, kill_copies, script
from test_split_playtest import find_build, find_rom

ROOT = Path(__file__).resolve().parents[2]
CLASS_ERROR = 'menu: to the folders with a co-op party live'
ENDED = 'coop: the party ended from its menus'
COUCH_ENDED = 'coop: the couch party ended from its menus'
RESTART = 'resume: the next run opens online'
SESSION_WORDS = ('Registering online lobby...', 'Lobby online')   # vr_menus.cpp's, while hosting
# the mode select's Solo row (front.c MODESEL_ROW(0), above Multiplayer's 780: 0x20 of 330)
SOLO = (490, 683)

# a. hosted, B on Hosting; HOST again; Stop Hosting (Code, Players, Voice, Choose the Mission,
# Stop Hosting: four down); B, B to the mode select; Solo
HOSTED = COOP_HOST[:-1] + [
    '22000 wait coop: hosting: folder open', '24000 shot hosting', '24500 pad b 100',
    '25000 wait coop: folder open', '26500 shot back', '27500 pad start 100',
    '28000 wait coop: hosting: folder open', '30000 pad dpdown 100', '30500 pad dpdown 100',
    '31000 pad dpdown 100', '31500 pad dpdown 100', '32000 shot stoprow', '32500 pad a 100',
    '33000 wait coop: folder open', '34500 shot stopped', '35500 pad b 100', '36500 pad b 100',
    '37000 wait after menu=6 sched', f'38500 mouse {SOLO[0]} {SOLO[1]}', f'38800 mouse {SOLO[0] + 1} {SOLO[1] + 1}',
    '39500 pad a 100', '40000 wait after menu=7 sched', '42000 shot solo', '43000 quit']

# b. couch co-op: This Screen (the test pad and the keyboard: two devices), START: the join
# page, pad 2 joins, START: the party's mission select; B; again
COUCH = TO_MULTIPLAYER + [
    f'18500 mouse {FIRST_X} {FIRST["coop"]}', f'18800 mouse {FIRST_X + 1} {FIRST["coop"] + 1}', '19500 pad a 100',
    '20000 wait folder: rows on page 8:', '21000 pad start 100', '21500 wait input: join page open', '23000 pad2 a 100',
    '24500 pad start 100', '25000 wait after menu=7 sched', '27000 shot missions', '27500 pad b 100',
    '28000 wait coop: folder open', '29500 shot back', '30500 pad start 100', '31000 wait input: join page open',
    '32500 pad2 a 100', '34000 pad start 100', '34500 wait after menu=7 sched', '36500 shot again', '37500 quit']

# c. the host: Hosting up, the other copy in (its slot assigned), B: asked; B keeps; B, up
# to Stop Hosting, A
JOINED = COOP_HOST[:-1] + [
    '22000 wait coop: hosting: folder open', '23000 wait Assigned player', '25000 shot hosting', '25500 pad b 100',
    '26000 wait coop: stop hosting?', '27500 shot ask', '28000 pad b 100', '29500 shot kept', '30500 pad b 100',
    '31000 wait coop: stop hosting?', '32000 pad dpup 100', '33000 shot askstop', '33500 pad a 100',
    '34000 wait coop: folder open', '36000 shot stopped', '52000 quit']


def gevr_log(folder):
    p = Path(folder) / 'gevr.log'
    return p.read_text(errors='replace') if p.exists() else ''


def vr_debug(folder):
    p = Path(folder) / 'vr_debug.txt'
    return p.read_text(errors='replace') if p.exists() else ''


def shots(folder, names):
    missing = [n for n in names if not (Path(folder) / 'shots' / f'{n}.bmp').exists()]
    assert not missing, f'no shots {missing}'


def after(text, mark, start=0):
    """text from the first mark at or after start (empty when none)"""
    i = text.find(mark, start)
    return text[i:] if i >= 0 else ''


def hosted(build, rom, folder):
    """a. Back and Stop Hosting on a lone host's Hosting page"""
    try:
        code, log = run(build, rom, folder, script(HOSTED))
        vr, glog = vr_debug(folder), gevr_log(folder)
        assert vr.count('online: host (mode 1)') == 2, f'not hosted twice (exit {code}): {vr.count("online: host (mode 1)")}'
        assert vr.count('coop: hosting: folder open') == 2, 'the Hosting page, then again after HOST'
        assert 'coop: stop hosting (0 joined)' in vr, 'B on Hosting did not stop the hosting'
        assert vr.count('coop: stop hosting (0 joined)') == 2, 'Stop Hosting did not stop it the second time'
        assert 'coop: stop hosting?' not in vr, 'asked with nobody joined'
        # the Coop page after each stop (the way in, from the first page, says nothing)
        assert vr.count('coop: folder open') == 2, f'the Coop page not up after each stop: {vr.count("coop: folder open")}'
        assert glog.count(ENDED) == 2, f'the session not ended from the menus each time: {glog.count(ENDED)}'
        # the Coop page's line is not the ended session's (a restart had cleared it)
        for part in vr.split('coop: stop hosting (')[1:]:
            info = re.search(r'folder: info "([^"]*)"', part)
            assert info and info.group(1) not in SESSION_WORDS, f'the Coop page says the ended session\'s "{info and info.group(1)}"'
        assert RESTART not in log, 'a restart (Leave match\'s) instead of the menus going on'
        # between each end and the next hosting (or the run's end): the network down, never the folders
        lines = glog.splitlines()
        ends = [i for i, line in enumerate(lines) if ENDED in line]
        assert all(any('net: Disconnected and reset network state' in l for l in lines[i - 3:i]) for i in ends), \
            'the network not torn down as the party ended'
        first = after(glog, ENDED)
        between = first[:first.find('Match launched')] if 'Match launched' in first else first
        assert 'after menu=5 ' not in between, 'the folders after B on Hosting'
        last = after(glog, ENDED, glog.find(ENDED) + 1)
        assert 'after menu=5 ' not in last, 'the folders after Stop Hosting'
        # then out to the mode select and Solo's missions, no party
        assert 'after menu=6 ' in last and 'after menu=7 ' in last, 'not out to the mode select and Solo'
        assert CLASS_ERROR not in log, 'a route to the folders with the party live'
        shots(folder, ('hosting', 'back', 'stoprow', 'stopped', 'solo'))
    finally:
        kill_copies(folder)
    return 'hosted co-op: B and Stop Hosting stop it, the Coop page again, HOST again, then Solo'


def couch(build, rom, folder):
    """b. couch co-op's mission select, B"""
    code, log = run(build, rom, folder, script(COUCH))
    vr, glog = vr_debug(folder), gevr_log(folder)
    assert 'coop: this screen' in vr, f'not couch co-op (exit {code})'
    assert glog.count('after menu=7 ') == 2, f'the party\'s mission select not reached twice: {glog.count("after menu=7 ")}'
    assert COUCH_ENDED in glog, 'B on the party\'s mission select did not end the party from the menus'
    rest = after(glog, COUCH_ENDED)
    assert 'after menu=5 ' not in rest, 'the folders after B on the party\'s mission select'
    # (the way in, from the first page, says nothing)
    assert vr.count('coop: folder open') == 1, f'the Coop page not up again: {vr.count("coop: folder open")}'
    assert CLASS_ERROR not in log, 'a route to the folders with the party live'
    shots(folder, ('missions', 'back', 'again'))
    return 'couch co-op: B on its mission select ends the party, the Coop page again, and START plays again'


def joined(build, rom, folder):
    """c. a second copy in the hosted game: asked, kept, stopped; the other copy lives on"""
    host_dir, client_dir = Path(folder) / 'host', Path(folder) / 'client'
    cmd, env, flags = prepare(build, rom, host_dir, script(JOINED))
    ccmd, cenv, cflags = prepare(build, rom, client_dir, '0 axis leftx 0 1\n120000 quit\n',
                                 {'goldeneye-vr.ini': '[VR]\nFrameRate=60\nPlayerName=Client Agent\n'})
    client = None
    with open(host_dir / 'out.txt', 'wb') as out, open(client_dir / 'out.txt', 'wb') as cout:
        host = subprocess.Popen(cmd, cwd=host_dir, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags)
        try:
            end = time.time() + 60
            while time.time() < end and 'coop: hosting: folder open' not in vr_debug(host_dir) and host.poll() is None:
                time.sleep(0.5)
            assert 'coop: hosting: folder open' in vr_debug(host_dir), 'the host never reached its Hosting page'
            client = subprocess.Popen(ccmd, cwd=client_dir, env=cenv, stdout=cout, stderr=subprocess.STDOUT, creationflags=cflags)
            (client_dir / 'gevr_net.txt').write_text('join 127.0.0.1\n')
            end = time.time() + 60
            while time.time() < end and 'coop: folder open' not in vr_debug(host_dir) and host.poll() is None:
                time.sleep(0.5)
            # the other copy, a while after the host went: its screen, then it quits
            time.sleep(8)
            if client.poll() is None:
                (client_dir / 'gevr_script.txt').write_text('0 shot client_after\n')
                end = time.time() + 15
                while time.time() < end and not (client_dir / 'shots' / 'client_after.bmp').exists():
                    time.sleep(0.5)
            client_alive = client.poll() is None
            if client_alive:
                (client_dir / 'gevr_script.txt').write_text('0 quit\n')
            host.wait(timeout=90)
            if client_alive:
                client.wait(timeout=30)
        finally:
            for p in (host, client):
                if p is not None and p.poll() is None:
                    p.kill()
                    p.wait()
            kill_copies(folder)
    vr, glog, hlog = vr_debug(host_dir), gevr_log(host_dir), logs(host_dir)
    clog = gevr_log(client_dir)
    assert 'net: Connected! Assigned local slot' in clog, 'the other copy never joined'
    assert "Assigned player 'Client Agent'" in glog, 'the host never had the other copy in'
    assert 'coop: stop hosting? 1 joined' in vr, 'B on Hosting with a player in did not ask'
    assert vr.count('coop: stop hosting? 1 joined') == 2, 'not asked the second time'
    # kept: nothing ended between the first question and the second
    ask1 = vr.find('coop: stop hosting? 1 joined')
    ask2 = vr.find('coop: stop hosting? 1 joined', ask1 + 1)
    assert 'coop: stop hosting (' not in vr[ask1:ask2], 'B on the question stopped the hosting'
    assert 'coop: stop hosting (1 joined)' in vr[ask2:], 'Stop Hosting on the question did not stop it'
    assert ENDED in glog and 'after menu=5 ' not in after(glog, ENDED), 'not ended from the menus, or the folders after'
    assert 'coop: folder open' in vr[ask2:], 'not back on the Coop page'
    assert RESTART not in hlog, 'a restart instead of the menus going on'
    # the other copy: in the party until the host went (kept means kept), then told
    assert clog.count('net: Connected! Assigned local slot') == 1, 'the other copy was dropped and joined again'
    assert 'Host left' in clog, 'the other copy never heard the host go'
    # told at once: the host's goodbye (a disconnect), not a silence that timed out
    lines = clog.splitlines()
    left = next(i for i, line in enumerate(lines) if 'Host left' in line)
    assert 'net: Peer disconnected.' in lines[left - 1] and not any('Peer timed out' in l for l in lines[:left]), \
        'the other copy was not told: ' + lines[left - 1]
    assert client_alive, 'the other copy did not live on after the host went'
    for text in (hlog, clog):
        assert CLASS_ERROR not in text, 'a route to the folders with the party live'
    shots(host_dir, ('hosting', 'ask', 'kept', 'askstop', 'stopped'))
    return ('a player in: B asks Stop Hosting?, B keeps hosting, Stop Hosting stops it, the Coop page again; '
            'the other copy hears the host go and lives on')


# the screens a co-op party never reaches: the attract loop (the folders' idle timer skips it
# with a party waiting, front.c), and the mode select (no route there with a party live; its
# init ends a couch party)
ATTRACT = {'interface_menu00_legalscreen', 'interface_menu01_nintendo', 'interface_menu02_rareware',
           'interface_menu03_eye', 'interface_menu04_goldeneyelogo', 'interface_menu18_displaycast',
           'interface_menu06_modesel'}


def enclosing_function(lines, at):
    """the name of the C function whose body holds line at (a definition starts at column 0)"""
    rx = re.compile(r'^[A-Za-z_][\w \*]*?\b(\w+)\s*\([^;]*\)\s*\{?\s*$')
    for i in range(at, -1, -1):
        m = rx.match(lines[i].rstrip('\r'))
        if m and not lines[i].startswith(('if', 'else', 'while', 'for', 'switch', 'return')):
            return m.group(1)
    return None


def routes_to_folders():
    """every frontChangeMenu(MENU_FILE_SELECT...) in the game's menus: (file, line, function)"""
    found = []
    for path in sorted((ROOT / 'src' / 'game').glob('*.c')):
        lines = path.read_text(errors='replace').split('\n')
        for i, line in enumerate(lines):
            if re.search(r'frontChangeMenu\s*\(\s*MENU_FILE_SELECT\b', line) and not line.lstrip().startswith(('/*', '*', '//')):
                found.append((path.name, i + 1, enclosing_function(lines, i)))
    return found


def class_check():
    """d. no way into the folders with a party live, in the source"""
    routes = routes_to_folders()
    bad = [f'{f}:{n} ({fn})' for f, n, fn in routes if fn not in ATTRACT]
    assert routes, 'no route into the folders found: the scan is broken'
    assert not bad, f'a way into the folders not on a screen a party never reaches: {bad}'
    online = (ROOT / 'src' / 'game' / 'gevr_online.c').read_text(errors='replace')
    header = (ROOT / 'src' / 'game' / 'front.h').read_text(errors='replace')
    assert 'GEVR_MPFOLDER_FILES' not in online + header, "the folder's handoff to the folders is back"
    front = (ROOT / 'src' / 'game' / 'front.c').read_text(errors='replace')
    body = front[front.find('void frontChangeMenu(MENU menu, s32 reload)'):]
    assert CLASS_ERROR in body[:body.find('\n}')], 'frontChangeMenu no longer says a route to the folders with a party live'
    return f'every way into the folders ({len(routes)}) is on a screen a party never reaches'


def main():
    try:
        print('PASS d. ' + class_check(), flush=True)
        failed = []
    except AssertionError as e:
        print(f'FAIL d. {e}', flush=True)
        failed = ['d']
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('SKIP: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1 if failed else 0
    keep = os.environ.get('GEVR_KEEP_RUNS', '')
    temp = Path(tempfile.mkdtemp(prefix='gevr-coop-back-', dir=keep if os.path.isdir(keep) else None))
    for name, fn in (('a', hosted), ('b', couch), ('c', joined)):
        try:
            print(f'PASS {name}. ' + fn(build, rom, temp / name), flush=True)
        except AssertionError as e:
            print(f'FAIL {name}. {e}', flush=True)
            failed.append(name)
    if failed or os.environ.get('GEVR_KEEP_RUNS'):
        print(f'run folders kept: {temp}')
    else:
        shutil.rmtree(temp, ignore_errors=True)
    print('FAIL' if failed else 'PASS: Back out of a co-op party\'s menus ends it and goes where it began, never the folders')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
