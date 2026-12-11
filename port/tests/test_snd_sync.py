"""Search and destroy online: two hidden copies of the PC game, every screen the same round.
# gevr_run_tests: hosts on the game's port

Copy A hosts a deathmatch of Search and destroy on Bunker II for two (the Host
button, through the gevr_net.txt test hook); copy B joins it. The game places
them on even sides (A red, the attackers; B blue, the defenders); B READYs, A
STARTs from the pre-match lobby. Both are made invincible (gevr_cheat.txt).
A is warped onto site A and holds the use button (the pad's B, gevr_script.txt):
the bomb is planted. B is warped beside the bomb and holds the use button
there: its machine asks the host, which rules by its own copy of B. From
their logs:

  a. both copies have the same sites (the host's: NET_MSG_SND_STATE);
  b. the host plants at A; B asks to defuse and the host gives the round to
     blue ("bomb defused", B the defuser, 0-1);
  c. B has every event the host logged, in order, with the same score
     (each is sent as it happens);
  d. round 2 begins and B's machine puts B back on its side;
  e. both copies still running.

The windows stay hidden and nothing goes online (GEVR_TEST_LOOPBACK=1, the
services' URLs at 127.0.0.1:9). Needs a PC build and the ROM.
"""
import re
import sys
import tempfile
import time
from pathlib import Path

from test_ctf_sync import Copy, wait
from test_split_playtest import find_build, find_rom

INI = ('[VR]\nFrameRate=60\nMpMode=0\nMpScenario=14\nMpMaxPlayers=2\nMpBotMode=0\nMpBotCount=0\nMpBotDifficulty=0\n'
       'MpStage=27\nMpLength=1\nMpLobby=1\nMpWarmup=0\n')
EVENT_RX = r'net: snd%s: event (\d+): (round \d+ begins|slot \d+ planted at [AB]|round \d+ to \w+: [a-z ]+, slot -?\d+) \(score (\d+)-(\d+)\)'
SITES_RX = r'net: snd: sites at (\S+) (\S+) (\S+) and (\S+) (\S+) (\S+)'


class SndCopy(Copy):
    def __init__(self, build, rom, folder):
        super().__init__(build, rom, folder)
        (folder / 'goldeneye-vr.ini').write_text(INI)


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    root = Path(tempfile.mkdtemp(prefix='gevr-snd-sync-'))
    host, player = SndCopy(build, rom, root / 'host'), SndCopy(build, rom, root / 'player')
    both = [host, player]
    failed = []
    slot = None

    def check(label, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + label + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(label)

    try:
        host.start()
        wait(lambda: host.has('vr: session driven'), 90, [host])
        time.sleep(3)
        host.hook('gevr_net.txt', 'host deathmatch')
        check('the host hosts and opens the lobby', wait(lambda: host.has('net: Multiplayer server hosted on port') and host.has('net: config applied: the pre-match lobby'), 90, [host]))
        player.start()
        wait(lambda: player.has('vr: session driven'), 90, both)
        time.sleep(3)
        player.hook('gevr_net.txt', 'join 127.0.0.1')
        joined = wait(lambda: player.has('Connected! Assigned local slot'), 60, both)
        check('the player joins', joined)
        if joined:
            slot = int(re.search(r'Connected! Assigned local slot: (\d+)', player.log()).group(1))
            time.sleep(8)   # the player loads the lobby
            player.hook('gevr_net.txt', 'play')
            time.sleep(2)
            host.hook('gevr_net.txt', 'start')
            started = wait(lambda: re.search(SITES_RX, host.log()) and re.search(r'net: snd rx: event \d+: round 1 begins',
                                                                                  player.log()), 150, both)
            check('the match starts, round 1 on the player', started)
            if started:
                sites = [float(v) for v in re.search(SITES_RX, host.log()).groups()]
                a = sites[:3]
                for c in both:
                    c.hook('gevr_cheat.txt', 'invincible')
                time.sleep(4)   # past the round's first seconds
                planted = None
                for _ in range(4):
                    host.hook('gevr_warp.txt', f'at {a[0]:.0f} {a[1]:.0f} {a[2]:.0f} 0')
                    time.sleep(0.5)
                    host.hook('gevr_script.txt', '0 pad b 4000')
                    planted = wait(lambda: re.search(r'net: snd: event \d+: slot 0 planted at A', host.log()), 6, both)
                    if planted:
                        break
                if planted:
                    bomb = re.search(r'snd: slot 0 plant held at (\S+) (\S+) (\S+)', host.log())
                    bx, by, bz = (float(v) for v in bomb.groups()) if bomb else a
                    for _ in range(4):
                        player.hook('gevr_warp.txt', f'at {bx + 60:.0f} {by:.0f} {bz:.0f} 0')
                        time.sleep(0.5)
                        player.hook('gevr_script.txt', '0 pad b 7500')
                        if wait(lambda: re.search(r'net: snd: event \d+: round 1 to ', host.log()), 10, both):
                            break
                wait(lambda: re.search(rf'snd: slot {slot} \(side 1\) round 2 respawn', player.log()), 15, both)
                time.sleep(2)   # the last message reaches the player
        check('e. both copies still running', host.alive() and player.alive())
    finally:
        for c in both:
            c.stop()

    hl, pl = host.log(), player.log()
    hs, ps = re.search(SITES_RX, hl), re.search(SITES_RX, pl)
    check('a. the same sites on both', hs and ps and hs.groups() == ps.groups(),
          f'host {hs.groups() if hs else None}, player {ps.groups() if ps else None}')
    check('b. the host plants at A', re.search(r'net: snd: event \d+: slot 0 planted at A', hl))
    check('b. the player asks to defuse', re.search(rf'net: snd: slot {slot} asks the host to defuse', pl))
    end = re.search(rf'net: snd: event \d+: round 1 to blue: bomb defused, slot {slot} \(score 0-1\)', hl)
    check('b. and the host gives blue the round, the player the defuser', end,
          (re.search(r'net: snd: event \d+: round 1 to .*', hl) or [''])[0])
    host_events = re.findall(EVENT_RX % '', hl)
    player_events = re.findall(EVENT_RX % ' rx', pl)
    check("c. the player has every event of the host's, in order, the same score",
          host_events and player_events == host_events, f'host {host_events}, player {player_events}')
    check('d. round 2 puts the player back on its side', re.search(rf'snd: slot {slot} \(side 1\) round 2 respawn', pl))
    print('PASS' if not failed else f'FAIL: {len(failed)} check(s) (logs in {root})')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
