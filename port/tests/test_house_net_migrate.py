"""A host migration in a Your House Horde (docs/house-mixed-reality.md, step 8; release review
2026-12-10, finding 7): the player who takes the match over hosts on in the house the match
started in, the old host's, as every peer has it, never its own scan or none.
# gevr_run_tests: hosts on the game's port

Three hidden copies of the PC game. Copy A hosts Horde with YOUR HOUSE on in the test house
(port/tests/house_fixture.txt, three rooms on two floors). Copy B, with no scan of its own (a PC,
a browser, a phone: before the fix it packed no house), joins and plays the round in A's house.
A is killed mid-round. Checked:

  a. B takes the match over;
  b. B hosts on in A's house, and never sends the peers "no house";
  c. copy C joins B's match after the migration: it gets A's house, the bytes A packed, and
     its round is played in it (three rooms on two floors), as B's is;
  d. B and C ran to the end.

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
INI = '[VR]\nFrameRate=60\nMpMode=2\nHordeStage=34\nHordeHouse={}\nHordeStartWave=1\nHouseWarned=1\nMpLobby=1\nMpWarmup=0\n'
PADS = r'horde: in the house, (\d+) floor pads, (\d+) spawn pads'


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    root = Path(tempfile.mkdtemp(prefix='gevr-house-migrate-'))
    host, player, late = Copy(build, rom, root / 'host'), Copy(build, rom, root / 'player'), Copy(build, rom, root / 'late')
    (root / 'host' / 'goldeneye-vr.ini').write_text(INI.format(1))
    (root / 'player' / 'goldeneye-vr.ini').write_text(INI.format(0))
    (root / 'late' / 'goldeneye-vr.ini').write_text(INI.format(0))
    host.cmd += ['--house', str(ROOT / 'port/tests/house_fixture.txt')]
    every = [host, player, late]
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
        check('the host packs its house', wait(lambda: host.has('net: house: packed for the peers'), 30, [host]))
        player.start()
        wait(lambda: player.has('vr: session driven'), 90, [host, player])
        time.sleep(3)
        player.net('join 127.0.0.1')
        joined = wait(lambda: player.has('Connected! Assigned local slot'), 60, [host, player])
        check('the player joins', joined)
        if not joined:
            return 1
        check("the player gets the host's house", wait(lambda: player.has("house: the host's house arrived"), 30, [host, player]))
        time.sleep(3)
        player.net('play')
        time.sleep(2)
        host.net('start')
        in_house = wait(lambda: re.search(PADS, player.log()), 120, [host, player])
        check("the player's round is in the host's house", bool(in_house))
        if not in_house:
            return 1
        time.sleep(5)
        mark = len(player.log())
        host.stop()   # the host is gone mid-round, no word sent
        took = wait(lambda: 'Hosting the match from slot' in player.log()[mark:], 60, [player])
        check('a. the player takes the match over', took)
        if not took:
            return 1
        # a second for the house to be packed again (netSyncHouse), then a few more
        time.sleep(5)
        after = player.log()[mark:]
        check("b. it hosts on in the old host's house", "house: hosting on in the old host's house: 3 rooms on 2 floors" in after,
              re.findall(r'house: [^\n]*', after)[:6])
        check('b. ... never "no house" to the peers', 'net: house: none now' not in after)
        late.start()
        wait(lambda: late.has('vr: session driven'), 90, [player, late])
        time.sleep(3)
        late.net('join 127.0.0.1')
        check('c. a player joins the new host', wait(lambda: late.has('Connected! Assigned local slot'), 60, [player, late]))
        got = wait(lambda: re.search(r"house: the host's house arrived \(\d+ bytes\): ([^\n]*)", late.log()), 30, [player, late])
        arrived = re.search(r"house: the host's house arrived \(\d+ bytes\): ([^\n]*)", late.log())
        check("c. it gets the old host's house", bool(got and arrived) and '3 rooms on 2 floors' in arrived.group(1),
              arrived.group(1) if arrived else 'none')
        # the bytes as the old host packed them (its house and the stations where they stand)
        sizes = re.findall(r'net: house: packed for the peers \((\d+) bytes\)', host.log())
        size = re.search(r"house: the host's house arrived \((\d+) bytes\)", late.log())
        check("c. ... as the old host packed it", bool(size) and size.group(1) in sizes, f"{sizes} -> {size.group(1) if size else 'none'}")
        time.sleep(3)
        late.net('play')
        wait(lambda: re.search(PADS, late.log()) or 'a Your House round, but no scan' in late.log(), 120, [player, late])
        time.sleep(2)
        theirs = re.findall(r'house: chosen: ([^\n]*)', late.log())
        mine = re.findall(r'house: chosen: ([^\n]*)', player.log())
        check("c. its round is played in that house, as the new host's is",
              bool(theirs) and bool(mine) and theirs[-1] == mine[-1] and '3 rooms on 2 floors' in theirs[-1],
              f'{theirs[-1:]} vs {mine[-1:]}')
        check('c. ... not the level bare', 'a Your House round, but no scan' not in late.log())
        check('d. the new host and the joiner ran to the end', player.alive() and late.alive())
    finally:
        for c in every:
            c.stop()
        if failed:
            print(f'run folder kept: {root}')
        else:
            shutil.rmtree(root, ignore_errors=True)
    print('FAIL' if failed else "PASS: a migrated Your House match plays on in the old host's house")
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
