"""A guest that has loaded the level long before its host waits for it.

A level's load stands still on every machine for its own time, and says nothing meanwhile. A
guest's load of five seconds and more counted as a stop of its game (net_core.c netNoteStall),
and three seconds without a word from a host still loading as a host it had lost: it went back
to it, and the host, reading the old link's last words and the new one's first together, gave it
another slot, which a guest in a level leaves the match over (code review, 2026-12-28).

Two hidden copies of the PC game, as test_kill_feed_sync.py. GEVR_TEST_LOAD_MS (boss.c) makes the
guest's levels take 6 s more and the host's 22: longer than the ten seconds' silence a guest in a
level gives its host, too. Checked:
  a. the host loads on for 12 s and more after the guest is done
  b. the guest never looked for its host, nor became one, nor lost its link
  c. it is in the match on the link and in the slot it came with, and each sees the other
# gevr_run_tests: hosts on the game's port
Needs a PC build (GEVR_PC_BUILD) and the ROM (GEVR_GE_ROM). About a minute and a half.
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
LOST = r'going back to it|takes the match over|YOU ARE THE HOST NOW|Peer timed out|Could not go back|Host sent nothing'


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    root = Path(tempfile.mkdtemp(prefix='gevr-slow-host-'))
    host, guest = Copy(build, rom, root / 'host'), Copy(build, rom, root / 'guest')
    both = [host, guest]
    for c, name, ms in ((host, 'Alec', 22000), (guest, 'Boris', 6000)):
        (c.folder / 'goldeneye-vr.ini').write_text(INI.format(name))
        c.env['GEVR_TEST_LOAD_MS'] = str(ms)
    failed = []

    def check(label, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + label + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(label)

    try:
        for c in both:
            c.start()
        wait(lambda: all(c.has('vr: session driven') for c in both), 90, both)
        time.sleep(3)
        host.net('host deathmatch')
        check('the host hosts and opens the lobby', wait(lambda: host.has('net: Multiplayer server hosted on port')
                                                         and host.has('net: config applied: the pre-match lobby'), 90, both))
        guest.net('join 127.0.0.1')
        check('the guest joins', wait(lambda: guest.has('Connected! Assigned local slot'), 60, both))
        time.sleep(6)   # it loads the lobby
        guest.net('play')
        time.sleep(2)
        host.net('start')
        slow = 'stage: loading: a test\'s {} ms more'
        check('both load the level', wait(lambda: host.has(slow.format(22000)) and guest.has(slow.format(6000)), 60, both))
        t = time.time()
        # boss.c says this once its load is done
        done = 'stage: loading: lvlStageLoad done'
        after = {c: c.log().count(done) for c in both}
        guest_at = host_at = None
        while time.time() < t + 60 and host_at is None and all(c.alive() for c in both):
            if guest_at is None and guest.log().count(done) > after[guest]:
                guest_at = time.time()
            if host.log().count(done) > after[host]:
                host_at = time.time()
            time.sleep(0.2)
        check('a. the host loads on 12 s and more after the guest', guest_at and host_at and host_at - guest_at >= 12,
              f'{host_at - guest_at:.0f} s' if guest_at and host_at else 'not both loaded')
        check('the match goes into play', wait(lambda: host.has('round: loaded, into play (2 players)'), 40, both))
        mark = {c: len(c.log()) for c in both}
        sees = r'net: remote \d+ at .* (on|off) screen'
        check('c. each sees the other', wait(lambda: all(re.search(sees, c.log()[mark[c]:]) for c in both), 40, both))
        time.sleep(3)
    finally:
        alive = all(c.alive() for c in both)
        for c in both:
            c.stop()
    check('both copies ran to the end', alive)
    said = re.findall(rf'.*(?:{LOST}).*', guest.log())
    check('b. the guest never lost its host', not said, said[0][:140] if said else '')
    slots = re.findall(r'Connected! Assigned local slot: (\d+)', guest.log())
    check('c. on the link and in the slot it came with', slots == ['1'], f'slots {slots}')
    print('PASS' if not failed else f'FAIL: {len(failed)} check(s) (logs in {root})')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
