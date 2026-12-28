"""Menu sounds, off (issue #447: "an option to disable in-game menu tick sounds"): no menu makes one.

  a. port/include/gevr_menusound.h, compiled as it is: off, a file's sndPlaySfx plays nothing and gives NULL;
     on, it is the game's own; (sndPlaySfx)(...) is past it;
  b. every file that draws menus asks (front.c, options.c, mpmenu.c include it), and only the Rare logo's sound
     goes past it;
  c. a sound the menus use, played from any other file, is one of the few known to be no menu's click: a new
     page in a file of its own cannot bring a sound the setting does not silence;
  d. the real menus: two hidden copies of the PC game walk the folder with the d-pad, the stick, A and B, their
     sound written to a file (SDL's disk driver), the music off: with the setting on they are heard, off the file
     is silence from the folder's opening to the end.

d needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM) and is skipped without.
"""
import array
import os
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

root = Path(__file__).resolve().parents[2]
MENUS = ('src/game/front.c', 'src/game/options.c', 'src/game/mpmenu.c')
# no menu's clicks: a button cheat entered, the line that says a setting changed in play, an achievement won
KNOWN = {('src/game/cheat.c', 'CAMERA_BEEP1_SFX'): 3, ('src/game/bondview2.c', 'OPTION_CLICK2_SFX'): 1,
         ('src/game/gevr_achievements_game.c', 'OPTION_CHOOSE_SFX'): 1}
NATIVE = r'''
#include <stdio.h>
#include "gevr_menusound.h"
int VrMenuSounds = 1;
static int plays;
ALSoundState_ *(sndPlaySfx)(void *bank, int id, void *state) { (void)bank; (void)id; (void)state; plays++; return (ALSoundState_ *)&plays; }
int main(void) {
    int bad = sndPlaySfx(0, 1, 0) == 0 || plays != 1;
    VrMenuSounds = 0;
    bad |= sndPlaySfx(0, 1, 0) != 0 || plays != 1;
    bad |= (sndPlaySfx)(0, 1, 0) == 0 || plays != 2;
    return bad;
}
'''
failed = []


def check(name, ok, detail=''):
    print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
    if not ok:
        failed.append(name)


def native():
    with tempfile.TemporaryDirectory(prefix='gevr-menusound-') as temp:
        temp = Path(temp)
        (temp / 'snd.h').write_text('typedef struct ALSoundState_ ALSoundState_;\n'
                                    'ALSoundState_ *sndPlaySfx(void *bank, int id, void *state);\n')
        (temp / 'm.c').write_text(NATIVE)
        subprocess.run([shutil.which('gcc') or 'gcc', '-std=gnu11', '-I' + str(temp), '-I' + str(root / 'port/include'),
                        str(temp / 'm.c'), '-o', str(temp / 'm.exe')], check=True)
        check('a. off, a menu sound is not played', subprocess.run([str(temp / 'm.exe')]).returncode == 0)


def scan():
    text = lambda p: re.sub(r'/\*.*?\*/|//[^\n]*', '', p.read_text(encoding='utf-8', errors='replace'), flags=re.S)
    call = r'\(?\bsndPlaySfx\)?\s*\((?:\s*\([^()]*\))?\s*[^,()]*,\s*([A-Z]\w+_SFX)\b'
    menus = {name: text(root / name) for name in MENUS}
    check('b. the menus\' files ask Menu sounds', all('#include "gevr_menusound.h"' in t for t in menus.values()))
    past = [s for t in menus.values() for s in re.findall(r'\(sndPlaySfx\)\s*\([^,]*,\s*(\w+)', t)]
    check('b. only the Rare logo\'s sound goes past it', past == ['RARELOGO_SFX'] * 2, ' '.join(past))
    clicks = {s for t in menus.values() for s in re.findall(call, t)} - {'RARELOGO_SFX'}
    check('c. the menus\' own sounds are found', {'CAMERA_BEEP1_SFX', 'OPTION_CHOOSE_SFX', 'OPTION_CLICK2_SFX'} <= clicks, str(len(clicks)))
    # a door's, a gun's and the watch's own sounds are the world's too: the menus' alone are the clicks and beeps
    clicks = {s for s in clicks if re.match(r'(OPTION|CAMERA|MENU|WATCH_STATIC)', s)}
    seen = {}
    for folder in ('src', 'port/src', 'port/vr', 'port/flat', 'port/pc'):
        for path in (root / folder).rglob('*.c*'):
            name = path.relative_to(root).as_posix()
            if name in MENUS:
                continue
            for sound in re.findall(call, text(path)):
                if sound in clicks:
                    seen[name, sound] = seen.get((name, sound), 0) + 1
    check('c. no other file plays a menu\'s click', seen == KNOWN, str({k: v for k, v in seen.items() if KNOWN.get(k) != v}))


def play(build, rom, temp, sounds, heard):
    from test_boot_straight import run
    from test_online_folder import TO_FOLDER, script
    folder, tape = temp / str(sounds), temp / f'{sounds}.raw'
    mark = {}

    def watch():
        """where the tape was as the folder opened"""
        end = time.monotonic() + 100
        while time.monotonic() < end and 'at' not in mark:
            log = folder / 'vr_debug.txt'
            if log.exists() and 'multiplayer: folder open' in log.read_text(errors='replace'):
                mark['at'] = tape.stat().st_size
            time.sleep(0.05)
    watcher = threading.Thread(target=watch)
    watcher.start()
    steps = TO_FOLDER + ['21500 pad dpdown 100', '22000 pad dpdown 100', '22500 pad dpup 100', '23000 axis lefty -1 400',
                         '24000 pad a 100', '25500 pad b 100', '27000 pad dpdown 100', '28000 pad b 100', '30000 quit']
    code, log = run(build, rom, folder, script(steps),
                    {'goldeneye-vr.ini': f'[VR]\nFrameRate=60\nMusicVolume=0.00\nSfxVolume=1.00\nMenuSounds={sounds}\n'},
                    env_extra={'SDL_AUDIODRIVER': 'disk', 'SDL_DISKAUDIOFILE': str(tape)})
    watcher.join()
    samples = array.array('h', tape.read_bytes()[mark.get('at', 0) // 4 * 4:][:-4 or None]) if tape.exists() else array.array('h')
    # past the half second of sound already on its way as the folder opened
    samples = samples[2 * 32000:]
    heard[sounds] = code, 'at' in mark, len(samples), max(map(abs, samples), default=0), log


def real():
    from test_split_playtest import find_build, find_rom
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('SKIP d: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return
    heard = {}
    with tempfile.TemporaryDirectory(prefix='gevr-menusounds-', ignore_cleanup_errors=True) as temp:
        plays = [threading.Thread(target=play, args=(build, rom, Path(temp), s, heard)) for s in (1, 0)]
        for p in plays:
            p.start()
        for p in plays:
            p.join()
    for sounds, name in ((1, 'on'), (0, 'off')):
        code, opened, count, loudest, log = heard[sounds]
        pages = len(re.findall(r'folder: rows on page', log))
        check(f'd. Menu sounds {name}: the folder was played', code == 0 and opened and count > 100000 and pages >= 3,
              f'exit {code}, {count} samples, {pages} pages')
        check(f'd. Menu sounds {name}: ' + ('heard' if sounds else 'silence'), (loudest > 500) == bool(sounds), f'loudest {loudest}')


if __name__ == '__main__':
    native()
    scan()
    real()
    sys.exit(1 if failed else 0)
