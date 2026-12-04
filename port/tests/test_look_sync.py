"""A player's look online: two hidden copies of the PC game, the joiner's outfit and
head on every screen.
# gevr_run_tests: hosts on the game's port

Copy A hosts a deathmatch (the Host button, through the gevr_net.txt test hook)
as Bond with no look (MpOutfit=0, MpHead=0); copy B joins it as Bond wearing
outfit 13 and head 2. Both copies spawn every player with bondview2.c's body
load, which logs "look: player N (look K) wears body B, head H". Checked:

  a. the joiner's look reaches the host (NET_MSG_LOBBY_LOOK) and comes back in
     the lobby state: both copies have player 1's look as outfit | head << 8;
  b. the host's player has no look on either copy;
  c. the look changes the body: player 1 (Bond in outfit 13) wears another body
     than player 0 (Bond as himself);
  d. both copies dress each player the same (the same body and head);
  e. both copies still running.

The windows stay hidden and nothing goes online (GEVR_TEST_LOOPBACK=1, the
services' URLs at 127.0.0.1:9). Needs a PC build and the ROM.
"""
import re
import sys
import tempfile
import time
from pathlib import Path

from test_catch_oddjob_sync import Copy, wait
from test_split_playtest import find_build, find_rom

INI = ('[VR]\nFrameRate=60\nMpMode=0\nMpScenario=0\nMpBotMode=0\nMpBotCount=0\nMpStage=27\nMpLength=1\n'
       'MpLobby=1\nMpWarmup=0\nMpChr=0\nMpOutfit={}\nMpHead={}\n')
OUTFIT, HEAD = 13, 2


def dressed(text):
    """player -> (look, body, head), the last spawn of each"""
    out = {}
    for p, look, body, head in re.findall(r'look: player (\d+) \(look (\d+)\) wears body (\d+), head (-?\d+)', text):
        out[int(p)] = (int(look), int(body), int(head))
    return out


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    root = Path(tempfile.mkdtemp(prefix='gevr-look-sync-'))
    host, player = Copy(build, rom, root / 'host'), Copy(build, rom, root / 'player')
    (root / 'host' / 'goldeneye-vr.ini').write_text(INI.format(0, 0))
    (root / 'player' / 'goldeneye-vr.ini').write_text(INI.format(OUTFIT, HEAD))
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
        host.net('host deathmatch')
        check('the host hosts and opens the lobby', wait(lambda: host.has('net: Multiplayer server hosted on port')
                                                         and host.has('net: config applied: the pre-match lobby'), 90, [host]))
        player.start()
        wait(lambda: player.has('vr: session driven'), 90, both)
        time.sleep(3)
        player.net('join 127.0.0.1')
        joined = wait(lambda: player.has('Connected! Assigned local slot'), 60, both)
        check('the player joins', joined)
        if joined:
            time.sleep(8)   # the player loads the lobby
            player.net('play')
            time.sleep(2)
            host.net('start')
            wait(lambda: len(dressed(host.log())) >= 2 and len(dressed(player.log())) >= 2, 120, both)
            time.sleep(3)
        check('e. both copies still running', host.alive() and player.alive())
    finally:
        for c in both:
            c.stop()

    hd, pd = dressed(host.log()), dressed(player.log())
    look = OUTFIT | HEAD << 8
    check('a. both copies have the joiner\'s look', hd.get(1, (None,))[0] == look and pd.get(1, (None,))[0] == look,
          f'host {hd}, player {pd}; expected look {look}')
    check('b. the host\'s player has none', hd.get(0, (None,))[0] == 0 and pd.get(0, (None,))[0] == 0, f'host {hd}, player {pd}')
    check('c. the outfit changes the body', 0 in hd and 1 in hd and hd[1][1] != hd[0][1], f'host {hd}')
    check('d. both copies dress each player the same', bool(hd) and hd == pd, f'host {hd}, player {pd}')
    print('PASS' if not failed else f'FAIL: {len(failed)} check(s) (logs in {root})')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
