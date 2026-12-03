"""#397, played on the hidden PC build: the host chooses a bot's character on the
game's own Select Character screen.

The host hosts with bots filling the places (MpBotMode=1: Natalya, Trevelyan,
Xenia), opens Select Character from the lobby window's Player tab, steps down
(the pad's down) from its own to the first bot's, moves the strip two along and
chooses with A: that bot, and only that bot, becomes the chosen character, its
name with it, and the host's own character is untouched.

Needs a PC build and the ROM, found as test_split_playtest.py finds them.
Nothing goes online (127.0.0.1, GEVR_TEST_LOOPBACK).
"""
# gevr_run_tests: hosts on the game's port
import re
import sys
import tempfile
from pathlib import Path

from test_boot_straight import run
from test_online_folder import HOST, script
from test_split_playtest import find_build, find_rom

# the lobby window (pause window canvas units, the Friends panel open): the Player tab,
# then its Select Character button; a pointer moves twice before a click lands
PLAYER_TAB = ['26500 point 260 140', '26800 point 269 147', '27300 click 80']
SELECT_CHARACTER = ['28000 point 140 810', '28300 point 147 816', '28800 click 80']
# down: the first bot's; right twice: two along its strip; A chooses
FOR_BOT = ['31000 pad dpdown 100', '33000 pad dpright 100', '33500 pad dpright 100', '35000 pad a 100', '38000 quit']
INI = '[VR]\nFrameRate=60\nMpBotMode=1\n'


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    folder = Path(tempfile.mkdtemp(prefix='gevr-bot-character-')) / 'host'
    code, log = run(build, rom, folder, script(HOST[:-1] + PLAYER_TAB + SELECT_CHARACTER + FOR_BOT),
                    files={'goldeneye-vr.ini': INI})
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    check('hosting with bots', 'online: host' in log and 'bots: 3 of 3' in log,
          'the port was taken: another copy hosting' if 'Failed to create ENet host' in log else f'exit {code}')
    chosen = re.findall(r'bot (\d+): the host chose (\S+)', log)
    # gevr.log and out.txt carry the same line: one choice, said twice at most
    check('the first bot (place 1) is the chosen one', bool(chosen) and set(chosen) == {('1', 'Xenia')},
          f'chosen: {chosen or "none"}')
    ini = (folder / 'goldeneye-vr.ini').read_text(errors='replace')
    own = re.findall(r'^MpChr=.*$', ini, re.M)
    check('the host\'s own character is kept (Bond)', own == ['MpChr=0'], own[0] if own else 'no MpChr')
    print('PASS' if not failed else 'FAIL: ' + ', '.join(failed))
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
