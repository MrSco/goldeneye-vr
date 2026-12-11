"""The kill feed online (GE32's "X killed Y", "X killed themselves", "X died"): two hidden copies.
# gevr_run_tests: hosts on the game's port

Copy A hosts a deathmatch (Normal, Bunker II, two players, the pre-match lobby); copy B joins,
READYs, A STARTs. Then, through the cheat hook (bondview2.c gevrCheatProbe):

  a. A dies with no attacker ("die"): both feeds say "<A> died";
  b. B kills themselves ("suicide"): both say "<B> killed themselves";
  c. B is killed by A ("killedby0", A's slot): both say "<A> killed <B>". B's machine counted
     the death and named A in its state's dead byte (net_rules.h netDeadCode); A's copy of B
     dies credited to A, as B counted it (net_player_sync.c), and A's score is 1;
  d. each copy logs every line once, in the same order; the lines are drawn (a shot each).

The windows stay hidden and nothing goes online (GEVR_TEST_LOOPBACK=1). Needs a PC build and
the ROM.
"""
import re
import sys
import tempfile
import time
from pathlib import Path

from test_ctf_sync import Copy, wait
from test_split_playtest import find_build, find_rom

INI = ('[VR]\nFrameRate=60\nMpMode=0\nMpScenario=0\nMpMaxPlayers=2\nMpBotMode=0\nMpBotCount=0\nMpBotDifficulty=0\n'
       'MpStage=27\nMpLength=1\nMpLobby=1\nMpWarmup=0\n')
FEED_RX = r'killfeed: (.+)'


class FeedCopy(Copy):
    def __init__(self, build, rom, folder, name):
        super().__init__(build, rom, folder)
        (folder / 'goldeneye-vr.ini').write_text(INI + f'PlayerName={name}\n')

    def feed(self):
        return [line.strip() for line in re.findall(FEED_RX, self.log())]


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    root = Path(tempfile.mkdtemp(prefix='gevr-killfeed-'))
    host, player = FeedCopy(build, rom, root / 'host', 'Alec'), FeedCopy(build, rom, root / 'player', 'Boris')
    both = [host, player]
    failed = []
    names = {}

    def check(label, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + label + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(label)

    def lines_on_both(n, secs=12):
        return wait(lambda: len(host.feed()) >= n and len(player.feed()) >= n, secs, both)

    try:
        host.start()
        wait(lambda: host.has('vr: session driven'), 90, [host])
        time.sleep(3)
        host.hook('gevr_net.txt', 'host deathmatch')
        check('the host hosts and opens the lobby', wait(lambda: host.has('net: Multiplayer server hosted on port')
                                                         and host.has('net: config applied: the pre-match lobby'), 90, [host]))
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
            started = wait(lambda: host.has('round: loaded, into play'), 150, both)
            check('the match starts', started)
            if started:
                time.sleep(8)   # the player's stage too, past the start
                host.hook('gevr_cheat.txt', 'die')
                lines_on_both(1)
                host.hook('gevr_script.txt', '300 shot feed_died')
                player.hook('gevr_script.txt', '300 shot feed_died')
                time.sleep(9)   # the host back
                player.hook('gevr_cheat.txt', 'suicide')
                lines_on_both(2)
                time.sleep(9)
                player.hook('gevr_cheat.txt', 'killedby0')
                lines_on_both(3)
                host.hook('gevr_script.txt', '300 shot feed_killed')
                player.hook('gevr_script.txt', '300 shot feed_killed')
                time.sleep(3)
                names = {'host': 'Alec', 'player': 'Boris', 'slot': slot}
        check('both copies still running', host.alive() and player.alive())
    finally:
        for c in both:
            c.stop()

    hf, pf = host.feed(), player.feed()
    a, b = 'Alec', 'Boris'
    check('a. "died": the host, no attacker, on both', f'{a} died' in hf and f'{a} died' in pf, f'host {hf}, player {pf}')
    check('b. "killed themselves": the player, on both', f'{b} killed themselves' in hf and f'{b} killed themselves' in pf)
    check('c. "killed": the host killed the player, on both', f'{a} killed {b}' in hf and f'{a} killed {b}' in pf)
    hl = host.log()
    credit = re.search(rf'net: copy {names.get("slot", -1)}: owner dead, copy alive .*credit 0', hl)
    check("c. the host's copy of the player dies credited to the host, as the player named it", credit)
    check('d. the same lines, once each, in the same order', hf == pf and len(hf) == 3, f'host {hf}, player {pf}')
    shots = [root / c / 'shots' / f'{n}.bmp' for c in ('host', 'player') for n in ('feed_died', 'feed_killed')]
    check('d. a shot of each', all(s.exists() for s in shots), str([s.name for s in shots if not s.exists()]))
    print('PASS' if not failed else f'FAIL: {len(failed)} check(s) (logs in {root})')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
