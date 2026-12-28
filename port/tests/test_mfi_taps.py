"""A pad's quick taps on Apple devices (port/ios/gevr_mfi_taps.h), on a Mac.

SDL asks a GameController pad once a frame what it holds, so a tap that began and ended inside one
stutter was never seen: on an Apple TV or an iPhone a quick A, Menu or trigger did nothing
(2026-12-27; the keyboard's and mouse's were kept before). cmake/sdl2_pad_taps.cmake patches SDL to
ask gevr_mfi_taps.h, which notes each press as GameController tells it. Played here on
GameController's own software pad: a tap is held for one update, a held button as long as it is.
The apps' builds (tools/build_ios.sh, build_tvos.sh, build_visionos_native.sh) compile the patched SDL.
"""
# gevr_run_tests: only on darwin (GameController)
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def main():
    if sys.platform != 'darwin':
        print('SKIP: needs a Mac (GameController)')
        return 0
    with tempfile.TemporaryDirectory(prefix='gevr-mfi-') as temp:
        exe = Path(temp) / 'mfi'
        subprocess.run(['xcrun', 'clang', '-fobjc-arc', '-Wall', '-Werror', '-I', str(ROOT / 'port' / 'ios'),
                        str(ROOT / 'port' / 'tests' / 'mfi_taps_native.m'), '-framework', 'Foundation',
                        '-framework', 'GameController', '-o', str(exe)], check=True)
        return subprocess.run([str(exe)], timeout=60).returncode


if __name__ == '__main__':
    sys.exit(main())
