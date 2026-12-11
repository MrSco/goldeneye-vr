"""A spectator sees each player's health and armour (docs/spectator.md): two hidden copies of
the PC game.
# gevr_run_tests: hosts on the game's port

Owner 2026-12-09: "why can't we see the health of players in spectator diorama views? seems like
an important stat about their status (armor too)". The watch's labels, scoreboard and card (and a
headset's board and tags) draw a health bar over an armour bar; gevr_spectator.c logs each
player's two as the watch sees them when they change ("spectator: slot N health H armour A").

Copy A hosts Horde, copy B joins, plays, and once the run is in goes to watch (the gevr_net.txt
hook "watch"). The wave starts (nobody is hurt in the setup break); A takes a hit (the cheat
hook's "hurt"), then the cheat "armor" (GoldenEye's 2x armour), then another hit. Checked:

  a. B watches, from the Diorama;
  b. it sees A whole: health 100, no armour;
  c. a hit: B sees A's health drop;
  d. A's armour on: B sees armour 100;
  e. another hit: B sees the armour drop, the health kept;
  f. both copies ran to the end; a shot of B's Diorama with the bars (vitals.bmp).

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
from test_house_horde import RESUME
from test_split_playtest import find_build, find_rom

INI = '[VR]\nFrameRate=60\nMpMode=2\nHordeStage=34\nHordeHouse=0\nHordeStartWave=1\nMpLobby=1\nMpWarmup=0\n'
SLOT = r'Connected! Assigned local slot: (\d+)'
VIT = r'spectator: slot 0 health (\d+) armour (\d+)'


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    root = Path(tempfile.mkdtemp(prefix='gevr-spec-vitals-'))
    host, player = Copy(build, rom, root / 'host'), Copy(build, rom, root / 'player')
    for c in (host, player):
        (c.folder / 'goldeneye-vr.ini').write_text(INI)
    both = [host, player]
    failed = []

    def check(label, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + label + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(label)

    def seen(since):
        """the host's health and armour as the watch logged them since a mark"""
        return [(int(h), int(a)) for h, a in re.findall(VIT, player.log()[since:])]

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
        if loaded:
            time.sleep(8)
            player.net('watch')
            check('a. the joiner watches, from the Diorama',
                  bool(wait(lambda: player.has('spectator: watching, from the Diorama (flat screen)'), 30, both)))
            check('b. it sees the host whole: health 100, no armour',
                  bool(wait(lambda: (100, 0) in seen(0), 10, both)), str(seen(0)[-3:]))
            # nobody is hurt in the setup break (net_core.c netDamageAllowed): the wave on, then the
            # host's window (up over it) away by its Resume
            host.net('wave')
            wait(lambda: 'coop: spawn tx' in host.log(), 60, both)
            (host.folder / 'gevr_script.txt').write_text(RESUME)
            time.sleep(3)
            mark = len(player.log())
            (host.folder / 'gevr_cheat.txt').write_bytes(b'hurt20\n')
            check('c. a hit: the watch sees the health drop',
                  bool(wait(lambda: any(0 < h < 100 and a == 0 for h, a in seen(mark)), 15, both)), str(seen(mark)[-3:]))
            hurt = seen(mark)[-1][0] if seen(mark) else -1
            time.sleep(3)   # past the hit's moment (GoldenEye takes no second one while it shows)
            mark = len(player.log())
            (host.folder / 'gevr_cheat.txt').write_bytes(b'armor\n')
            check("d. the host's armour on: the watch sees armour 100",
                  bool(wait(lambda: (hurt, 100) in seen(mark), 15, both)), str(seen(mark)[-3:]))
            mark = len(player.log())
            (host.folder / 'gevr_cheat.txt').write_bytes(b'hurt20\n')
            check('e. another hit: the watch sees the armour drop, the health kept',
                  bool(wait(lambda: any(h == hurt and 0 < a < 100 for h, a in seen(mark)), 15, both)), str(seen(mark)[-3:]))
            # the watch's own window is up over the break's end too: its Resume, then the shot
            (player.folder / 'gevr_script.txt').write_text(RESUME + '3500 shot vitals\n')
            shot = player.folder / 'shots' / 'vitals.bmp'
            check("f. a shot of the watch's Diorama", bool(wait(lambda: shot.exists(), 15, both)), str(shot))
            if shot.exists() and os.environ.get('GEVR_SHOT_DIR'):   # kept for a look (the runner deletes the rest)
                shutil.copy(shot, os.environ['GEVR_SHOT_DIR'])
        check('f. both copies ran to the end', host.alive() and player.alive())
    finally:
        for c in both:
            c.stop()
    if failed:
        print(f'run folder kept: {root}')
    else:
        print(f'shot: {root / "player" / "shots" / "vitals.bmp"}')
    print('FAIL' if failed else "PASS: a spectator sees each player's health and armour")
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
