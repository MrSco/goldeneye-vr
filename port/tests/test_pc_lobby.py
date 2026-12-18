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
import os
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
# pc_http.cpp's transport: WinHTTP and BCrypt on Windows, libcurl on Linux (as CMakeLists.txt links it)
HTTP_LIBS = ['-lwinhttp', '-lbcrypt'] if os.name == 'nt' else ['-lcurl', '-lpthread']


def bridge_heartbeats():
    """the bridge's POST and PUT bodies for create, phase|lobby, refresh, spectators and match"""
    sys.path.insert(0, str(ROOT / 'tools'))
    import gevr_lobby_bridge as bridge
    created = []
    sent = []

    def http(method, url, data=None, token=''):
        if method == 'POST' and url == bridge.BASE:
            created.append(dict(data))
            return {'code': 'ABCDEFGH', 'ownerToken': 'owner'}
        if method == 'PUT':
            if data.get('phase') == 'in_progress' and int(data.get('players', 0)) < 2:
                raise bridge.HttpError(400, 'An active match needs two players')
            sent.append(dict(data))
            return {'ok': True}
        if method == 'DELETE':
            return {'ok': True}
        return {'requests': []}

    bridge.http = http
    errors = []
    lobby = bridge.Lobby(lambda event: errors.append(event) if event.startswith('ERROR|') else None)
    lobby.open_socket = lambda: setattr(lobby, 'next_socket_try', time.monotonic() + 3600)   # polling, no socket
    # server_lobby.c's 10-field create (with vrOnly=1, campaign=0, transport=both) and old 7/8-field forms
    lobby.command('create|public|Srv|31|1|2|8|1|0|both')
    lobby.command('create|public|Srv|31|1|2|8|1')
    lobby.command('create|public|Srv|31|1|2|8')
    lobby.command('create|public|Srv|31|1|2|8|1|0|both')
    lobby.poll()   # initial heartbeat carries vrOnly from create
    lobby.command('phase|in_progress|2')
    lobby.poll()
    # back to pre-match lobby with 1 player: must not stay in_progress (which the service refuses with 400)
    lobby.command('phase|lobby|1')
    lobby.poll()
    lobby.command('refresh|1|1|8|1|0')
    lobby.poll()
    lobby.command('refresh|2|1|4|0|0')
    lobby.poll()
    lobby.command('spectators|0')
    lobby.command('refresh|2|1|4|0|0')
    lobby.poll()
    lobby.command('match|27|14|13')
    lobby.command('refresh|2|1|4|0|0')
    lobby.poll()
    return created, sent, errors


def main():
    created, beats, errors = bridge_heartbeats()
    if len(created) != 4 or created[0].get('vrOnly') is not True or created[0].get('transport') != 'both':
        print(f'FAIL: the dedicated server\'s bridge dropped vrOnly on 10-field create: {created[:1]}')
        return 1
    if created[1].get('vrOnly') is not True or 'vrOnly' in created[2]:
        print(f'FAIL: the dedicated server\'s bridge mishandled 7/8-field create vrOnly: {created[1:3]}')
        return 1
    if (errors or len(beats) != 7 or beats[0].get('vrOnly') is not True or beats[1].get('phase') != 'in_progress'
            or beats[2].get('phase') != 'lobby' or beats[2].get('players') != 1 or beats[3].get('phase') != 'lobby'):
        print(f'FAIL: the dedicated server\'s bridge did not honour phase|lobby (errors={errors}): {beats}')
        return 1
    if 'allowSpectators' in beats[4] or beats[5].get('allowSpectators') is not False:
        print(f'FAIL: the dedicated server\'s bridge did not send "Allow spectators" once said: {beats}')
        return 1
    if 'scenario' in beats[5] or (beats[6].get('stage'), beats[6].get('weapons'), beats[6].get('scenario')) != (27, 14, 13):
        print(f'FAIL: the dedicated server\'s bridge did not send the match (stage, weapons, scenario) once said: {beats}')
        return 1
    print('PASS: the dedicated server\'s bridge keeps vrOnly on 10-field create and honours phase|lobby')
    print('PASS: the dedicated server\'s bridge sends the match with its heartbeat once the server says it')
    print('PASS: the dedicated server\'s bridge sends "Allow spectators" with its heartbeat once the server says it')
    gxx = shutil.which('g++')
    if not gxx:
        print('FAIL: needs g++')
        return 1
    tmp = Path(tempfile.mkdtemp(prefix='gevr-pclobby-'))
    try:
        # Exercise the launcher's pre-boot gate without linking the renderer.
        menus = (ROOT / 'port/vr/vr_menus.cpp').read_text(encoding='utf-8')
        begin = menus.index('static bool gevrLauncherCampaignOnline()')
        gate = menus[begin:menus.index('\n}', begin) + 2]
        source = tmp / 'online_gate.cpp'
        source.write_text("""
#include <cstring>
#include "gevr_modpack.h"
static char VrCampaignMod[GEVR_MOD_ID_MAX + 1];
static int VrCampaign;
static gevrModInfo pack;
static bool installed;
const gevrModInfo *gevrModPlay() { return installed ? &pack : nullptr; }
static int gevrCampaignCoopOk(int campaign) { return campaign == 0; }
""" + gate + """
int main() {
    if (!gevrLauncherCampaignOnline()) return 1;
    VrCampaign = 1;
    if (gevrLauncherCampaignOnline()) return 2;
    VrCampaign = 0;
    strcpy(VrCampaignMod, "test");
    if (gevrLauncherCampaignOnline()) return 3;
    installed = true;
    pack.m.kind = GEVR_MOD_ROM;
    strcpy(pack.m.id, "test");
    if (gevrLauncherCampaignOnline()) return 4;
    pack.m.coop = 1;
    if (!gevrLauncherCampaignOnline()) return 5;
    strcpy(VrCampaignMod, "missing");
    if (gevrLauncherCampaignOnline()) return 6;
    return 0;
}
""", encoding='utf-8')
        gate_exe = tmp / 'online_gate.exe'
        subprocess.run([gxx, '-std=c++20', '-I', str(ROOT / 'port/include'), str(source), '-o', str(gate_exe)], check=True)
        subprocess.run([str(gate_exe)], check=True)
        print('PASS: launcher checks the selected ROM pack and co-op support')
        exe = tmp / 'pc_lobby_test.exe'
        # pc_http.cpp's file hash is the mod packs' SHA-256 (port/src/gevr_sha256.c), built as C
        built = subprocess.run([gxx, '-std=c++20', '-O1', '-I', str(ROOT / 'port/pc'), '-I', str(ROOT / 'port/include'),
                                str(ROOT / 'port/tests/pc_lobby_native.cpp'), str(ROOT / 'port/pc/pc_http.cpp'),
                                '-x', 'c', str(ROOT / 'port/src/gevr_sha256.c'), '-x', 'none',
                                *HTTP_LIBS, '-o', str(exe)], capture_output=True, text=True)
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
