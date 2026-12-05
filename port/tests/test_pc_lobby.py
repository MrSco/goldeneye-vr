"""The PC lobby client (port/pc/pc_lobby.cpp) against a fake lobby service: port/tests/pc_lobby_native.cpp,
built with g++ and run. Its list rows (LOBBY|...|handOnly|buttonPlayers|spectators: the host's
"Allow spectators", -1 when an older service does not say), the heartbeat's fields (vrOnly,
flatPlayers, handReloadOnly, buttonPlayers, allowSpectators), joins, SDP escapes and Base64.
The native file was written to be built by hand and no test ran it; this one does.
"""
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def main():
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
