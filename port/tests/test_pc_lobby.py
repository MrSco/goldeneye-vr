"""The PC lobby client (port/pc/pc_lobby.cpp) against a fake lobby service: port/tests/pc_lobby_native.cpp,
built with g++ and run. Its list rows (LOBBY|...|handOnly|buttonPlayers|spectators: the host's
"Allow spectators", -1 when an older service does not say), the heartbeat's fields (vrOnly,
flatPlayers, handReloadOnly, buttonPlayers, allowSpectators), joins, SDP escapes and Base64.
The native file was written to be built by hand and no test ran it; this one does.

Then the dedicated server's lobby client (tools/gevr_lobby_bridge.py, fed by
port/server/server_lobby.c): "Allow spectators" goes with its heartbeat once the server says it, and
the game as it is now (match|stage|weapons|scenario: the list's mode and map, docs/in-game-launcher.md
step 9) too.
"""
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def bridge_heartbeats():
    """the bridge's heartbeats (PUT bodies) for a refresh, then spectators|0 and a refresh"""
    sys.path.insert(0, str(ROOT / 'tools'))
    import gevr_lobby_bridge as bridge
    sent = []

    def http(method, url, data=None, token=''):
        if method == 'PUT':
            sent.append(dict(data))
        return {'requests': []}

    bridge.http = http
    lobby = bridge.Lobby(lambda event: None)
    lobby.open_socket = lambda: setattr(lobby, 'next_socket_try', time.monotonic() + 3600)   # polling, no socket
    lobby.code, lobby.token = 'ABCDEFGH', 'owner'
    lobby.command('refresh|2|1|4|0|0')
    lobby.poll()
    lobby.command('spectators|0')
    lobby.command('refresh|2|1|4|0|0')
    lobby.poll()
    lobby.command('match|27|14|13')
    lobby.command('refresh|2|1|4|0|0')
    lobby.poll()
    return sent


def main():
    beats = bridge_heartbeats()
    if len(beats) != 3 or 'allowSpectators' in beats[0] or beats[1].get('allowSpectators') is not False:
        print(f'FAIL: the dedicated server\'s bridge did not send "Allow spectators" once said: {beats}')
        return 1
    if 'scenario' in beats[1] or (beats[2].get('stage'), beats[2].get('weapons'), beats[2].get('scenario')) != (27, 14, 13):
        print(f'FAIL: the dedicated server\'s bridge did not send the match (stage, weapons, scenario) once said: {beats}')
        return 1
    print('PASS: the dedicated server\'s bridge sends the match with its heartbeat once the server says it')
    print('PASS: the dedicated server\'s bridge sends "Allow spectators" with its heartbeat once the server says it')
    gxx = shutil.which('g++')
    if not gxx:
        print('FAIL: needs g++')
        return 1
    tmp = Path(tempfile.mkdtemp(prefix='gevr-pclobby-'))
    try:
        exe = tmp / 'pc_lobby_test.exe'
        built = subprocess.run([gxx, '-std=c++20', '-O1', '-I', str(ROOT / 'port/pc'),
                                str(ROOT / 'port/tests/pc_lobby_native.cpp'), str(ROOT / 'port/pc/pc_http.cpp'),
                                '-lwinhttp', '-lbcrypt', '-o', str(exe)], capture_output=True, text=True)
        if built.returncode != 0:
            print('FAIL: pc_lobby_native.cpp did not build: ' + built.stderr[-1500:])
            return 1
        ran = subprocess.run([str(exe)], capture_output=True, text=True, timeout=120)
        print(ran.stdout + ran.stderr)
        if ran.returncode != 0 or 'all passed' not in ran.stdout:
            print('FAIL: the PC lobby client')
            return 1
        print('PASS: the PC lobby client lists, beats and joins as the service and the game expect')
        return 0
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


if __name__ == '__main__':
    sys.exit(main())
