"""Horde: a player watches at once and plays again at once, mid-wave; one that was down when it
went to watch plays again only at the wave's end (docs/spectator.md, net_core.c netHordeMaySwitch,
netHordeHeldOut): two hidden copies of the PC game.
# gevr_run_tests: hosts on the game's port

Owner 2026-12-08: "Make sure that if the player goes down. They don't have to wait to get
brought back up or for the round to end, to become a spectator, they should be able to quit and
become a spectator, at any time, and be able to join at any time. back in." Until then both
switches waited for the wave's end. Then: "We gotta be careful that you can't exploit it by
leaving as a spectator and then rejoining. If you're down".

Copy A hosts Horde (wave 1, invincible: the run goes on, and with no guard killed the wave does
too); copy B joins and plays. Once the wave's guards are in, B's Player tab rows (the gevr_net.txt
hook: "watch", then "play"), first while up, then after fatal hits (the gevr_cheat.txt hook
"hurt400") have it down. Checked:

  a. up, B's WATCH NOW (the Player tab's row) makes it a spectator at once, mid-wave;
  b. its PLAY NOW (the Player tab's row) brings it back at once, mid-wave, beside A;
  c. down, its WATCH NOW makes it a spectator at once too;
  d. it is down no more, on both copies, and nobody is told it is BACK UP (no revive);
  e. its PLAY then waits for the wave's end (no free revive), the READY kept;
  f. the run goes on (not every player down) and both copies ran to the end.

The release at the wave's end is test_multiplayer's test_horde_switches_at_once.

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

INI = '[VR]\nFrameRate=60\nMpMode=2\nHordeStage=34\nHordeHouse=0\nHordeStartWave=1\nMpLobby=1\nMpWarmup=0\n'
SENT = r'coop: spawn tx: slot (\d+) chrnum \d+ body \d+ head \d+'
SLOT = r'Connected! Assigned local slot: (\d+)'



def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    root = Path(tempfile.mkdtemp(prefix='gevr-horde-watch-'))
    host, player = Copy(build, rom, root / 'host'), Copy(build, rom, root / 'player')
    for c in (host, player):
        (c.folder / 'goldeneye-vr.ini').write_text(INI)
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
        joined = wait(lambda: re.search(SLOT, player.log()), 60, both)
        check('the player joins', bool(joined))
        slot = int(re.search(SLOT, player.log()).group(1)) if joined else -1
        time.sleep(3)
        player.net('play')
        time.sleep(2)
        host.net('start')
        loaded = wait(lambda: re.search(r'horde: \d+ reachable station pads', host.log()), 120, both)
        check('the run loads', bool(loaded))
        if loaded and slot >= 0:
            time.sleep(8)
            (host.folder / 'gevr_cheat.txt').write_bytes(b'invincible\n')
            time.sleep(1)
            host.net('wave')
            check('the wave sends guards', bool(wait(lambda: len(re.findall(SENT, host.log())) >= 3, 90, both)))
            time.sleep(4)
            watch = f'watches the run from now (slot {slot}, mid-wave)'
            play = f'stops watching and plays the run from now (slot {slot}, mid-wave)'
            # 1. up: WATCH NOW and PLAY NOW, each at once
            asked = time.time()
            player.net('watch')
            watched = wait(lambda: host.has(watch), 20, both)
            check("a. an up player's WATCH NOW makes it a spectator at once, mid-wave", bool(watched),
                  f'{time.time() - asked:.1f} s')
            check("a. by the Player tab's row", "nethook: watch next round (the Player tab's row)" in player.hooks())
            time.sleep(4)
            player.net('play')
            back = wait(lambda: host.has(play), 20, both)
            check('b. its PLAY NOW brings it back at once, mid-wave', bool(back))
            # its first READY was the lobby's, before the run
            # its watch made it unhurt and empty-handed: given back (net_player_sync.c netSpectatorFrame)
            check('b. hurt again, its guns back', bool(wait(lambda: player.has(f'spectator: slot {slot} plays again: hurt again'), 10, both)))
            check("b. by the Player tab's row",
                  player.hooks().count("nethook: ready (play next round) (the Player tab's row)") >= 2 and
                  'no Player tab row' not in player.hooks())
            check('b. beside the host', bool(wait(lambda: player.has('coop: placed beside slot'), 15, both)))
            # 2. down: WATCH NOW at once, but back only at the wave's end
            time.sleep(4)
            down = f'coop: local slot {slot} is down'
            end = time.time() + 40
            while time.time() < end and not player.has(down):
                # a hit lands only out of the last one's flash (record_damage_kills): again until down
                (player.folder / 'gevr_cheat.txt').write_bytes(b'hurt400\n')
                time.sleep(2)
            check('c. the joiner is down mid-wave', player.has(down))
            player.net('watch')
            check("c. a downed player's WATCH NOW makes it a spectator at once, mid-wave",
                  bool(wait(lambda: host.log().count(watch) >= 2, 20, both)))
            no_more = f"coop: slot {slot} watches: down no more (it plays again at the wave's end)"
            check('d. down no more, on the joiner', bool(wait(lambda: player.has(no_more), 10, both)))
            check('d. and on the host', host.has(no_more))
            time.sleep(3)
            player.net('play')
            time.sleep(12)
            check("e. its PLAY waits for the wave's end (no free revive)", host.log().count(play) == 1,
                  f'{host.log().count(play)} mid-wave returns')
            check('e. its READY is kept', player.hooks().count("nethook: ready (play next round) (the Player tab's row)") >= 3)
            hlog, plog = host.log(), player.log()
            check('d. nobody told it is BACK UP (no revive)',
                  f'coop: slot {slot} up' not in hlog and f'coop: slot {slot} up' not in plog)
            check('f. the run goes on', 'every player is down' not in hlog)
        check('f. both copies ran to the end', host.alive() and player.alive())
    finally:
        for c in both:
            c.stop()
    if failed:
        print(f'run folder kept: {root}')
    else:
        shutil.rmtree(root, ignore_errors=True)
    print('FAIL' if failed else "PASS: Horde's WATCH and PLAY at once mid-wave; a downed player's PLAY waits for the wave's end")
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
