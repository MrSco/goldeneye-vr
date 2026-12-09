"""A host alone in a round stays in the internet list (vr_menus.cpp gevrLobbyGameTick,
gevrLobbyPhaseName): two hidden copies of the PC game against a fake lobby service that keeps
the real one's rule (goldeneyevr.com services/lobbies: "An active match needs two players", a
heartbeat saying "in_progress" with one player is refused with HTTP 400).
# gevr_run_tests: hosts on the game's port

Owner 2026-12-09: "i'm hosting a game right now on quest and pc can't see it to join". Horde
and co-op are in progress from the load (net_core.c), and the launcher's in-game heartbeat said
so with one player: every heartbeat was refused and the listing lapsed, so a run hosted alone
could never be found, though anyone may join it mid-wave as a player or to watch.

Copy A hosts Horde straight into the run (no pre-match lobby), wave 1 under way; copy B joins by
the LAN address, then quits. Checked:

  a. the host registers the lobby and heartbeats it;
  b. no heartbeat is refused while it plays alone (the run, then the wave);
  c. alone in the run it is told "warmup", so the service keeps listing it;
  d. with B in, the phase is "in_progress" with two players (the match counts as started);
  e. with B gone, "warmup" with one again, and still no heartbeat refused.

The windows stay hidden and silent, and nothing goes online (the fake service on 127.0.0.1,
GEVR_TEST_LOOPBACK=1). Needs a PC build and the ROM.
"""
import http.server
import json
import re
import shutil
import sys
import tempfile
import threading
import time
from pathlib import Path
from urllib.parse import urlparse

from test_catch_oddjob_sync import Copy, wait
from test_split_playtest import find_build, find_rom

INI = '[VR]\nFrameRate=60\nMpMode=2\nHordeStage=34\nHordeHouse=0\nHordeStartWave=1\nMpLobby=0\nMpWarmup=0\nMpVisibility=0\n'
CODE = 'ALONE001'
SLOT = r'Connected! Assigned local slot: (\d+)'


class Service(http.server.BaseHTTPRequestHandler):
    """the lobby service's host side: a lobby made, its heartbeats taken or refused as the real one does"""

    beats = []      # (time, body, status) per heartbeat PUT
    created = []

    def log_message(self, *args):
        pass

    def reply(self, body, status=200):
        data = body.encode()
        self.send_response(status)
        self.send_header('Content-Type', 'application/json')
        self.send_header('Content-Length', str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def body(self):
        raw = self.rfile.read(int(self.headers.get('Content-Length') or 0))
        try:
            return json.loads(raw or b'{}')
        except ValueError:
            return {}

    def do_GET(self):
        self.reply('{"lobbies":[]}')

    def do_POST(self):
        path = urlparse(self.path).path
        body = self.body()
        if path == '/v1/lobbies':
            Service.created.append(body)
            self.reply(json.dumps({'code': CODE, 'ownerToken': 'o1'}))
        else:
            self.reply('{}')

    def do_PUT(self):
        path = urlparse(self.path).path
        body = self.body()
        if path == f'/v1/lobbies/{CODE}':
            refused = body.get('phase') == 'in_progress' and int(body.get('players', 0)) < 2
            Service.beats.append((time.time(), body, 400 if refused else 200))
            if refused:
                self.reply('{"error":"An active match needs two players"}', 400)
            else:
                self.reply('{"ok":true}')
        else:
            self.reply('{}')

    def do_DELETE(self):
        self.reply('{"ok":true}')


class Quiet(http.server.ThreadingHTTPServer):
    daemon_threads = True


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    server = Quiet(('127.0.0.1', 0), Service)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    url = f'http://127.0.0.1:{server.server_address[1]}/v1/lobbies'
    root = Path(tempfile.mkdtemp(prefix='gevr-lobby-alone-'))
    host, player = Copy(build, rom, root / 'host'), Copy(build, rom, root / 'player')
    for c in (host, player):
        (c.folder / 'goldeneye-vr.ini').write_text(INI)
    host.env['GEVR_LOBBY_URL'] = url
    both = [host, player]
    failed = []

    def check(label, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + label + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(label)

    def refused(since=0.0):
        return [b for t, b, s in Service.beats if s != 200 and t >= since]

    def last_since(since):
        got = [b for t, b, s in Service.beats if t >= since]
        return got[-1] if got else None

    try:
        host.start()
        wait(lambda: host.has('vr: session driven'), 90, [host])
        time.sleep(3)
        host.net('host horde')
        check('the host hosts', wait(lambda: host.has('net: Multiplayer server hosted on port'), 90, [host]))
        loaded = wait(lambda: re.search(r'horde: \d+ reachable station pads', host.log()), 120, [host])
        check('the run loads', bool(loaded))
        check('a. the lobby is registered', bool(wait(lambda: Service.created, 30, [host])))
        # the in-game tick tells the phase once CREATED, then heartbeats every 15 s
        run_at = time.time()
        check('a. heartbeats come', bool(wait(lambda: len([1 for t, _, _ in Service.beats if t >= run_at]) >= 2, 45, [host])))
        (host.folder / 'gevr_cheat.txt').write_bytes(b'invincible\n')
        time.sleep(1)
        host.net('wave')
        wait(lambda: host.has('horde: wave 1 guard at'), 60, [host])
        time.sleep(20)   # a heartbeat or two mid-wave
        bad = refused()
        check('b. no heartbeat refused while it plays alone', not bad, f'{len(bad)} refused, first {bad[:1]}')
        alone = last_since(run_at)
        check('c. alone in the run it is listed as warmup', bool(alone) and alone.get('phase') == 'warmup'
              and alone.get('players') == 1, f'last heartbeat {alone}')

        # a second player in: a match in progress with two
        player.start()
        wait(lambda: player.has('vr: session driven'), 90, both)
        time.sleep(3)
        player.net('join 127.0.0.1')
        joined = wait(lambda: re.search(SLOT, player.log()), 60, both)
        check('the player joins mid-wave', bool(joined))
        in_at = time.time()
        two = wait(lambda: any(b.get('phase') == 'in_progress' and b.get('players') == 2
                               for t, b, s in Service.beats if t >= in_at - 5 and s == 200), 40, both)
        check('d. with two, it is in progress', bool(two), f'since the join: {[b.get("phase") for t, b, s in Service.beats if t >= in_at - 5]}')

        # alone again
        player.stop()
        out_at = time.time()
        back = wait(lambda: any(b.get('phase') == 'warmup' and b.get('players') == 1
                                for t, b, s in Service.beats if t >= out_at), 60, [host])
        check('e. alone again, warmup with one', bool(back),
              f'since the leave: {[(b.get("phase"), b.get("players")) for t, b, s in Service.beats if t >= out_at]}')
        time.sleep(17)
        bad = refused()
        check('e. still no heartbeat refused', not bad, f'{len(bad)} refused')
        check('the host ran to the end', host.alive())
    finally:
        for c in both:
            c.stop()
        server.shutdown()
    print(f'{len(Service.beats)} heartbeats, phases {sorted(set((b.get("phase"), b.get("players")) for _, b, _ in Service.beats))}')
    if failed:
        print(f'FAIL: {len(failed)} checks: {failed}')
        print(f'kept {root}')
        return 1
    shutil.rmtree(root, ignore_errors=True)
    print('PASS')
    return 0


if __name__ == '__main__':
    sys.exit(main())
