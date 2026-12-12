"""The watch's detonator gives off no light when pressed, with Dynamic lights On (#404).

A player's report: "watch detonator glows with dyna lights on". The game fires the
detonator (ITEM_TRIGGER) through the guns' path (gunfire.c sets the shot flag for it as for
a pistol), and the dynamic lights (gevr_dlights.c gevrDlightGunFlash) lit every item they
did not list as a muzzle flash: the watch lit the room round the hand. Now only guns light.

One copy plays Facility on the hidden PC build with Dynamic lights On (cheat hook "dl2"):
  a. the detonator in hand ("hold30"), the trigger pressed: its shots reach the lights
     (the cheat hook "dlstat" counts them), and none of them lights;
  b. the frames round the press: the room (above the arm) gets no brighter;
  c. the same with the PP7 ("hold4"), as the control: its shots light, and the room
     brightens, so (a) and (b) can see a light.
Needs a PC build and the ROM, found as test_split_playtest.py finds them. The window stays
hidden and nothing goes online (127.0.0.1, GEVR_TEST_LOOPBACK).
"""
import re
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from test_boot_straight import logs, prepare
from test_house_holes import read_bmp
from test_split_playtest import find_build, find_rom

ITEM_WPPK, ITEM_REMOTEMINE, ITEM_TRIGGER = 4, 29, 30
STATS = re.compile(r'cheathook: dynamic lights shots (\d+) lit (\d+)')


def room_luma(path):
    """the mean brightness of the room above the arm: the top three fifths of the frame"""
    width, height, rows = read_bmp(path)
    total = count = 0
    for y in range(0, height * 3 // 5, 2):
        for x in range(0, width, 2):
            r, g, b = rows[y][x]
            total += 0.299 * r + 0.587 * g + 0.114 * b
            count += 1
    return total / max(count, 1)


def burst_rise(folder, name):
    """how much the room brightens over the burst: its brightest frame against its first"""
    frames = sorted((Path(folder) / 'shots').glob(f'{name}_*.bmp'))
    if len(frames) < 8:
        return None, len(frames)
    lumas = [room_luma(f) for f in frames]
    return max(lumas) - lumas[0], len(frames)


def play(build, rom, folder):
    """Facility, lights On: the detonator pressed, then the PP7 fired; the log"""
    folder = Path(folder)
    cmd, env, flags = prepare(build, rom, folder, '5000 pad start 100\n6500 pad start 100\n150000 quit\n')
    cmd += ['--no-launcher', '--boot-stage', '34']

    def cheat(text):
        tmp = folder / 'gevr_cheat.txt.tmp'
        tmp.write_text(text + '\n')
        tmp.replace(folder / 'gevr_cheat.txt')

    def fire(name):
        # the frames round the press: a few before it, the flash and its fade after
        (folder / 'gevr_script.txt').write_text(f'0 burst {name} 40\n150 axis righttrigger 1 250\n')

    with open(folder / 'out.txt', 'wb') as out:
        game = subprocess.Popen(cmd, cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags)
        start, step, at = time.time(), 0, time.time()
        try:
            while game.poll() is None and time.time() - start < 150:
                text = (folder / 'gevr.log').read_text(errors='replace') if (folder / 'gevr.log').exists() else ''
                if step == 0 and time.time() - at > 2.0:
                    cheat('invincible dl2')   # again until a level takes it
                    at = time.time()
                    step = 1 if 'cheathook: dynamic lights 2' in text else 0
                elif step == 1 and time.time() - at > 8.0:   # past the level's opening draw of its gun
                    cheat(f'maxammo give{ITEM_REMOTEMINE} hold{ITEM_TRIGGER} dlstat')   # it needs remote mines
                    step, at = 2, time.time()
                elif step == 2 and f'cheathook: hold item {ITEM_TRIGGER}' in text and time.time() - at > 3.0:
                    fire('det')
                    step, at = 3, time.time()
                elif step == 3 and time.time() - at > 4.0:
                    cheat('dlstat')
                    step, at = 4, time.time()
                elif step == 4 and len(STATS.findall(text)) >= 2 and time.time() - at > 1.0:
                    cheat(f'hold{ITEM_WPPK}')
                    step, at = 5, time.time()
                elif step == 5 and f'cheathook: hold item {ITEM_WPPK}' in text and time.time() - at > 3.0:
                    fire('pp7')
                    step, at = 6, time.time()
                elif step == 6 and time.time() - at > 4.0:
                    cheat('dlstat')
                    step, at = 7, time.time()
                elif step == 7 and (len(STATS.findall(text)) >= 3 or time.time() - at > 10):
                    break
                time.sleep(0.25)
        finally:
            if game.poll() is None:
                game.kill()
            game.wait()
    return logs(folder)


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    temp = Path(tempfile.mkdtemp(prefix='gevr-detonator-light-'))
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    play(build, rom, temp)
    log = (temp / 'gevr.log').read_text(errors='replace')   # logs() also has vr_debug.txt's copy
    stats = [(int(s), int(n)) for s, n in STATS.findall(log)]
    check('the level took Dynamic lights On', 'cheathook: dynamic lights 2' in log)
    check('Bond held the detonator, then the PP7',
          f'cheathook: hold item {ITEM_TRIGGER}' in log and f'cheathook: hold item {ITEM_WPPK}' in log)
    check('the three counts came', len(stats) >= 3, str(stats))
    if len(stats) >= 3:
        (det_shots, det_lit), (pp7_shots, pp7_lit) = stats[1], stats[2]
        check('a. the detonator\'s press reaches the lights', det_shots > 0, f'{det_shots} shots')
        check('a. and gives no light', det_lit == 0, f'{det_lit} of {det_shots} lit')
        check('c. the PP7\'s shot lights', pp7_shots > 0 and pp7_lit > 0, f'{pp7_lit} of {pp7_shots} lit')
    det, det_n = burst_rise(temp, 'det')
    pp7, pp7_n = burst_rise(temp, 'pp7')
    check('the frames round both presses came', det is not None and pp7 is not None, f'{det_n} and {pp7_n} frames')
    if det is not None and pp7 is not None:
        check('c. the PP7\'s flash brightens the room', pp7 > 1.5, f'+{pp7:.2f}')
        check('b. the detonator\'s press does not', det < 0.5 and det < pp7 / 4, f'+{det:.2f} against the PP7\'s +{pp7:.2f}')

    if failed:
        print(f'run folder kept: {temp}')
    else:
        shutil.rmtree(temp, ignore_errors=True)
    print('FAIL' if failed else 'PASS: the detonator gives off no light; guns still do')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
