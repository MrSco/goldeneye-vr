"""Tomorrow Never Dies 64's Party, played (#400): tools/gevr_tnd_playtest.py on the PC build.

Bond walks in with nothing drawn and the bouncer stands by: the hack's check of
his right hand runs, and his health stays full (with the hack's hooks dropped the
bouncer shot him from the start). Needs a PC build (GEVR_PC_BUILD, tools/build_pc.py's
default, or build/pc-*), the retail ROM (GEVR_GE_ROM) and the player's Tomorrow
Never Dies 64 (GEVR_TND64_ROM); gevr_run_tests.py gives all three. Without them it
skips. test_tnd_hooks.py checks every hook of the cartridge.
"""
import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_split_playtest import find_build, find_rom  # noqa: E402


def main():
    build, rom = find_build(), find_rom()
    tnd = os.environ.get('GEVR_TND64_ROM')
    if not build or not rom or not tnd or not Path(tnd).is_file():
        print('SKIP: needs a PC build and the ROMs (GEVR_PC_BUILD, GEVR_GE_ROM, GEVR_TND64_ROM)')
        return 0
    r = subprocess.run([sys.executable, str(ROOT / 'tools' / 'gevr_tnd_playtest.py'), str(build),
                        '--rom', str(rom), '--tnd', tnd])
    return r.returncode


if __name__ == '__main__':
    sys.exit(main())
