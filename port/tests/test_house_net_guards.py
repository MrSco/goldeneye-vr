"""Horde in the host's house: every guard the host sends is made on the joiner's screen
(docs/house-mixed-reality.md step 8, net_coop.c coopMakeSpawn): two hidden copies of the PC game.
# gevr_run_tests: hosts on the game's port

Owner 2026-12-08, his Quest hosting Horde in his house with a PC joined: "the enemies don't show
on the radar or can be seen by the PC person, but they can shoot them". The PC's log had "spawn rx:
host slot 4 body 2 head 57: could not be made here" for 8 of the round's first 9 guards. The joiner
finds the floor under the host's spawn spot itself, and a guard set on a house floor stands on it
exactly: a floor search that takes only floors at or under the spot missed it by a rounding.

Copy A hosts Horde with YOUR HOUSE on in the test house (port/tests/house_fixture.txt, three rooms
on two floors), its floors set at a scan's odd heights (a few millimetres off the even ones, as
the owner's rooms read: -0.002, 0.023, 2.813); GEVR_HOUSE_PRIVATE=<scan> plays a real one
instead. From the swarm wave (5: many guards, from every way in). Copy B joins and plays. Checked:

  a. the host sends guards;
  b. the joiner makes every one of them (a guard of its own for each host slot), and says of
     none that it could not be made;
  c. both copies ran to the end.

The windows stay hidden and silent, and nothing goes online (GEVR_TEST_LOOPBACK=1). Needs a PC
build and the ROM.
"""
import os
import re
import shutil
import sys
import tempfile
import time
from pathlib import Path

from test_catch_oddjob_sync import Copy, wait
from test_split_playtest import find_build, find_rom

ROOT = Path(__file__).resolve().parents[2]
PRIVATE = os.environ.get('GEVR_HOUSE_PRIVATE')
# the fixture's three floors (0, 0, 2.8 m) at a scan's odd heights
FLOORS = ('-0.002', '0.023', '2.813')
INI = '[VR]\nFrameRate=60\nMpMode=2\nHordeStage=34\nHordeHouse={}\nHordeStartWave=5\nHouseWarned=1\nMpLobby=1\nMpWarmup=0\n'
STARTS = r'horde: in the house, \d+ floor pads, \d+ spawn pads \(\d+ inside them\), Bond starts on pad (\d+)'
SENT = r'coop: spawn tx: slot (\d+) chrnum \d+ body \d+ head \d+'
MADE = r'coop: spawn rx: host slot (\d+) is slot \d+ here'
LOST = r'coop: spawn rx: host slot (\d+) body \d+ head \d+: could not be made here'


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    root = Path(tempfile.mkdtemp(prefix='gevr-house-guards-'))
    host, player = Copy(build, rom, root / 'host'), Copy(build, rom, root / 'player')
    (root / 'host' / 'goldeneye-vr.ini').write_text(INI.format(1))
    (root / 'player' / 'goldeneye-vr.ini').write_text(INI.format(0))
    house = PRIVATE
    if not house:
        lines, k = [], 0
        for line in (ROOT / 'port/tests/house_fixture.txt').read_text().splitlines():
            if line.startswith('room ') and k < len(FLOORS):
                parts = line.split(' ')
                parts[1] = FLOORS[k]
                k += 1
                line = ' '.join(parts)
            lines.append(line)
        house = str(root / 'house.txt')
        Path(house).write_text('\n'.join(lines) + '\n')
    host.cmd += ['--house', house]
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
        check('the player joins', wait(lambda: player.has('Connected! Assigned local slot'), 60, both))
        time.sleep(3)
        player.net('play')
        time.sleep(2)
        host.net('start')
        loaded = wait(lambda: re.search(STARTS, host.log()) and re.search(STARTS, player.log()), 120, both)
        check('both load the house round', bool(loaded))
        if loaded:
            time.sleep(4)
            for c in both:
                (c.folder / 'gevr_cheat.txt').write_bytes(b'invincible\n')
            time.sleep(1)
            host.net('wave')
            # the swarm wave: its guards come in a few seconds once the countdown ends
            wait(lambda: len(re.findall(SENT, host.log())) >= 12, 90, both)
            time.sleep(5)
            sent = sorted(set(int(s) for s in re.findall(SENT, host.log())))
            plog = player.log()
            made = set(int(s) for s in re.findall(MADE, plog))
            lost = sorted(set(int(s) for s in re.findall(LOST, plog)))
            check('a. the host sends guards', len(sent) >= 4, f'{len(sent)} host slots')
            check('b. the joiner makes every guard the host sent', bool(sent) and all(s in made for s in sent),
                  f'not made: {[s for s in sent if s not in made]}')
            check('b. none could not be made', not lost, f'host slots {lost}')
        check('c. both copies ran to the end', host.alive() and player.alive())
    finally:
        for c in both:
            c.stop()
    if failed:
        print(f'run folder kept: {root}')
    else:
        shutil.rmtree(root, ignore_errors=True)
    print('FAIL' if failed else "PASS: the joiner makes every guard of the host's house round")
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
