"""Horde: a player who leaves the game while down and joins again waits for the wave's end
(docs/spectator.md, net_core.c netHordeNoteLeftDown / netHordeRejoinHeld): two hidden copies of
the PC game.
# gevr_run_tests: hosts on the game's port

Owner 2026-12-08, of the rule that one who goes to watch while down plays again only at the
wave's end: "And also if they leave the game entirely and then rejoin the match, it will make them
wait until the next wave, right?" Until then an arrival mid-wave played as soon as it had loaded,
so quitting while down and joining again was a free revive.

Copy A hosts Horde (wave 1, invincible: with no guard killed the wave goes on); copy B joins and
plays. Once the wave's guards are in, B takes fatal hits (the gevr_cheat.txt hook "hurt400") until
it is down, then its game is killed. B starts again and joins again. Checked:

  a. B is down mid-wave;
  b. the host notes it left the run while down;
  c. B is back in the match, its stage loaded;
  d. it does not play mid-wave (watches, held for the wave's end);
  e. the run goes on and both copies ran to the end.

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
    root = Path(tempfile.mkdtemp(prefix='gevr-horde-rejoin-'))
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
            down = f'coop: local slot {slot} is down'
            end = time.time() + 40
            while time.time() < end and not player.has(down):
                # a hit lands only out of the last one's flash (record_damage_kills): again until down
                (player.folder / 'gevr_cheat.txt').write_bytes(b'hurt400\n')
                time.sleep(2)
            check('a. the joiner is down mid-wave', player.has(down))
            time.sleep(2)
            player.stop()   # the game quit outright, down
            noted = wait(lambda: host.has('left the run while down'), 40, [host])
            check("b. the host notes it left the run while down, back only at the wave's end", bool(noted))
            mark = len(host.log())
            for name in ('gevr.log', 'vr_debug.txt', 'out.txt'):
                (player.folder / name).unlink(missing_ok=True)
            player.start()
            wait(lambda: player.has('vr: session driven'), 90, both)
            time.sleep(3)
            player.net('join 127.0.0.1')
            back = wait(lambda: re.search(SLOT, player.log()), 20, both)
            if not back:
                # a relaunched copy's first connect can go unanswered on the loopback (the
                # host logged no "A peer connected" once, 2026-12-08); a player tries again
                wait(lambda: player.has('Peer timed out'), 15, both)
                time.sleep(2)
                player.net('join 127.0.0.1')
                back = wait(lambda: re.search(SLOT, player.log()), 40, both)
            check('c. it joins again', bool(back))
            slot2 = int(re.search(SLOT, player.log()).group(1)) if back else -1
            # the joiner is told once its stage is in (net_core.c netTakeJoinedInProgress)
            loaded2 = wait(lambda: player.has('late join:'), 90, both)
            check('c. its stage loaded', bool(loaded2))
            time.sleep(15)
            hlog = host.log()[mark:]
            plays = re.findall(rf'plays (?:the run )?from now \(slot {slot2}, mid-wave\)', hlog)
            check("d. it does not play mid-wave: held for the wave's end", not plays, f'{plays}')
            check('e. the run goes on', 'every player is down' not in host.log())
        check('e. both copies ran to the end', host.alive() and player.alive())
    finally:
        for c in both:
            c.stop()
    if failed:
        print(f'run folder kept: {root}')
    else:
        shutil.rmtree(root, ignore_errors=True)
    print('FAIL' if failed else "PASS: one that left the game while down and joined again waits for the wave's end")
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
