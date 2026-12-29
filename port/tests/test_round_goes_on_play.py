"""A player who is gone holds up no round, and one who is back in time plays in it.

A guest the host has not heard for six seconds is out of the level, its place kept for twenty more
(net_core.c netAwayTick). A new round began by forgetting that: the one who was gone counted as a
player with the level to load yet, and the rest stood in the warmup for up to 35 s, till its link
ended (code review, 2026-12-28; 0.6.7 let a silent guest go after six).

Three hidden copies of the PC game, as test_kill_feed_sync.py: Alec hosts, Boris and Mishkin join,
and they are in play. Checked:
  a. Mishkin's game stands still for 14 s, and Alec starts the round again meanwhile: Mishkin, back,
     loads it and is in it, a player and not a watcher, with its host and in its own slot
  b. Mishkin's game ends with no goodbye (killed), and Alec starts the round again: Alec and Boris
     are in play before Mishkin's place is given up (it was the giving up that let them start).
# gevr_run_tests: hosts on the game's port
Needs a PC build (GEVR_PC_BUILD) and the ROM (GEVR_GE_ROM). About two and a half minutes.
"""
import re
import sys
import tempfile
import time
from pathlib import Path

from test_catch_oddjob_sync import Copy, wait
from test_split_playtest import find_build, find_rom

INI = ('[VR]\nFrameRate=60\nMpMode=0\nMpScenario=0\nMpBotMode=0\nMpStage=27\nMpLength=2\n'
       'MpLobby=1\nMpWarmup=0\nMpChr=0\nMpOutfit=0\nMpHead=0\nMpMaxPlayers=4\nPlayerName={}\n')
INTO_PLAY = r'round: loaded, into play \((\d+) players\)'


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    root = Path(tempfile.mkdtemp(prefix='gevr-round-goes-on-'))
    names = ('Alec', 'Boris', 'Mishkin')
    alec, boris, mishkin = everyone = [Copy(build, rom, root / n) for n in names]
    for c, name in zip(everyone, names):
        (c.folder / 'goldeneye-vr.ini').write_text(INI.format(name))
    failed = []

    def check(label, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + label + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(label)
        return ok

    def since(c, mark):
        return c.log()[mark:]

    def practice(copies):
        """Alec's START in a round: the next map loads into its warmup, where another START is a round's"""
        loaded = 'stage: loading: lvlStageLoad done'
        before = {c: c.log().count(loaded) for c in copies}
        alec.net('start')
        return wait(lambda: all(c.log().count(loaded) > before[c] for c in copies), 60, copies)

    def start_again(who, copies, missing=None):
        """Alec's START with Boris READY, from the warmup; the seconds until the round is in play (its
        countdown is ten of them), or None"""
        boris.net('play')
        time.sleep(1.5)
        mark, t = len(alec.log()), time.time()
        alec.net('start')
        if missing:
            missing()
        ok = wait(lambda: re.search(INTO_PLAY, since(alec, mark)), 90, copies)
        took = time.time() - t
        print(f'   {who}: in play after {took:.0f} s' if ok else f'   {who}: not in play after {took:.0f} s', flush=True)
        return (took if ok else None), mark

    try:
        for c in everyone:
            c.start()
        wait(lambda: all(c.has('vr: session driven') for c in everyone), 120, everyone)
        time.sleep(3)
        alec.net('host deathmatch')
        check('Alec hosts and opens the lobby', wait(lambda: alec.has('net: Multiplayer server hosted on port')
                                                     and alec.has('net: config applied: the pre-match lobby'), 90, everyone))
        for c, slot in ((boris, 1), (mishkin, 2)):
            c.net('join 127.0.0.1')
            if not check(f'slot {slot} joins', wait(lambda: c.has(f'Connected! Assigned local slot: {slot}'), 60, everyone)):
                return 1
        time.sleep(6)   # they load the lobby
        boris.net('play')
        mishkin.net('play')
        time.sleep(2)
        alec.net('start')
        if not check('the match starts with three', wait(lambda: alec.has('round: loaded, into play (3 players)'), 150, everyone)):
            return 1
        time.sleep(4)

        # a. gone for 14 s over the start of a round: its countdown and the host's load
        check('the next round\'s warmup', practice(everyone))
        time.sleep(3)
        mishkin.net('play')
        time.sleep(1)
        theirs = len(mishkin.log())
        whole, mark = start_again('a', everyone, lambda: (mishkin.folder / 'gevr_script.txt').write_text('0 stall 14000\n'))
        check('a. the host misses Mishkin', 'notice: Mishkin LOST CONNECTION' in since(alec, mark))
        check('a. Alec and Boris play on without waiting for it', whole and whole <= 40, f'{whole:.0f} s' if whole else 'never')
        sees = r'net: remote 0 at .* (on|off) screen'
        time.sleep(3)
        back = len(mishkin.log())
        check('a. Mishkin is in it', wait(lambda: re.search(sees, since(mishkin, back)), 40, everyone))
        said = since(mishkin, theirs)
        check('a. a player in it, not a watcher', 'YOU PLAY NEXT ROUND' not in said)
        check('a. with its host, and in its own slot', not re.search(r'takes the match over|YOU ARE THE HOST NOW|going back to it', said)
              and 'Assigned local slot' not in said)
        check('a. and the host has not let it go', 'Mishkin DISCONNECTED' not in since(alec, mark))

        # b. gone for good
        check('and the warmup after it', practice(everyone))
        time.sleep(3)
        mark = len(alec.log())
        mishkin.stop()
        two = [alec, boris]
        check('b. the host misses Mishkin', wait(lambda: 'notice: Mishkin LOST CONNECTION' in since(alec, mark), 20, two))
        lost, missed = time.time(), mark
        took, mark = start_again('b', two)
        gone = r'Slot 2 was not heard again: dropping'
        # its place goes 20 s after it was missed; START's countdown is 10
        check('b. Alec and Boris play on without waiting for it, its place still kept', took and not re.search(gone, since(alec, missed).split(
            'round: loaded, into play')[0]), f'{took:.0f} s' if took else 'never')
        check('b. and its place is given up when it would have been', wait(lambda: re.search(gone, since(alec, missed)),
                                                                           max(1.0, 30 - (time.time() - lost)), two))
        time.sleep(2)
        check('Alec and Boris ran to the end', alec.alive() and boris.alive())
    finally:
        for c in everyone:
            c.stop()
    print('PASS' if not failed else f'FAIL: {len(failed)} check(s) (logs in {root})')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
