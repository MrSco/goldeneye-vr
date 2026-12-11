"""The Multiplayer folder's hint lines name the keys of the input in use (docs/in-game-launcher.md,
step 9; GE32 writes "{A}/Enter: Select" for a keyboard): one helper, port/src/input.c gevrHint,
fills {A} {B} {START} {LR} {STICK} for a pad, the keyboard and mouse, touch or a headset.

Played on the hidden PC build: Practice's line ("... {START} plays.") with the pad in hand says
Start, after a key press Enter, and the pad again Start; Open Games' line under a listed game
says "A: Play or watch" with the pad and "Click: Play or watch" with the keyboard (its WATCH
tab, Start or Enter, went on 2026-12-10: A asks Play or Watch). The folder logs each new line
(gevr_online.c: "folder: info").

Needs a PC build and the ROM, found as test_split_playtest.py finds them. Nothing goes online
(127.0.0.1, GEVR_TEST_LOOPBACK).
"""
import re
import sys
import tempfile
from pathlib import Path

from test_boot_straight import run
from test_mpfolder_restored import TO_LIST, fake_lobby, game, start
from test_online_folder import TO_PRACTICE, script
from test_split_playtest import find_build, find_rom

# Practice with the pad; a key (Home: bound to nothing) hands the line to the keyboard; the pad again
PRACTICE = TO_PRACTICE + ['21000 shot pad', '22000 key Home 100', '23000 shot keyboard', '24000 pad dpdown 100',
                          '25000 pad dpup 100', '26000 quit']
# Open Games with one game: the cursor on it (under Servers and Hide Button Reload), the pad, then a key
LIST = TO_LIST + ['25000 pad dpdown 100', '25600 pad dpdown 100', '26500 shot list_pad', '27500 key Home 100',
                  '28500 shot list_keyboard', '29500 quit']


def infos(text):
    return re.findall(r'folder: info "([^"]*)"', text)


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    temp = Path(tempfile.mkdtemp(prefix='gevr-hints-'))
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    code, log = run(build, rom, temp / 'practice', script(PRACTICE))
    lines = [l for l in infos(log) if 'plays.' in l]
    check('Practice names the pad\'s Start', bool(lines) and lines[0].endswith('Start plays.'), f'{lines} exit {code}')
    check('then the keyboard\'s Enter', len(lines) >= 2 and lines[1].endswith('Enter plays.'), f'{lines}')
    check('then the pad\'s again', len(lines) >= 3 and lines[2].endswith('Start plays.'), f'{lines}')
    check('never the old words', not any('START plays.' in l for l in lines), f'{lines}')

    server, lobby = fake_lobby()
    try:
        start([game('HINTS001')])
        code, log = run(build, rom, temp / 'list', script(LIST), env_extra=lobby)
    finally:
        server.shutdown()
    lines = [l for l in infos(log) if 'watch' in l.lower()]
    check('Open Games: the pad\'s words', any(l.endswith('A: Play or watch') for l in lines), f'{lines} exit {code}')
    check('Open Games: the keyboard\'s', any(l.endswith('Click: Play or watch') for l in lines), f'{lines}')
    check('Open Games: no Start or Enter to watch', not any('Start: Watch' in l or 'Enter: Watch' in l for l in lines),
          f'{lines}')
    print('PASS' if not failed else 'FAIL: ' + ', '.join(failed) + f' (logs in {temp})')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
