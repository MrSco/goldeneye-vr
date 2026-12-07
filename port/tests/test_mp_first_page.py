"""Multiplayer's first page is GE32's (docs/in-game-launcher.md, step 9): big numbered rows,
GE32's three (Coop Campaign, Online Multiplayer and Local Multiplayer) and solo Horde, beside the folder's paper-clipped
Bond photo, drawn as the mode select's (front.c frontFolderFirstPageDraw). Practice, the names
and the face moved under Online, after its online rows (gevr_online.c ONLINE_MAIN).

Played on the hidden PC build: the pad steps down the first page; its info line (logged as
"folder: info") says each row's words and never the old fourth to sixth rows' (Names,
Practice, Face). On Online the pad steps down to Practice, Name and Face, each with its line,
and A on Practice opens Practice. Screenshots: shots/first.bmp, shots/online.bmp.

Needs a PC build and the ROM, found as test_split_playtest.py finds them. Nothing goes online
(127.0.0.1, GEVR_TEST_LOOPBACK).
"""
import os
import re
import shutil
import sys
import tempfile
from pathlib import Path

from test_boot_straight import run
from test_online_folder import TO_FOLDER, TO_MULTIPLAYER, script
from test_split_playtest import find_build, find_rom

# the first page (the cursor on Coop Campaign), then down past its last row
FIRST = TO_MULTIPLAYER + ['18500 shot first', '19000 pad dpdown 100', '19600 pad dpdown 100', '20200 pad dpdown 100',
                          '20800 pad dpdown 100', '21400 pad dpdown 100', '22000 quit']
# Online: down to Practice (the fifth), Name, Face; back up to Practice, A
ONLINE = TO_FOLDER + ['20800 shot online'] + [f'{21200 + 400 * k} pad dpdown 100' for k in range(6)] + [
    '23800 shot online_face', '24200 pad dpup 100', '24600 pad dpup 100', '25200 pad a 100', '26500 quit']

OLD_ROWS = ('Your name', 'Against bots', 'An outfit and a head')


def infos(text):
    return re.findall(r'folder: info "([^"]*)"', text)


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    temp = Path(tempfile.mkdtemp(prefix='gevr-firstpage-'))
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    code, log = run(build, rom, temp / 'first', script(FIRST))
    lines = infos(log)
    check('the first page: Coop Campaign\'s line', any(l.startswith('The missions, together') for l in lines), f'{lines} exit {code}')
    check('then Online\'s', any(l.startswith('Play over the internet; Practice') for l in lines), f'{lines}')
    check('then Local\'s', any('this screen.' in l and 'Against each other' in l or 'Local Multiplayer needs' in l
                               for l in lines), f'{lines}')
    rows = re.findall(r'folder: first page, (\d+) rows', log)
    check("then Horde's", any(l.startswith('Waves of guards, alone') for l in lines), f'{lines}')
    check('four rows only: no Names, Practice or Face there', rows == ['4'] and not any(l.startswith(OLD_ROWS) for l in lines),
          f'{rows} {lines}')
    check('the first page\'s shot', (temp / 'first' / 'shots' / 'first.bmp').exists())

    code, log = run(build, rom, temp / 'online', script(ONLINE))
    lines = infos(log)
    check('Online: Practice\'s line', 'Against bots, on this screen.' in lines, f'{lines} exit {code}')
    check('Online: Name\'s', any(l.startswith('Your name') for l in lines), f'{lines}')
    check('Online: Face\'s', 'An outfit and a head over your character.' in lines, f'{lines}')
    check('Online: A on Practice opens it', any(l.endswith('plays.') for l in lines), f'{lines}')
    check('Online\'s shot', (temp / 'online' / 'shots' / 'online.bmp').exists())
    keep = os.environ.get('GEVR_SHOTS_OUT')   # the shots kept to look at (a passing test's folder goes)
    if keep:
        Path(keep).mkdir(parents=True, exist_ok=True)
        for shot in temp.glob('*/shots/*.bmp'):
            shutil.copy(shot, Path(keep) / shot.name)
    print('PASS' if not failed else 'FAIL: ' + ', '.join(failed) + f' (logs in {temp})')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
