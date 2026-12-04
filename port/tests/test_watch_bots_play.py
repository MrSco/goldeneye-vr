"""Watch gun game (GE32's Watch bots on Gun Game), played on the hidden PC build.

Practice with its Watch choice saved (PracticeCheats 0x200, net_rules.h
NET_PRACTICE_WATCH) on Gun Game: the host's own seat watches from the first
round (net_core.c netPracticeHost: #396's host spectator), the seven bots play.
Checked: the host watches from the Diorama, follows the bots, is handed no gun
and never killed, and the bots climb the ladder. Watch bots (Normal) is the same
path; the Scenario row's stepping is net_core_native test_core_practice_watch.

Needs a PC build and the ROM, found as test_split_playtest.py finds them.
Nothing goes online (127.0.0.1, GEVR_TEST_LOOPBACK).
"""
import re
import sys
import tempfile
from pathlib import Path

from test_boot_straight import run
from test_online_folder import FIRST, TO_MULTIPLAYER, script
from test_split_playtest import find_build, find_rom

PLAY = TO_MULTIPLAYER + [f'18500 mouse 290 {FIRST["practice"]}', f'18800 mouse 291 {FIRST["practice"] + 1}',
                         '19500 pad a 100', '22500 pad start 100', '80000 quit']
INI = ('[VR]\nFrameRate=60\nMpScenario=10\nPracticeCheats=512\nMpBotCount=7\nMpBotDifficulty=3\n'
       'MpStage=27\nMpLength=0\n')


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    folder = Path(tempfile.mkdtemp(prefix='gevr-watch-bots-')) / 'host'
    code, log = run(build, rom, folder, script(PLAY), {'goldeneye-vr.ini': INI})
    gevr = (folder / 'gevr.log').read_text(errors='replace') if (folder / 'gevr.log').exists() else ''
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    check('Practice plays Gun Game, the host watching',
          re.search(r'practice: Bunker II, Gun Game, 7 bot\(s\).*, the host watches', gevr) is not None,
          f'exit {code}' if 'practice: start' not in log else '')
    check('seven players in the round', 'round: loaded, into play (7 players)' in gevr)
    check('the host watches from the Diorama', 'spectator: watching, from the Diorama' in gevr)
    followed = set(re.findall(r'spectator \(seat 0 slot 0\): following slot (\d+)', gevr))
    check('it follows the bots', bool(followed) and '0' not in followed, f'{sorted(followed)}')
    check('the host is handed no gun', 'gungame: player 0 holds' not in gevr)
    kills = re.findall(r'net: kill: player (\d+) killed player (\d+)', gevr)
    check('the bots fight, the host is never hit', len(kills) >= 3 and all('0' not in k for k in kills),
          f'{len(kills)} kills')
    top = max((int(r) for r in re.findall(r'gungame: player [1-7] holds .+?, gun (\d+) of', gevr)), default=0)
    check('the bots climb the ladder', top >= 3, f'highest gun {top}')
    print('PASS' if not failed else 'FAIL: ' + ', '.join(failed) + f' (log in {folder})')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
