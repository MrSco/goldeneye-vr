"""A player's look on their own body, played on the hidden PC build with the same
settings twice:
# gevr_run_tests: hosts on the game's port
 Bond (MpChr=0) in outfit 13 with head 2 (the Russian soldier's
body and Mishkin's head: body 2, head 69, as test_look_sync.py dresses the
joiner).

  a. a deathmatch and Horde, each hosted with bots off and started alone (the
     gevr_net.txt test hook): the player wears their character and look on
     their own body, not the solo Bond (owner, 2026-12-04): "look: player 0
     (look 525) wears body 2, head 69" from the first spawn. A match always has
     four player slots or more, so bondview2.c dresses it as multiplayer even
     alone. Horde loads its stage at once: the host's look is put in its slot
     as the match launches (net_core.c netLobbyHostLaunchMatch), or its first
     spawn wore look 0 and a rebuild came a second later (2026-12-04);
  b. a solo mission (Dam, --boot-stage 33) dresses Bond in the look too (#405,
     owner 2026-12-11: "yes. dab port is good guide": Dab's Mod's Customize
     Character goes over Joanna): body 2, head 69;
  c. with no look, Dam's own Bond: the boiler suit and its sleeve (3);
  d. Bond's jungle outfit (gevr_look.c, after the roster's) on Dam: the jungle
     fatigues, the jungle head (not Dam's boiler one) and the jungle sleeve (2),
     the body's own over the mission's;
  e. the Hands setting over all of it: Parka (MpHands=5) on Dam, the snow
     sleeve (4).

Needs a PC build and the ROM, found as test_split_playtest.py finds them.
Nothing goes online (127.0.0.1, GEVR_TEST_LOOPBACK).
"""
import re
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from test_boot_straight import logs, prepare
from test_catch_oddjob_sync import Copy, wait
from test_online_folder import script
from test_split_playtest import find_build, find_rom
from test_look_sync import bond_outfits, outfit_list, sleeves

OUTFIT, HEAD = 13, 2
BODY, HEADMODEL = 2, 69   # BODY_Russian_Soldier; Mishkin's head (the head list's second)
INI = ('[VR]\nFrameRate=60\nMpMode=0\nMpScenario=0\nMpBotMode=0\nMpBotCount=0\nMpStage=27\nMpLength=0\n'
       f'MpLobby=1\nMpWarmup=0\nMpChr=0\nMpOutfit={OUTFIT}\nMpHead={HEAD}\n')


def dressed(text):
    return [(int(p), int(k), int(b), int(h)) for p, k, b, h in
            re.findall(r'look: player (\d+) \(look (\d+)\) wears body (\d+), head (-?\d+)', text)]


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    root = Path(tempfile.mkdtemp(prefix='gevr-look-own-'))
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    look = OUTFIT | HEAD << 8
    for mode in ('deathmatch', 'horde'):
        host = Copy(build, rom, root / mode)
        (root / mode / 'goldeneye-vr.ini').write_text(INI)
        try:
            host.start()
            wait(lambda: host.has('vr: session driven'), 90, [host])
            time.sleep(3)
            host.net('host ' + mode)
            # a deathmatch opens the pre-match lobby; Horde goes straight to its stage at START
            check(f'{mode}: hosted', wait(lambda: host.has('net: Multiplayer server hosted on port'), 90, [host]))
            time.sleep(3)
            host.net('start')
            wait(lambda: any(s[0] == 0 for s in dressed(host.log())), 120, [host])
            time.sleep(2)
        finally:
            host.stop()
        seen = dressed(host.log())
        mine = [s for s in seen if s[0] == 0]
        check(f'{mode}: alone, they wear their look', bool(mine) and all(s == (0, look, BODY, HEADMODEL) for s in mine),
              f'{seen}')

    def solo(name, outfit, head, hands=0):
        folder = root / name
        ini = INI.replace(f'MpOutfit={OUTFIT}\nMpHead={HEAD}\n', f'MpOutfit={outfit}\nMpHead={head}\nMpHands={hands}\n')
        cmd, env, flags = prepare(build, rom, folder, script(['100000 quit']), {'goldeneye-vr.ini': ini})
        with open(folder / 'out.txt', 'wb') as out:
            game = subprocess.Popen(cmd + ['--boot-stage', '33'], cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT,
                                    creationflags=flags)
            try:
                # Bond's own hands are drawn once the intro ends, however long a slow machine takes over it
                end = time.time() + 110
                while game.poll() is None and time.time() < end and not sleeves(logs(folder)):
                    time.sleep(0.5)
                time.sleep(3)   # and what comes after them
            finally:
                game.kill()
                game.wait()
        text = logs(folder)
        return dressed(text), sleeves(text), outfit_list(text)

    seen, _, _ = solo('solo', OUTFIT, HEAD)
    check('b. a solo mission dresses Bond in the look', bool(seen) and all(s[0] == 0 and s[2:] == (BODY, HEADMODEL) for s in seen),
          f'{seen}')
    dam, damsleeve, _ = solo('solo-none', 0, 0)
    check('c. no look: Dam\'s own Bond and sleeve', bool(dam) and all(s[2] != BODY for s in dam) and damsleeve.get(0) == 3,
          f'{dam}, sleeves {damsleeve}')
    jungle = bond_outfits()['Bond (Jungle)']
    seen, sleeve, listed = solo('solo-jungle', jungle, 0)
    check('d. Bond\'s jungle outfit on Dam', bool(seen) and bool(dam) and listed.get(jungle, ('',))[0] == 'Bond (Jungle)'
          and all(s[2] == listed[jungle][1] and s[3] != dam[-1][3] for s in seen) and sleeve.get(0) == 2,
          f'{seen}, outfits {listed}, sleeves {sleeve}')
    _, sleeve, _ = solo('solo-hands', 0, 0, 5)
    check('e. the Hands setting: the parka on Dam', sleeve.get(0) == 4, f'sleeves {sleeve}')
    print('PASS' if not failed else f'FAIL: {", ".join(failed)} (logs in {root})')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
