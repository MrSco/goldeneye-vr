"""Horde in a headset: the figures' house beside the level is not the house of a Your House round.

Online, a headset loads a room for the Diorama's figures beside every level (GEVR_HOUSE_FIGURES
stands in for the headset here). Horde asks the house for its start, its stations and its guards'
ways in, and took that room's: pad ids past the level's own (final review of 0.6.6, 2026-12-23).
Two hidden copies, both with that room, play Horde's first wave on the level itself:

a. neither machine's run is "in the house": the start and the stations are the level's pads;
b. the wave's guards come in, on both machines, and they are killed: the wave ends;
c. copies plucked by the guest in the wave fight in its room, and the wave counts none of it.
"""
# gevr_run_tests: hosts on the game's port
# gevr_run_tests: timeout 600
import re
import shutil
import sys
import tempfile
import time
from pathlib import Path

from test_catch_oddjob_sync import Copy, wait
from test_photo_sync import put
from test_split_playtest import find_build, find_rom

ROOT = Path(__file__).resolve().parents[2]
INI = '[VR]\nFrameRate=60\nMpMode=2\nHordeStage=34\nHordeHouse=0\nHordeStartWave=1\nMpLobby=1\nMpWarmup=0\n'
SENT = r'coop: spawn tx: slot (\d+) chrnum \d+ body \d+ head \d+'


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    root = Path(tempfile.mkdtemp(prefix='gevr-horde-figures-'))
    host, player = Copy(build, rom, root / 'host'), Copy(build, rom, root / 'player')
    both = [host, player]
    failed = []
    for c in both:
        (c.folder / 'goldeneye-vr.ini').write_text(INI)
        c.env['GEVR_HOUSE_FIGURES'] = '1'
        c.cmd += ['--house', str(ROOT / 'port/tests/house_fixture.txt')]

    def check(label, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + label + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(label)

    try:
        host.start()
        wait(lambda: host.has('vr: session driven'), 90, [host])
        time.sleep(3)
        host.net('host horde')
        wait(lambda: host.has('net: Multiplayer server hosted on port'), 90, [host])
        player.start()
        wait(lambda: player.has('vr: session driven'), 90, both)
        time.sleep(3)
        player.net('join 127.0.0.1')
        check('the player joins', wait(lambda: player.has('Connected! Assigned local slot'), 60, both))
        time.sleep(3)
        player.net('play')
        time.sleep(2)
        host.net('start')
        check('a. the run loads on both', wait(lambda: all(re.search(r'horde: \d+ reachable station pads', c.log()) for c in both), 120, both))
        for c in both:
            check(f"a. the figures' house is there on the {c.folder.name}", 'house: online, the figures\' room keeps its pads' in c.log())
            check(f'a. and the run is on the level, not in it, on the {c.folder.name}', not c.has('horde: in the house'),
                  '; '.join(re.findall(r'horde: (?:in the house|\d+ reachable)[^\n]*', c.log())))
        time.sleep(6)
        (host.folder / 'gevr_cheat.txt').write_bytes(b'invincible\n')
        time.sleep(1)
        host.net('wave')
        check("b. the wave's guards come in", wait(lambda: len(re.findall(SENT, host.log())) >= 3, 90, both),
              f'{len(re.findall(SENT, host.log()))} sent')
        put(player, 'gevr_figure.txt', '-2 1.2 1.2;-3 6.2 2.6')
        check('c. the guest plucks two copies', wait(lambda: len(re.findall(r"toys: figure \d+'s copy is \d+", player.log())) == 2, 20, both),
              '; '.join(re.findall(r'toys: figure [^\n]*', player.log())))
        time.sleep(1)
        put(player, 'gevr_cheat.txt', 'tally')
        wait(lambda: player.has('cheathook: tally: done'), 15, both)
        check("c. armed, and their guns are none of the wave's 30", ', armed,' in player.log()
              and player.has("cheathook: tally: 0 of the game's own guns and hats are a copy's"))
        time.sleep(7)
        check('c. the host never hears of it', not host.has('toys: figure'))
        for _ in range(12):
            put(host, 'gevr_cheat.txt', 'kill999999')
            if wait(lambda: host.has('horde: wave 2 guard'), 8, both):
                break
            host.net('wave')
        check('b. killed, the wave ends and the next comes', host.has('horde: wave 2 guard'))
        check('both still running', host.alive() and player.alive())
    finally:
        for c in both:
            c.stop()
    if failed:
        print(f'run folders kept: {root}')
    else:
        shutil.rmtree(root, ignore_errors=True)
    print('FAIL' if failed else "PASS: Horde keeps to the level beside the figures' house")
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
