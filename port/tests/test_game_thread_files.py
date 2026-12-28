"""A slow drive never holds the picture up: in play, the game's own thread asks nothing of the disk.

A drive that is busy or asleep (a USB disk, a virus scanner, Android's /sdcard) answers in 50 ms to
seconds. In play the game's thread tried some 25 control files that are not there a few times a second
each, opened vr_debug.txt for every line of it, flushed gevr.log line by line and wrote the save game
itself: each of those could stop the picture and the sound (2026-12-27: two games on one USB drive
stood still for 2 to 22 s at a time, and so failed fifteen tests). Now a thread of its own watches the
control files (gevr_control.c), one writes the logs (gevr_log.c), one the settings and saves
(vr_settings.cpp gevrSaveSoon).

The hidden PC game on Linux, its calls to the disk noted by thread (file_calls_preload.c), plays Dam,
with the cartridge's art and with XBLA's: walks, fires, has the throwing knife and sixteen guns
in its hands, opens and closes the watch and the panel, changes a setting there. The first shot loads what it needs; from then on:
  a. the game's thread opens, looks for, moves and deletes no file (a control file that is there is
     the test's own, and is allowed);
  b. it still sees one that appears, in moments (gevr_cheat.txt: the watcher looks twice a second, the
     game every few frames, and a test machine draws a dozen a second), and logs it;
  c. with every other thread's disk calls 1.5 s long, no frame waits for them;
  d. and the settings and both logs are on the disk when the game has ended, whole.

Needs a PC build, the ROM and the XBLA files, found as test_split_playtest.py and test_oddjob_hats_play.py
find them; about two minutes. Nothing goes online.
"""
# gevr_run_tests: only on linux (LD_PRELOAD tells which thread asks)
import collections
import re
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from test_boot_straight import prepare
from test_death_texture_memory import link, unlink
from test_oddjob_hats_play import bean_files
from test_split_playtest import find_build, find_rom

ROOT = Path(__file__).resolve().parents[2]
# back to the throwing knives (two PP7s, one, they), on through the guns, then the watch, the panel and a setting
SCRIPT = """0 axis leftx 0 1
3000 wait intro-mode
5000 pad start 100
8000 pad start 100
8100 wait intro-mode: 0 -> 4
9000 capture
9200 click 80
10000 shot warm
12000 move 0 0 1
12100 axis lefty -1 1500
12700 pad x 100
12900 wait model GwppkZ
14400 pad x 100
15900 pad x 100
16100 wait oddjob hat: GthrowknifeZ
17000 click 60
""" + ''.join(f'{t} pad a 100\n{t + 650} click 60\n' for t in range(18000, 34000, 1000)) + """35000 pad start 100
37000 pad start 100
39000 pad back 100
40500 pad dpdown 100
41000 pad dpright 100
42500 pad b 100
44500 click 80
46500 shot last
52000 quit
"""


failed = []


def play(build, rom, xbla, look, temp, shim):
    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + f'{look}: {name}' + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(f'{look}: {name}')

    calls, slow, folder = temp / 'calls.txt', temp / 'slow', temp / 'game'
    art = folder / 'texture-packs' / 'ge007-bean' / 'files'
    ini = '[VR]\nFrameRate=60\n' + ('XblaVisualsMode=1\nActiveTexturePack=ge007-bean\n' if look == 'XBLA' else 'XblaVisualsMode=0\n')
    cmd, env, flags = prepare(build, rom, folder, SCRIPT, {'goldeneye-vr.ini': ini}, {
        'LD_PRELOAD': str(shim), 'GEVR_FILES_IN': str(folder), 'GEVR_FILES_OUT': str(calls), 'GEVR_FILES_SLOW': str(slow)})
    log = lambda: (folder / 'gevr.log').read_text(errors='replace') if (folder / 'gevr.log').exists() else ''

    def wait(pattern, seconds):
        end = time.monotonic() + seconds
        while not re.search(pattern, log()) and time.monotonic() < end and game.poll() is None:
            time.sleep(0.05)
        return re.search(pattern, log()) is not None

    def cheat(line):
        """a control file, whole at once, as adb push leaves it; the seconds until the game took it"""
        (folder / 'cheat.tmp').write_text(line)
        (folder / 'cheat.tmp').rename(folder / 'gevr_cheat.txt')
        since = time.monotonic()
        while (folder / 'gevr_cheat.txt').exists() and time.monotonic() - since < 10:
            time.sleep(0.02)
        return time.monotonic() - since

    before = 0
    if look == 'XBLA':
        link(xbla, art)
    try:
        with open(folder / 'out.txt', 'wb') as out:
            game = subprocess.Popen(cmd + ['--no-launcher', '--boot-stage', '33'], cwd=folder, env=env, stdout=out,
                                    stderr=subprocess.STDOUT, creationflags=flags)
        try:
            up = wait(r'wrote shots/warm', 150)
            time.sleep(1.0)
            first = len(calls.read_text().splitlines()) if calls.exists() else 0
            took = [cheat('allguns invincible\n')]
            check('b. a control file that appears is taken in moments', up and took[0] < 3.0, f'{took[0]:.2f} s')
            slow.write_text('')
            before = len(log())   # the first frame, its shaders and textures, may take long: not the drive's doing
            ended = wait(r'wrote shots/last', 150)
            last = len(calls.read_text().splitlines())
            slow.unlink()
            took.append(cheat('invincible\n'))
            # the watcher and the log's thread may each have just begun a call that takes 1.5 s: moments after those
            check('b. and again after the slow stretch', took[1] < 3.0 + 3.0, f'{took[1]:.2f} s')
            code = game.wait(60)
        except subprocess.TimeoutExpired:
            code = 'timeout'
        finally:
            if game.poll() is None:
                game.kill()
                game.wait()
    finally:
        if look == 'XBLA':
            unlink(art)   # first, always: a delete must never reach the XBLA files
    lines = [l.split(' ', 3) for l in calls.read_text(errors='replace').splitlines()[first:last]]
    mine = collections.Counter((call, path) for _, thread, call, path in lines
                               if thread == 'MAIN' and not path.endswith('gevr_cheat.txt') and not path.startswith('shots'))   # the test's own
    others = sum(1 for _, thread, _, _ in lines if thread != 'MAIN')
    text = log()
    check('a. in play the game\'s thread asks nothing of the disk', up and ended and not mine
          and ('gevr bean images:' in text) == (look == 'XBLA'),
          '; '.join(f'{n} x {call} {path}' for (call, path), n in mine.most_common(12)) or f'{others} calls, all of other threads')
    check('a. with the throwing knife in the hand too, whose mod was looked for every 2 s', 'oddjob hat: GthrowknifeZ' in text[before:])
    stood = re.findall(r'the game stood still, (\d+) ms left out', text[before:])
    check('c. a drive that takes 1.5 s an answer holds up no frame', others > 5 and not stood, f'{others} such calls; stood still: {stood}')
    ini = (folder / 'goldeneye-vr.ini').read_text(errors='replace') if (folder / 'goldeneye-vr.ini').exists() else ''
    check('d. the logs and settings are whole at the end', code == 0 and 'input script: quit' in text and 'shutdown' in text
          and '[VR]' in ini and len(ini) > 2000 and not list(folder.glob('*.tmp')), f'exit {code}, ini {len(ini)} bytes')


def main():
    build, rom, xbla = find_build(), find_rom(), bean_files()
    gcc = shutil.which('gcc') or shutil.which('clang')
    if not build or not rom or not xbla or not gcc:
        print('FAIL: needs a PC build, the ROM, the XBLA files (GEVR_PC_BUILD, GEVR_GE_ROM, GEVR_BEAN_FILES) and a C compiler')
        return 1
    temp = Path(tempfile.mkdtemp(prefix='gevr-thread-files-'))
    shim = temp / 'calls.so'
    subprocess.run([gcc, '-shared', '-fPIC', '-O1', '-Wall', '-Wno-nonnull-compare', str(ROOT / 'port/tests/file_calls_preload.c'),
                    '-o', str(shim), '-ldl'], check=True)
    for look in ('N64', 'XBLA'):
        (temp / look).mkdir()
        play(build, rom, xbla, look, temp / look, shim)
    if failed:
        print(f'FAIL: {", ".join(failed)} (logs in {temp})')
        return 1
    shutil.rmtree(temp, ignore_errors=True)
    print('PASS: the drive\'s speed is not the game\'s')
    return 0


if __name__ == '__main__':
    sys.exit(main())
