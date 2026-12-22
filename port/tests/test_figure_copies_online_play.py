"""The Diorama's copies online touch nothing of the match, played by two hidden copies of the game.

Owner, 2026-12-22: "little toy matches in the diorama on the side that don't affect the main online
game". Copies: src/game/gevr_toys.c.

a. co-op (tools/gevr_coop_playtest.py --scenario toys): the client, then the host, takes copies of
   two guards and of both players into its own room and they fight to the death; on both machines
   the same guards live, nobody has a kill or a wound, the same guns lie about, the other machine
   never hears of it, and the host's next guards come to both;
b. deathmatch, two players: one takes copies of both and, no guard about, they fight each other,
   as a deathmatch; no kill counts and nobody is hurt on either machine.
"""
# gevr_run_tests: only on windows (tools/gevr_coop_playtest.py reads the hidden windows' titles (user32))
# gevr_run_tests: hosts on the game's port
# gevr_run_tests: timeout 900
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from test_catch_oddjob_sync import Copy, wait
from test_photo_sync import put
from test_split_playtest import find_build, find_rom

ROOT = Path(__file__).resolve().parents[2]
INI = ('[VR]\nFrameRate=60\nMpMode=0\nMpScenario=0\nMpBotMode=0\nMpBotCount=0\nMpStage=27\nMpLength=0\nMpLobby=1\nMpWarmup=0\nMpChr=0\n')


def deathmatch(build, rom, root, check):
    host, player = Copy(build, rom, root / 'host'), Copy(build, rom, root / 'player')
    both = [host, player]
    for c in both:
        (c.folder / 'goldeneye-vr.ini').write_text(INI)
        c.env['GEVR_HOUSE_FIGURES'] = '1'
        c.cmd += ['--house', str(ROOT / 'port/tests/house_fixture.txt')]

    def tally(c):
        mark = len(c.log())
        put(c, 'gevr_cheat.txt', 'tally')
        wait(lambda: 'cheathook: tally: done' in c.log()[mark:], 15, both)
        return re.findall(r'cheathook: tally: (player .*)', c.log()[mark:])

    try:
        host.start()
        wait(lambda: host.has('vr: session driven'), 90, [host])
        time.sleep(3)
        host.net('host deathmatch')
        wait(lambda: host.has('net: Multiplayer server hosted on port')
             and host.has('net: config applied: the pre-match lobby'), 90, [host])
        player.start()
        wait(lambda: player.has('vr: session driven'), 90, both)
        time.sleep(3)
        player.net('join 127.0.0.1')
        check('b. the player joins', wait(lambda: player.has('Connected! Assigned local slot'), 60, both))
        time.sleep(8)
        player.net('play')
        time.sleep(2)
        host.net('start')
        check('b. the match starts', wait(lambda: all(len(set(re.findall(r'look: player (\d+) \(look \d+\) wears body', c.log()))) >= 2
                                                      for c in both), 120, both))
        time.sleep(6)
        before = {c.folder.name: tally(c) for c in both}
        put(player, 'gevr_figure.txt', '-2 1.2 1.2;-3 6.2 2.6')
        check('b. copies of both players', wait(lambda: len(re.findall(r"toys: figure \d+'s copy is \d+", player.log())) == 2, 20, both),
              '; '.join(re.findall(r"toys: figure .*", player.log())))
        check('b. they fight each other, as a deathmatch', wait(lambda: player.has('toys: copy 800 fights 801')
                                                                and player.has('toys: copy 801 fights 800'), 20, both))
        check('b. to the death', wait(lambda: re.search(r'toys: copy \d+ is killed by \d+', player.log()), 150, both))
        time.sleep(2)
        for c in both:
            after = tally(c)
            check(f'b. no kill and no wound on the {c.folder.name}', after == before[c.folder.name] and len(after) >= 2, str(after))
        check('b. the host never hears of it', not host.has('toys: figure') and not re.search(r'net: kill:', host.log()))
        check('b. both still running', host.alive() and player.alive())
    finally:
        for c in both:
            c.stop()


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    code = subprocess.call([sys.executable, str(ROOT / 'tools' / 'gevr_coop_playtest.py'), str(Path(build).parent if Path(build).is_file() else build),
                            '--scenario', 'toys', '--rom', str(rom)], cwd=ROOT)
    check('a. co-op: the toys scenario', code == 0, f'exit code {code}')
    root = Path(tempfile.mkdtemp(prefix='gevr-figure-copies-online-'))
    deathmatch(build, rom, root, check)
    if failed:
        print(f'run folders kept: {root}')
    else:
        shutil.rmtree(root, ignore_errors=True)
    print('FAIL' if failed else 'PASS: the copies touch nothing of the match')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
