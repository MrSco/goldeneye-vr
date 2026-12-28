"""A host hears everybody else while it still sends to a player who is gone.

Windows answers each datagram sent to a closed port (a game that crashed) with an error at a later
receive on the same socket, and ENet stops for the frame at the first: a joining player waited behind
all of them, one a frame (test_horde_rejoin_down on Windows, 2026-12-28). port/include/gevr_udp.h asks
Windows not to report them.

  a. the game's own ENet: 600 datagrams to a closed port, and a player who joins right after is in
     within moments (without the fix after 600 frames, on Windows). On a Mac the same join never came to an
     end: a host's socket, bound to an IPv4 address, was given its players' in another form than ENet read;
  b. the class: every file of the game that opens a UDP socket asks the same for it.
"""
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

from gevr_sources import ROOT, repo_files


def main():
    gcc = shutil.which('gcc') or shutil.which('clang')
    if not gcc:
        print('FAIL: needs a C compiler')
        return 1
    with tempfile.TemporaryDirectory(prefix='gevr-dead-port-', ignore_cleanup_errors=True) as temp:
        exe = Path(temp) / ('dead.exe' if sys.platform == 'win32' else 'dead')
        subprocess.run([gcc, '-std=gnu11', '-O1', '-w', '-I', str(ROOT / 'port/include'), str(ROOT / 'port/tests/net_dead_port_native.c'),
                        str(ROOT / 'port/external/enet.c'), '-o', str(exe)] + (['-lws2_32', '-lwinmm'] if sys.platform == 'win32' else []), check=True)
        a = subprocess.run([str(exe)], timeout=60).returncode == 0
    without = [str(f.relative_to(ROOT)) for f in repo_files('port/src/**/*.c', 'port/src/**/*.cpp', 'port/pc/*.c', 'port/pc/*.cpp',
                                                           'port/include/external/enet.h')
               if re.search(r'\bsocket\s*\([^;]*SOCK_DGRAM', text := f.read_text(encoding='utf-8', errors='replace'))
               and 'gevrUdpNoReset(' not in text]
    print(('FAIL' if without else 'PASS') + ' b. every UDP socket of the game asks Windows not to report closed ports ' + ' '.join(without))
    return 0 if a and not without else 1


if __name__ == '__main__':
    sys.exit(main())
