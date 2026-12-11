"""The host's Faces rule (docs/in-game-launcher.md step 9, J4; NetMatchConfig.faces_off):
with it Off, no screen in the room draws a player's photo face; turned On in the match,
they come back at once. Two hidden copies of the PC game, as test_photo_sync.py.
# gevr_run_tests: hosts on the game's port

Copy A hosts a deathmatch as Bond in the Custom head with a red front photo, its saved
Faces rule Off (MpFaces=0); copy B joins, others' faces shown on both (the default).
Checked:

  a. the photos still travel (a rule turned back on needs them): the joiner gets the
     host's ("photo: slot 0 arrived");
  b. the joiner learns the rule ("faces: the host's rule shows photo faces off");
  c. in the match, the joiner in front of the host: no red photo on the host's face, and
     no head on the joiner's screen wears another player's photos;
  d. the host turns Faces on mid-match (the hook's "faces 1", the pause window's row):
     the joiner hears it, and the host's red photo is on their face at once;
  e. the host's saved rule follows the row (MpFaces=1 in its ini);
  f. both copies ran to the end.

The windows stay hidden and silent, and nothing goes online. Needs a PC build and the ROM.
"""
import re
import sys
import tempfile
import time
from pathlib import Path

from test_catch_oddjob_sync import Copy, wait
from test_photo_sync import INI, RED, count, face, photos
from test_split_playtest import find_build, find_rom


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    root = Path(tempfile.mkdtemp(prefix='gevr-host-faces-'))
    host, player = Copy(build, rom, root / 'host'), Copy(build, rom, root / 'player')
    (root / 'host' / 'goldeneye-vr.ini').write_text(INI.format(1) + 'MpFaces=0\n')
    (root / 'player' / 'goldeneye-vr.ini').write_text(INI.format(1))
    photos(root / 'host' / 'photos' / 'player1.png', RED)
    both = [host, player]
    failed = []
    shots = {}
    marks = {}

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
            wait(lambda: player.has('net: photo: slot 0 arrived'), 30, both)
            time.sleep(5)
            player.net('play')
            time.sleep(2)
            host.net('start')
            wait(lambda: 'look: player 0' in player.log(), 120, both)
            time.sleep(6)
            marks['off'] = len(player.log())
            shots['off'] = face(player, 0, 'faces_off', both)
            marks['on'] = len(player.log())
            host.net('faces 1')
            wait(lambda: "faces: the host's rule shows photo faces on" in player.log()[marks['on']:], 20, both)
            time.sleep(2)
            shots['on'] = face(player, 0, 'faces_on', both)
        check('f. both copies ran to the end', host.alive() and player.alive())
    finally:
        for c in both:
            c.stop()

    pl = player.log()
    check('a. the host\'s photo still reaches the joiner', 'net: photo: slot 0 arrived' in pl)
    check('b. the joiner learns the rule is off', "faces: the host's rule shows photo faces off" in pl)
    if shots.get('off'):
        red = count(shots['off'], RED)
        # the game's own face has some near-red pixels (lips, shading: about 150); the photo, well over 1000
        check('c. Faces off: no red photo on the host\'s face', red < 400, f'{red} red pixels')
    else:
        check('c. the joiner\'s shot in front of the host', False, f'log in {root}')
    check('c. no head on the joiner\'s screen wears another player\'s photos while off',
          "another player's" not in pl[:marks.get('on', len(pl))], 'photohead lines before the switch')
    check('d. the host turns Faces on: the joiner hears it',
          "faces: the host's rule shows photo faces on" in pl[marks.get('on', len(pl)):])
    if shots.get('on'):
        red = count(shots['on'], RED)
        check('d. ... and sees the host\'s red photo on their face', red > 1000, f'{red} red pixels')
    else:
        check('d. the joiner\'s second shot', False, f'log in {root}')
    check('d. a head on the joiner\'s screen wears the host\'s photos (5)',
          "photohead: a head wears photos 5 (another player's)" in pl[marks.get('on', len(pl)):])
    ini = (root / 'host' / 'goldeneye-vr.ini').read_text(errors='replace')
    check('e. the host\'s saved rule follows the row', re.search(r'^MpFaces=1\s*$', ini, re.M) is not None)
    print('PASS' if not failed else f'FAIL: {len(failed)} check(s) (logs in {root})')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
