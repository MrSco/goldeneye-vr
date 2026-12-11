"""A host migration in a Your House Horde (docs/house-mixed-reality.md, step 8; release review
2026-12-10, findings 7 and 4): the player who takes the match over hosts on in the house the match
started in, the old host's, as every peer has it, never its own scan or none; with the old host's
stations and start, and never over its own saved stations.
# gevr_run_tests: hosts on the game's port

Three hidden copies of the PC game. Copy A hosts Horde with YOUR HOUSE on in the test house
(port/tests/house_fixture.txt, three rooms on two floors), starts in the kitchen (room 1, not the
pick a joiner makes) and moves station 5. Copy B, with no scan of its own (a PC, a browser, a
phone: before the fix it packed no house) but stations of its own saved, joins and plays the round
in A's house. A is killed in the setup break. Checked:

  a. B takes the match over;
  b. B hosts on in A's house, and never sends the peers "no house";
  c. B moves station 4: its own saved stations stay as they were (they were A's house's);
  d. copy C joins B's match after the migration: it gets A's house, the bytes A packed, and
     its round is played in it (three rooms on two floors), as B's is;
  e. B and C ran to the end;
  f. B's run is lost and B retries it: in A's house, on A's start, A's station 5 and B's 4
     where they were put, B's saved stations still its own;
  g. before any round in the house: A and B play a Horde round on the level, A turns YOUR HOUSE
     on (its stations saved, station 5 moved) and is killed. B packs A's stations, not its own
     saved ones for the same house, and the round it starts has A's station 5.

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
from test_horde_defeat_window import RETRY
from test_house_net import final_spots
from test_split_playtest import find_build, find_rom

ROOT = Path(__file__).resolve().parents[2]
INI = '[VR]\nFrameRate=60\nMpMode=2\nHordeStage=34\nHordeHouse={}\nHordeStartWave=1\nHouseWarned=1\nMpLobby=1\nMpWarmup=0\n'
PADS = r'horde: in the house, (\d+) floor pads, (\d+) spawn pads'
START = PADS + r' \(\d+ inside them\), Bond starts on pad (\d+)'
OWN = b'gevr-house-stations 1 123456\n0 2 0 1.500 0.000 1.500 1.500 1.500 0.0000 1.0000\n'   # B's own house's
MOVED4, MOVED5 = ('wall', '1', '7.70', '1.40', '0.80'), ('floor', '1', '6.20', '0.00', '2.00')
SAVE = 'gevr_house_stations.txt'


def join(host, player, check):
    """host hosts Horde, player joins it; whether it did"""
    host.start()
    wait(lambda: host.has('vr: session driven'), 90, [host])
    time.sleep(3)
    host.net('host horde')
    check('the host hosts', wait(lambda: host.has('net: Multiplayer server hosted on port'), 90, [host]))
    player.start()
    wait(lambda: player.has('vr: session driven'), 90, [host, player])
    time.sleep(3)
    player.net('join 127.0.0.1')
    return wait(lambda: player.has('Connected! Assigned local slot'), 60, [host, player])


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    root = Path(tempfile.mkdtemp(prefix='gevr-house-migrate-'))
    host, player, late = Copy(build, rom, root / 'host'), Copy(build, rom, root / 'player'), Copy(build, rom, root / 'late')
    host2, player2 = Copy(build, rom, root / 'host2'), Copy(build, rom, root / 'player2')
    for c, house in ((host, 1), (player, 0), (late, 0), (host2, 0), (player2, 0)):
        (c.folder / 'goldeneye-vr.ini').write_text(INI.format(house))
    for c in (host, host2):
        c.cmd += ['--house', str(ROOT / 'port/tests/house_fixture.txt')]
    host.env['GEVR_HOUSE_START_ROOM'] = '1'
    host.env['GEVR_HOUSE_MOVE'] = '5 6.20 0.50 2.00'
    player.env['GEVR_HOUSE_MOVE'] = '4 7.75 1.4 0.8'   # once it hosts
    (player.folder / SAVE).write_bytes(OWN)
    every = [host, player, late, host2, player2]
    failed = []

    def check(label, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + label + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(label)

    try:
        joined = join(host, player, check)
        check('the host packs its house', wait(lambda: host.has('net: house: packed for the peers'), 30, [host]))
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
        wait(lambda: 'station 5 where the host put it' in player.log(), 30, [host, player])
        starts = re.findall(START, host.log())
        time.sleep(3)
        mark = len(player.log())
        host.stop()   # the host is gone mid-round, no word sent
        took = wait(lambda: 'Hosting the match from slot' in player.log()[mark:], 60, [player])
        check('a. the player takes the match over', took)
        if not took:
            return 1
        moved = wait(lambda: 'house: station 4 put down on the wall' in player.log()[mark:], 30, [player])
        # a second for the house to be packed again (netSyncHouse), then a few more
        time.sleep(5)
        after = player.log()[mark:]
        check("b. it hosts on in the old host's house", "house: hosting on in the old host's house: 3 rooms on 2 floors" in after,
              re.findall(r'house: [^\n]*', after)[:6])
        check('b. ... never "no house" to the peers', 'net: house: none now' not in after)
        check("c. it moves station 4, its own saved stations as they were",
              moved and (player.folder / SAVE).read_bytes() == OWN, (player.folder / SAVE).read_bytes()[:60])
        late.start()
        wait(lambda: late.has('vr: session driven'), 90, [player, late])
        time.sleep(3)
        late.net('join 127.0.0.1')
        check('d. a player joins the new host', wait(lambda: late.has('Connected! Assigned local slot'), 60, [player, late]))
        got = wait(lambda: re.search(r"house: the host's house arrived \(\d+ bytes\): ([^\n]*)", late.log()), 30, [player, late])
        arrived = re.search(r"house: the host's house arrived \(\d+ bytes\): ([^\n]*)", late.log())
        check("d. it gets the old host's house", bool(got and arrived) and '3 rooms on 2 floors' in arrived.group(1),
              arrived.group(1) if arrived else 'none')
        # the bytes as the new host packed them (the old host's house, the stations where they stand)
        sizes = re.findall(r'net: house: packed for the peers \((\d+) bytes\)', player.log())
        size = re.search(r"house: the host's house arrived \((\d+) bytes\)", late.log())
        check("d. ... as the new host packed it", bool(size) and size.group(1) in sizes[-1:], f"{sizes} -> {size.group(1) if size else 'none'}")
        time.sleep(3)
        late.net('play')
        wait(lambda: re.search(PADS, late.log()) or 'a Your House round, but no scan' in late.log(), 120, [player, late])
        time.sleep(2)
        theirs = re.findall(r'house: chosen: ([^\n]*)', late.log())
        mine = re.findall(r'house: chosen: ([^\n]*)', player.log())
        check("d. its round is played in that house, as the new host's is",
              bool(theirs) and bool(mine) and theirs[-1] == mine[-1] and '3 rooms on 2 floors' in theirs[-1],
              f'{theirs[-1:]} vs {mine[-1:]}')
        check('d. ... not the level bare', 'a Your House round, but no scan' not in late.log())
        check('e. the new host and the joiner ran to the end', player.alive() and late.alive())
        late.stop()
        # f. the run lost (the cheat hook's fatal hits) and retried from the pause window
        mark = len(player.log())
        player.net('wave')
        wait(lambda: 'horde: wave 1' in player.log()[mark:], 30, [player])
        end = time.time() + 30
        while time.time() < end and 'every player is down' not in player.log()[mark:]:
            (player.folder / 'gevr_cheat.txt').write_bytes(b'hurt400\n')
            time.sleep(2)
        wait(lambda: 'pause window opens' in player.log()[mark:], 20, [player])
        time.sleep(2)
        (player.folder / 'gevr_script.txt').write_bytes(RETRY.encode())
        wait(lambda: re.search(START, player.log()[mark:]), 90, [player])
        time.sleep(2)
        again = player.log()[mark:]
        spots, start = final_spots(again, 'where the host put it:'), re.findall(START, again)
        check("f. the retry is in the old host's house, on its start",
              '3 rooms on 2 floors' in ''.join(re.findall(r'house: chosen: ([^\n]*)', again))
              and bool(start) and bool(starts) and start[-1][2] == starts[-1][2], f'{start[-1:]} vs {starts[-1:]}')
        check("f. ... the old host's station 5 and the new host's 4 where they were put",
              spots.get(5) == MOVED5 and spots.get(4) == MOVED4, f'4={spots.get(4)}, 5={spots.get(5)}')
        check("f. ... its own saved stations as they were", (player.folder / SAVE).read_bytes() == OWN)
        player.stop()

        # g. no round in the house yet: A's stations saved (A's from above, station 5 moved), B's
        # own for the same house as well (station 5 elsewhere)
        theirs = (host.folder / SAVE).read_bytes()
        (host2.folder / SAVE).write_bytes(theirs)
        own = theirs.splitlines()[0] + b'\n5 2 0 2.500 0.000 2.000 2.500 2.000 0.0000 1.0000\n'
        (player2.folder / SAVE).write_bytes(own)
        check('g. a player joins a Horde on the level', join(host2, player2, check))
        wait(lambda: player2.has('horde: station markers placed'), 90, [host2, player2])
        host2.net('house')
        wait(lambda: player2.has("house: the host's house arrived"), 30, [host2, player2])
        size = re.findall(r"house: the host's house arrived \((\d+) bytes\)", player2.log())
        time.sleep(2)
        mark = len(player2.log())
        host2.stop()
        check('g. it takes the match over', wait(lambda: 'Hosting the match from slot' in player2.log()[mark:], 60, [player2]))
        time.sleep(3)
        packed = re.findall(r'net: house: packed for the peers \((\d+) bytes\)', player2.log()[mark:])
        check("g. ... packs the old host's stations, not its own saved ones", not packed or packed[-1:] == size[-1:], f'{size} -> {packed}')
        player2.net('wave')
        wait(lambda: re.search(START, player2.log()[mark:]), 120, [player2])
        time.sleep(2)
        spots = final_spots(player2.log()[mark:], 'where the host put it:')
        check("g. ... and its round in the house has the old host's station 5", spots.get(5) == MOVED5, spots.get(5))
        check("g. ... its own saved stations as they were", (player2.folder / SAVE).read_bytes() == own)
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
