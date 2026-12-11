"""A host's own house past the pack's reach (GEVR_HOUSE_PACK_REACH, 100 m from the play space's
origin) is refused where it comes from, as every peer refuses it as it arrives (gevrHouseUnpack).
# gevr_run_tests: hosts on the game's port

Review 2026-12-10: the reach was checked only as a pack was read, so a host's own scan or --house
file past it still loaded, and the host played in a house its clients did not have. One hidden
copy of the PC game hosts Horde with YOUR HOUSE on and a --house file whose room has a wall that
runs 120 m out (a scan that ran away). Checked:

  a. the host says once that the scan is refused;
  b. it packs no house for the peers, and its round is not in the house: no house is chosen, and
     the round is the level as it is (its stations placed);
  c. it ran to the end.

house_pack_native covers the reach itself (packed, read, and the owner's real scans with
GEVR_HOUSE_PRIVATE); test_house_net the house in reach going to a joiner. The window stays hidden
and silent, and nothing goes online (GEVR_TEST_LOOPBACK=1). Needs a PC build and the ROM.
"""
import shutil
import sys
import tempfile
import time
from pathlib import Path

from test_catch_oddjob_sync import Copy, wait
from test_split_playtest import find_build, find_rom

INI = '[VR]\nFrameRate=60\nMpMode=2\nHordeStage=34\nHordeHouse=1\nHordeStartWave=1\nHouseWarned=1\nMpLobby=1\nMpWarmup=0\n'
# a 3 m room a guard can stand in (gevrHouseUsable), and a wall running 120 m out of it
FAR = ('gevr-house 1\nroom 0.000 2.500 4 0.000 0.000 3.000 0.000 3.000 3.000 0.000 3.000\n'
       'wall 0 0.000 0.000 3.000 0.000 0.000 2.500 0\nwall 0 3.000 0.000 120.000 0.000 0.000 2.500 0\n'
       'wall 0 3.000 3.000 0.000 3.000 0.000 2.500 0\nwall 0 0.000 3.000 0.000 0.000 0.000 2.500 0\n')
REFUSED = "house: --house's scan reaches past 100 m from the play space: refused"


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    root = Path(tempfile.mkdtemp(prefix='gevr-house-reach-'))
    host = Copy(build, rom, root / 'host')
    (root / 'host' / 'goldeneye-vr.ini').write_text(INI)
    far = root / 'host' / 'far_house.txt'
    far.write_text(FAR)
    host.cmd += ['--house', str(far)]
    failed = []

    def check(label, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + label + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(label)

    try:
        host.start()
        wait(lambda: host.has('vr: session driven'), 90, [host])
        time.sleep(3)
        host.net('host horde')
        check('the host hosts', wait(lambda: host.has('net: Multiplayer server hosted on port'), 90, [host]))
        # one player: the match launches as it is hosted
        loaded = wait(lambda: host.has('horde: station markers placed'), 120, [host])
        check('b. the round loads', loaded)
        time.sleep(3)
        log = host.log()
        check('a. the host says once that its scan is refused', log.count(REFUSED) == 1, f'{log.count(REFUSED)} times')
        check('b. no house packed for the peers', 'net: house: packed for the peers' not in log)
        check('b. the round is not in the house', 'house: chosen' not in log and 'horde: in the house' not in log)
        check('c. the host ran to the end', host.alive())
    finally:
        host.stop()
    if failed:
        print(f'run folder kept: {root}')
    else:
        shutil.rmtree(root, ignore_errors=True)
    print('FAIL' if failed else "PASS: a host's own house past the reach is refused where it comes from")
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
