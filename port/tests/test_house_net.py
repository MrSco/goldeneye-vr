"""The host's house to its joiners (docs/house-mixed-reality.md, step 8; net_core.c NET_MSG_HOUSE):
two hidden copies of the PC game.
# gevr_run_tests: hosts on the game's port

Copy A hosts Horde with YOUR HOUSE on, in the test house (port/tests/house_fixture.txt, three
rooms on two floors). Copy B joins with a house of its own, one room (as a player's own scan
would be; read only when a round asks for it, so a joiner never loads it). Checked:

  a. the host packs its house for the peers, and the whole of it reaches the joiner;
  b. the joiner's round is played in the host's house, not its own: the same rooms, the same
     floor pads and spawn pads Horde finds there, the wall buys and box on the same spots;
  c. a wall buy the host carries to the kitchen wall in the setup break (the GEVR_HOUSE_MOVE
     hook, as a hand would) goes there on the joiner's screen too;
  d. both copies ran to the end.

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
OWN = ('gevr-house 1\nroom 0.000 2.500 4 0.000 0.000 3.000 0.000 3.000 3.000 0.000 3.000\n'
       'wall 0 0.000 0.000 3.000 0.000 0.000 2.500 0\nwall 0 3.000 0.000 3.000 3.000 0.000 2.500 0\n'
       'wall 0 3.000 3.000 0.000 3.000 0.000 2.500 0\nwall 0 0.000 3.000 0.000 0.000 0.000 2.500 0\n'
       'opening 0 door 1.000 0.000 1.900 0.000 0.000 2.000\n')


def final_spots(log, moved):
    """station k -> (kind, room, x, y, z) as it stands at the end of the last round in log"""
    picks = re.findall(r'house: (box spot|wall buy) (\d+) on the (\w+) in room (\d+) at ([\d.-]+) ([\d.-]+) ([\d.-]+)', log)[-12:]
    spots = {}
    for i, (_, _, kind, room, x, y, z) in enumerate(picks):
        spots[i] = (kind, room, x, y, z)
    last = log.rfind('house: box spot 0 on the')
    for k, kind, room, x, y, z in re.findall(r'house: station (\d+) ' + moved + r' the (\w+) in room (\d+) at ([\d.-]+) ([\d.-]+) ([\d.-]+)', log[max(last, 0):]):
        spots[int(k)] = (kind, room, x, y, z)
    return spots


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    root = Path(tempfile.mkdtemp(prefix='gevr-house-net-'))
    host, player = Copy(build, rom, root / 'host'), Copy(build, rom, root / 'player')
    (root / 'host' / 'goldeneye-vr.ini').write_text(INI.format(1))
    (root / 'player' / 'goldeneye-vr.ini').write_text(INI.format(0))
    host.cmd += ['--house', str(ROOT / 'port/tests/house_fixture.txt')]
    host.env['GEVR_HOUSE_MOVE'] = '4 7.75 1.4 0.8'
    own = root / 'player' / 'own_house.txt'
    own.write_text(OWN)
    player.cmd += ['--house', str(own)]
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
        check('a. the host packs its house', wait(lambda: host.has('net: house: packed for the peers'), 30, [host]))
        player.start()
        wait(lambda: player.has('vr: session driven'), 90, both)
        time.sleep(3)
        player.net('join 127.0.0.1')
        joined = wait(lambda: player.has('Connected! Assigned local slot'), 60, both)
        check('the player joins', joined)
        if joined:
            # the host packs again as its stations change (the round picks them, a player moves
            # one): what arrives is one of its packs, whole
            arrived = wait(lambda: re.search(r"house: the host's house arrived \((\d+) bytes\)", player.log()), 30, both)
            sizes = re.findall(r'net: house: packed for the peers \((\d+) bytes\)', host.log())
            got = re.search(r"house: the host's house arrived \((\d+) bytes\)", player.log())
            check("a. the joiner gets all of it", bool(arrived and got) and got.group(1) in sizes,
                  f"{sizes} -> {got.group(1) if got else 'none'}")
            time.sleep(3)
            player.net('play')
            time.sleep(2)
            host.net('start')
            # the joiner's round: the host's house, Horde's pads in it
            pads = r'horde: in the house, (\d+) floor pads, (\d+) spawn pads'
            wait(lambda: re.search(pads, player.log()), 120, both)
            time.sleep(2)
            mine = re.findall(r'house: chosen: ([^\n]*)', player.log())
            theirs = re.findall(r'house: chosen: ([^\n]*)', host.log())
            check("b. the joiner's round is in the host's house", bool(mine) and bool(theirs) and mine[-1] == theirs[-1]
                  and '3 rooms on 2 floors' in mine[-1], f'{mine[-1:]} vs {theirs[-1:]}')
            check("b. not the joiner's own one-room house", not any('1 rooms on 1 floors' in m for m in mine), str(mine))
            hp, pp = re.findall(pads, host.log()), re.findall(pads, player.log())
            check('b. the same floor and spawn pads there', bool(pp) and bool(hp) and pp[-1] == hp[-1], f'{pp[-1:]} vs {hp[-1:]}')
            # where each station stands at the end on each screen: the round's pick (12 lines, the
            # box spots then the wall buys), then each move the host made or sent; the joiner may
            # load after the move and pick it up with the rest, or get it live
            put = wait(lambda: re.search(r'house: station 4 put down on the wall in room 1 at 7\.70 1\.40 0\.80', host.log()), 60, both)
            check('c. the host carries a wall buy to the kitchen wall', put is not None)
            time.sleep(3)
            hf, pf = final_spots(host.log(), 'put down on'), final_spots(player.log(), 'where the host put it:')
            check('b. the wall buys and box on the same spots', len(hf) == 12 and hf == pf,
                  ', '.join(f'{k}: {hf.get(k)} vs {pf.get(k)}' for k in range(12) if hf.get(k) != pf.get(k)))
            check("c. it goes there on the joiner's screen too", pf.get(4) == ('wall', '1', '7.70', '1.40', '0.80'), str(pf.get(4)))
            # the joiner's markers stand where its stations are: placed after the move came, or again
            log = player.log()
            came = max(log.rfind("house: station 4 where the host put it"), log.rfind('house: wall buy 0 on the wall in room 1 at 7.70 1.40 0.80'))
            check("c. the joiner's markers move with it", came >= 0 and log.rfind('horde: station markers placed') > came)
        check('d. both copies ran to the end', host.alive() and player.alive())
    finally:
        for c in both:
            c.stop()
    if failed:
        print(f'run folder kept: {root}')
    else:
        shutil.rmtree(root, ignore_errors=True)
    print('FAIL' if failed else "PASS: the joiners play in the host's house")
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
