"""The game's own file list (port/vr/gevr_file_list_ui.h), played on the hidden PC build with a
pad. PC VR and the Quest 1 use it in place of the system's file window; here the test hook
(gevr_filelist.txt, a folder) turns it on in the flat game, which shares everything but the
headset with PC VR: the folders read as Windows or Linux names them, and the file handed to
the same pickers as the desktop's dialog.

  a. Add your ROM: B says no file was chosen, and the page works on; a ROM in a folder, both
     with names outside the old code page, is copied in, and A plays it (the focus is on PLAY);
  b. Options > Mods > Install from file: B is a cancel and frees the page; then a patch
     reaches the hack import;
  c. the FACE page's photo: the list comes up in the panel over it, B is back on FACE, and
     a picture goes to the line-up.
  Never the desktop's dialog: a scripted run would log it as cancelled.
Needs a PC build and the ROM, found as test_split_playtest.py finds them.
"""
import os
import shutil
import sys
import tempfile
import time
from pathlib import Path

from test_boot_straight import run
from test_face_photo import FRONT, INI, picture
from test_online_folder import TO_FACE
from test_split_playtest import find_build, find_rom

LIST = "file picker ({}): the game's own list"


def pads(at, gap, *presses):
    return [f'{at + i * gap} pad {p} 100' for i, p in enumerate(presses)]


# the first press only shows the focus, A goes into the ROM box, A again is Choose ROM file...
ROM = '\n'.join(pads(2500, 1000, 'dpdown', 'a', 'a', 'b')          # the list, closed
                + pads(8000, 1000, 'a', 'a', 'dpdown', 'a')        # again: the folder, past "up", the ROM
                + ['11500 wait picked ROM adopted', '13500 pad a 100', '17000 quit']) + '\n'
# into the tabs, right to Mods, down to Install from file...
MODS = '\n'.join(pads(9000, 500, 'dpup', 'a', 'dpup', 'dpup', 'dpright', 'dpright', 'dpright', 'dpright', 'a',
                      'dpdown', 'dpdown', 'dpdown', 'dpdown', 'dpleft')
                 + pads(16500, 1200, 'a', 'b', 'a', 'a')
                 + ['22500 quit']) + '\n'
FACE = '\n'.join(TO_FACE + [f'21000 mouse 300 {FRONT}', f'21300 mouse 301 {FRONT + 1}', '22000 pad a 100', '24000 pad b 100',
                            '25600 pad a 100', '27000 pad a 100', '29000 quit']) + '\n'


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    temp = Path(tempfile.mkdtemp(prefix='gevr-files-'))
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    def play(name, script, files, with_rom, extra=None):
        code, log = run(build, rom if with_rom else None, temp / name, script,
                        {'gevr_filelist.txt': (temp / files).as_posix() + '\n', **(extra or {})})
        check(f'{name}: the copy ran to the end, never at the desktop\'s dialog',
              code == 0 and 'scripted file picker' not in log, f'exit {code}')
        return log

    folder = temp / 'roms' / 'Игры é'
    folder.mkdir(parents=True)
    try:
        os.link(rom, folder / 'ゴールデンアイ #1.z64')   # no second copy where the disk allows it
    except OSError:
        shutil.copy2(rom, folder / 'ゴールデンアイ #1.z64')
    (temp / 'roms' / 'notes.txt').write_text('not listed: the ROM picker reads none')
    log = play('rom', ROM, 'roms', False)
    check('a. the list opened, was closed, and opened again', log.count(LIST.format('openRomPicker')) == 2,
          f'{log.count(LIST.format("openRomPicker"))} times')
    check('a. the ROM came in from a folder with a name of its own language',
          'launcher: picked ROM adopted' in log and (temp / 'rom/ge.z64').is_file()
          and (temp / 'rom/ge.z64').read_bytes() == Path(rom).read_bytes())
    check('a. A starts the game with it', 'launcher: start (' in log and 'menu-pump' in log)

    (temp / 'hacks').mkdir()
    (temp / 'hacks' / 'mine.ips').write_bytes(b'PATCHEOF')
    (temp / 'hacks' / 'readme.txt').write_text('not listed')
    log = play('mods', MODS, 'hacks', True, {'gevr_resume.txt': f'options {int(time.time()) + 20}\n'})
    check('b. B freed the page: the list opened a second time', log.count(LIST.format('openModPicker')) == 2,
          f'{log.count(LIST.format("openModPicker"))} times')
    check('b. the patch reached the import', log.count('launcher: ROM hack chosen') >= 1)

    (temp / 'pictures').mkdir()
    picture(temp / 'pictures' / 'me.png')
    (temp / 'pictures' / 'a.txt').write_text('not listed')
    log = play('face', FACE, 'pictures', True, {'goldeneye-vr.ini': INI})
    first = log.find(LIST.format('openPhotoPicker'))
    back = log.find('face: no picture chosen')
    again = log.find(LIST.format('openPhotoPicker'), back)
    check('c. the list over FACE; B is back on FACE, where A opens it again', 0 <= first < back < again)
    check('c. the picture goes to the line-up', log.find('face: lining up the front photo') > again > 0)

    if failed:
        print(f'run folders kept: {temp}')
    else:
        shutil.rmtree(temp, ignore_errors=True)
    print('FAIL: ' + ', '.join(failed) if failed else 'PASS: the game\'s own file list feeds every picker on the PC')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
