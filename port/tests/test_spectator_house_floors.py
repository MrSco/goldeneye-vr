"""A spectator's Diorama of a house round knows the house's floors before anyone stands on them
(docs/spectator.md, gevr_spectator.c specTrackFloors, gevr_house_level.c
gevrHouseRoundFloorsWorld): two hidden copies of the PC game.
# gevr_run_tests: hosts on the game's port

Owner 2026-12-09, the PC spectator of his Quest's Horde in his house: "it just says it's one
floor, even though there's two floors". The Diorama's floors were only those a player had stood
on a second and a half; nobody had been upstairs.

Copy A hosts Horde with YOUR HOUSE on in the test house (port/tests/house_fixture.txt: a ground
floor and an upstairs bedroom), copy B joins, plays, and once the run is in goes to watch (the
gevr_net.txt hook "watch"); both stay on the ground floor. Checked:

  a. B watches, from the Diorama;
  b. B's Diorama has the house's two floors at once;
  c. both copies ran to the end.

The windows stay hidden and silent, and nothing goes online (GEVR_TEST_LOOPBACK=1). Needs a PC
build and the ROM.
"""
import re
import shutil
import sys
import tempfile
import time
from pathlib import Path

from test_catch_oddjob_sync import Copy, wait
from test_split_playtest import find_build, find_rom

ROOT = Path(__file__).resolve().parents[2]
HOUSE = str(ROOT / 'port/tests/house_fixture.txt')
INI = '[VR]\nFrameRate=60\nMpMode=2\nHordeStage=34\nHordeHouse=1\nHouseWarned=1\nHordeStartWave=1\nMpLobby=1\nMpWarmup=0\n'
SLOT = r'Connected! Assigned local slot: (\d+)'
FLOORS = r"spectator: the house's (\d+) floors, before anyone stands on them"


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    root = Path(tempfile.mkdtemp(prefix='gevr-spec-house-floors-'))
    host, player = Copy(build, rom, root / 'host'), Copy(build, rom, root / 'player')
    for c in (host, player):
        (c.folder / 'goldeneye-vr.ini').write_text(INI)
    host.cmd += ['--house', HOUSE]
    both = [host, player]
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
        player.start()
        wait(lambda: player.has('vr: session driven'), 90, both)
        time.sleep(3)
        player.net('join 127.0.0.1')
        check('the player joins', bool(wait(lambda: re.search(SLOT, player.log()), 60, both)))
        time.sleep(3)
        player.net('play')
        time.sleep(2)
        host.net('start')
        loaded = wait(lambda: re.search(r'horde: \d+ reachable station pads', host.log()), 120, both)
        check('the run loads', bool(loaded))
        check('the round is in the house', host.has('house: chosen:'))
        if loaded:
            time.sleep(8)
            player.net('watch')
            check('a. the joiner watches, from the Diorama',
                  bool(wait(lambda: player.has('spectator: watching, from the Diorama (flat screen)'), 30, both)))
            wait(lambda: re.search(FLOORS, player.log()), 10, both)
            floors = re.search(FLOORS, player.log())
            check("b. its Diorama has the house's two floors at once", bool(floors) and floors.group(1) == '2',
                  floors.group(0) if floors else 'none logged')
        check('c. both copies ran to the end', host.alive() and player.alive())
    finally:
        for c in both:
            c.stop()
    if failed:
        print(f'run folder kept: {root}')
    else:
        shutil.rmtree(root, ignore_errors=True)
    print('FAIL' if failed else "PASS: a spectator's Diorama of a house round has the house's floors")
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
