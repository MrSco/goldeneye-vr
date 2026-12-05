"""Open Games' rows say the mode (docs/in-game-launcher.md step 9, J2; src/game/gevr_online.c
onlineGameValue, port/vr/vr_menus.cpp listedGameParts): GE32's "Ops CTF Streets 0/16", the game's
name, then the scenario in a few letters, the map and the count; the weapon set on the info line.
Played on the hidden PC build against a fake lobby service (test_mpfolder_restored.py's), once on
a 4:3 screen and once on 16:9 (ScreenShape), with a shot of each to look at:

  a. a Capture the Flag game on Streets (scenario 13, the host's "match" command's field) lists
     as mode "CTF", map "Streets", set "Custom";
  b. a co-op game lists as "Co-op" on its mission, the difficulty on the info line;
  c. a Horde game lists as "Horde" on its map;
  d. an older host's row (no scenario) lists the map alone, as before;
  e. the list's refreshes (the same games) do not log the rows again.

Then the host's side: hosting a Capture the Flag game on Streets sends the fake service the
match with its heartbeat (stage 29, scenario 13), so the Worker can list it.
Needs a PC build and the ROM. Nothing goes online (127.0.0.1, GEVR_TEST_LOOPBACK).
# gevr_run_tests: hosts on the game's port
"""
import re
import sys
import tempfile
import threading
from pathlib import Path
from urllib.parse import urlparse

from test_boot_straight import run
from test_mpfolder_restored import TO_LIST, FakeLobby, QuietServer, game, start
from test_online_folder import ROW, TO_FOLDER, kill_copies, script
from test_split_playtest import find_build, find_rom

GAMES = [
    game('CTFGAME1', name='Ops', stage=29, weapons=14, players=0, maxPlayers=8, scenario=13),
    game('COOPGAM1', name='Bond', stage=0x80 | 33, weapons=1, players=1, maxPlayers=2),
    game('HORDEGM1', name='Wave', stage=0x7F, weapons=34, players=2, maxPlayers=4),
    game('OLDHOST1', name='Old', stage=38, weapons=3, players=1, maxPlayers=4),
]
WANT = {
    'CTFGAME1': ('CTF', 'Streets', 'Custom'),
    'COOPGAM1': ('Co-op', 'Dam', 'Secret Agent'),
    'HORDEGM1': ('Horde', 'Facility', ''),
    'OLDHOST1': ('', 'Temple', 'Automatics'),
}


def keep_shots(folder, tag):
    """GEVR_KEEP_SHOTS=<dir>: the run's shots copied there (the runner deletes a passing test's temp)"""
    import os
    import shutil as _sh
    out = os.environ.get('GEVR_KEEP_SHOTS')
    if out and Path(folder).exists():
        for p in Path(folder).glob('**/shots/*.bmp'):
            Path(out).mkdir(parents=True, exist_ok=True)
            _sh.copyfile(p, Path(out) / f'{tag}_{p.parent.parent.name}_{p.name}')


class HostingLobby(FakeLobby):
    """the fake service, and a game hosted: its code (the heartbeats then PUT to it)"""

    def do_POST(self):
        if urlparse(self.path).path == '/v1/lobbies':
            FakeLobby.seen.append(f'{self.command} {self.path}')
            self.rfile.read(int(self.headers.get('Content-Length') or 0))
            self.reply('{"code":"HOSTCTF1","ownerToken":"o1"}')
        else:
            FakeLobby.do_POST(self)

    do_PUT = FakeLobby.do_POST


def fake_lobby():
    server = QuietServer(('127.0.0.1', 0), HostingLobby)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    return server, {'GEVR_LOBBY_URL': f'http://127.0.0.1:{server.server_address[1]}/v1/lobbies'}


def listed(build, rom, folder, lobby, shape):
    start(GAMES)
    # the list, then the cursor on the first game (past Servers and Hide Button Reload), a shot;
    # two more refreshes (every 8 s) before the quit
    lines = TO_LIST + ['25000 pad dpdown 100', '25600 pad dpdown 100', '26500 shot open_games', '44000 quit']
    ini = f'[VR]\nFrameRate=60\nScreenShape={shape}\nMpHideButton=0\nMpServerFilter=0\n'
    code, log = run(build, rom, folder, script(lines), {'goldeneye-vr.ini': ini}, env_extra=lobby)
    rows = {m[0]: (m[1], m[2], m[3]) for m in re.findall(r'online: listed (\w+): mode "([^"]*)" map "([^"]*)" set "([^"]*)"', log)}
    for code_, want in WANT.items():
        assert rows.get(code_) == want, f'{code_} listed {rows.get(code_)}, wanted {want} (exit {code})'
    lists = [r for r in FakeLobby.seen if r.startswith('GET /v1/lobbies?')]
    logged = len(re.findall(r'online: listed CTFGAME1', log))
    assert len(lists) >= 2 and logged == 1, f'{len(lists)} lists, the rows logged {logged} times'
    assert (folder / 'shots' / 'open_games.bmp').exists(), 'no shot'
    return f'{len(rows)} rows as GE32 has them over {len(lists)} lists; shot {folder / "shots" / "open_games.bmp"}'


def hosted(build, rom, folder, lobby):
    """the host's heartbeat carries the match: Capture the Flag (13) on Streets (29)"""
    start([])
    ini = ('[VR]\nFrameRate=60\nMpMode=0\nMpScenario=13\nMpStage=29\nMpWeaponSet=3\nMpLobby=1\nMpWarmup=0\n'
           'MpVisibility=0\nMpBotMode=0\n')
    lines = TO_FOLDER + [f'21000 mouse 300 {ROW["host"]}', f'21300 mouse 301 {ROW["host"] + 1}', '22000 pad a 100',
                         '23500 pad start 100', '45000 quit']
    code, log = run(build, rom, folder, script(lines), {'goldeneye-vr.ini': ini}, env_extra=lobby)
    beats = [b for p, b in FakeLobby.bodies.items() if p == '/v1/lobbies/HOSTCTF1' and 'scenario' in b]
    assert beats, f'no heartbeat said the match (exit {code}): {FakeLobby.seen[-8:]}'
    b = beats[-1]
    assert (b.get('stage'), b.get('scenario')) == (29, 13), f'the heartbeat said {b}'
    return f'the heartbeat says stage {b["stage"]}, weapons {b.get("weapons")}, scenario {b["scenario"]}'


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    temp = Path(tempfile.mkdtemp(prefix='gevr-open-games-mode-'))
    failed = []

    def check(name, fn, *args):
        try:
            print(f'PASS {name}. {fn(*args)}', flush=True)
        except AssertionError as e:
            print(f'FAIL {name}. {e}', flush=True)
            failed.append(name)
        finally:
            kill_copies(temp)

    server, lobby = fake_lobby()
    try:
        check('a-e 4:3', listed, build, rom, temp / 'list43', lobby, 0)
        check('a-e 16:9', listed, build, rom, temp / 'list169', lobby, 1)
        check('host', hosted, build, rom, temp / 'host', lobby)
    finally:
        server.shutdown()
    keep_shots(temp, 'open_games')
    if failed:
        print(f'run folders kept: {temp}')
    print('FAIL' if failed else f'PASS: Open Games says each game\'s mode and map (shots kept in {temp})')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
