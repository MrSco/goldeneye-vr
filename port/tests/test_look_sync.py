"""A player's look online: two hidden copies of the PC game, the joiner's outfit and
head on every screen.
# gevr_run_tests: hosts on the game's port

Copy A hosts a deathmatch (the Host button, through the gevr_net.txt test hook)
as Bond with no look (MpOutfit=0, MpHead=0); copy B joins it as Bond in his
boiler suit, one of the mission outfits gevr_look.c adds after the roster's
(#405), with the jungle sleeves (MpHands=4). Both copies spawn every player with
bondview2.c's body load, which logs "look: player N (look K) wears body B, head
H" and "look: player N's hands are K"; each copy's own hands log "hands: player N
wears sleeve C". Checked:

  a. the joiner's look reaches the host (NET_MSG_LOBBY_LOOK) and comes back in
     the lobby state: both copies have player 1's look as outfit | head << 8;
  b. the host's player has no look on either copy;
  c. the look changes the body: player 1 (Bond in outfit 13) wears another body
     than player 0 (Bond as himself);
  d. both copies dress each player the same (the same body and head);
  e. both copies still running;
  f. the outfit is Bond's boiler suit, its number as the game counts it ("look:
     outfit N is Bond (Boiler Suit), body B"), Brosnan's boiler head with it
     (not the tuxedo's, the host's own);
  g. the joiner's hands reach the host (NET_MSG_LOBBY_LOOK's third byte): both
     copies have player 1's hands as the jungle's, player 0's Auto;
  h. each copy's own sleeve: the joiner's the jungle (2, the Hands choice over
     the boiler suit's own), the host's Bond the tuxedo's (1), flat as in VR.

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
       'MpLobby=1\nMpWarmup=0\nMpChr=0\nMpOutfit={}\nMpHead={}\nMpHands={}\n')
ROOT = Path(__file__).resolve().parents[2]
CUFF_BROSNAN, CUFF_JUNGLE = 1, 2   # bondconstants.h CUFF_TYPES
HANDS_JUNGLE = 4                   # gevr_look.h GEVR_HANDS_JUNGLE


def bond_outfits():
    """Bond's mission outfits' numbers (gevr_look.c: after each body the roster wears,
    front.c mp_chr_setup, once): name -> outfit"""
    src = (ROOT / 'src/game/front.c').read_text(encoding='utf8', errors='replace')
    start = src.index('struct MP_selectable_chars mp_chr_setup[] = {')
    bodies = []
    for body in re.findall(r'IMG_\w+,\s*(BODY_\w+)', src[start:src.index('#else', start)]):
        if body not in bodies:
            bodies.append(body)
    names = ('Bond (Boiler Suit)', 'Bond (Suit)', 'Bond (Parka)', 'Bond (Jungle)')
    return {name: len(bodies) + 1 + i for i, name in enumerate(names)}


def outfit_list(text):
    """the game's own count: outfit -> (name, body)"""
    return {int(n): (name, int(b)) for n, name, b in re.findall(r'look: outfit (\d+) is ([^,]+), body (\d+)', text)}


def hands_of(text):
    """player -> the hands their last spawn had"""
    return {int(p): int(k) for p, k in re.findall(r"look: player (\d+)'s hands are (\d+)", text)}


def sleeves(text):
    """this copy's players -> the last sleeve their hands wore"""
    return {int(p): int(c) for p, c in re.findall(r'hands: player (\d+) wears sleeve (\d+)', text)}


OUTFIT, HEAD = bond_outfits()['Bond (Boiler Suit)'], 0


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
    (root / 'host' / 'goldeneye-vr.ini').write_text(INI.format(0, 0, 0))
    (root / 'player' / 'goldeneye-vr.ini').write_text(INI.format(OUTFIT, HEAD, HANDS_JUNGLE))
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
    listed = outfit_list(player.log())
    check('f. the outfit is Bond\'s boiler suit, with its own head', listed.get(OUTFIT, ('',))[0] == 'Bond (Boiler Suit)'
          and hd.get(1, (0, -1))[1] == listed[OUTFIT][1] and 0 in hd and hd[1][2] != hd[0][2],
          f'outfits {listed}, host {hd}')
    hh, ph = hands_of(host.log()), hands_of(player.log())
    check('g. both copies have the joiner\'s hands', hh.get(1) == HANDS_JUNGLE and ph.get(1) == HANDS_JUNGLE
          and hh.get(0) == 0 and ph.get(0) == 0, f'host {hh}, player {ph}')
    hs, ps = sleeves(host.log()), sleeves(player.log())
    check('h. each copy\'s own sleeve', hs.get(0) == CUFF_BROSNAN and ps.get(1) == CUFF_JUNGLE, f'host {hs}, player {ps}')
    print('PASS' if not failed else f'FAIL: {len(failed)} check(s) (logs in {root})')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
