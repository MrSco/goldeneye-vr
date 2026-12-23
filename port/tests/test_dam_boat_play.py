"""The Dam speedboat, ridden on a flat screen with real keys, a gamepad and a finger (#442).

It was driven by the headset controllers' stick alone: on a PC the boat could be boarded and never
moved, from the first PC build to v0.6.6. test_speedboat runs its arithmetic and the "boat" ride was
only ever tried through gevr_input.txt, which writes that very stick, so nothing noticed. Here the
hidden, muted PC game plays solo Dam and presses what a player presses:

a. beside the hull at the north jetty, E boards;
b. with nothing held the boat stays where it is;
c. W takes it across, and E steps off at the island;
d. a few steps back to the hull (he stands 4.7 m off, it boards from 3.5), E boards again, and a gamepad's stick drives it: back in reverse to the jetty, and off;
e. E boards once more, and a finger on the touch stick rides it out again;
f. clear of the dock, which stops a turn as well, A turns the bow one way and D the other, and the
   gamepad's stick turns it as they do.

Needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM); gevr_run_tests.py gives both.
"""
import math
import re
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from test_boot_straight import logs, prepare
from test_split_playtest import find_build, find_rom

JETTY = 'at 1048 -522 -7330 180\n'   # beside the hull: pad 238, the jetty the boat is launched from
RIDE = re.compile(r'dam boat: ride at (-?\d+) (-?\d+) yaw (-?[\d.]+), stick (-?\d+) (-?\d+)')


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    folder = Path(tempfile.mkdtemp(prefix='gevr-dam-boat-'))
    cmd, env, flags = prepare(build, rom, folder, '0 axis leftx 0 1\n3000 wait intro-mode\n5000 pad start 100\n8000 pad start 100\n')
    env['SDL_AUDIODRIVER'] = 'dummy'
    failed = []

    def check(label, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + label + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(label)

    def put(name, text):
        for _ in range(100):          # the last one is read first
            if not (folder / name).exists():
                break
            time.sleep(0.1)
        (folder / (name + '.new')).write_text(text)
        (folder / (name + '.new')).replace(folder / name)

    def wait(pattern, seconds, since=0):
        end = time.monotonic() + seconds
        while time.monotonic() < end and game.poll() is None:
            found = re.search(pattern, logs(folder)[since:])
            if found:
                return found
            time.sleep(0.2)
        return None

    def where():
        """the ride's newest place, once it has logged one after now (it logs each second)"""
        seen = len(RIDE.findall(logs(folder)))
        end = time.monotonic() + 8
        while time.monotonic() < end and game.poll() is None:
            now = RIDE.findall(logs(folder))
            if len(now) > seen:
                return tuple(float(v) for v in now[-1])
            time.sleep(0.2)
        return None

    def hold(command, ms):
        """held for ms, and let go; the ride's place then"""
        put('gevr_script.txt', f'0 {command} {ms}\n')
        time.sleep(ms / 1000 + 1.0)
        return where()

    def press_e(pattern):
        since = len(logs(folder))
        put('gevr_script.txt', '0 key E 120\n')
        return wait(pattern, 5, since)

    def cross(command, pattern):
        """held all the way over (the island is 295 m out, 21 s; the hull stops at either end), then E"""
        for ms in (24000, 6000, 6000):    # more only for a machine that plays slowly
            hold(command, ms)
            if press_e(pattern):
                return True
        return False

    out = open(folder / 'out.txt', 'wb')
    game = subprocess.Popen(cmd + ['--no-launcher', '--boot-stage', '33'], cwd=folder, env=env, stdout=out,
                            stderr=subprocess.STDOUT, creationflags=flags)
    try:
        jetty = wait(r'dam boat: north jetty pad (\d+), island pad (\d+)', 90)
        check('the boat is at the jetty', bool(jetty), jetty.group(0) if jetty else 'no boat')
        if jetty:
            wait(r'intro-mode: 0 -> 4', 40)
            time.sleep(4)
            put('gevr_cheat.txt', 'invincible\n')
            put('gevr_warp.txt', JETTY)
            time.sleep(3)
            check('a. E boards at the jetty', bool(press_e(r'dam boat: boarded')))
            first, second = where(), where()
            check('b. with nothing held it stays', first and second and first[:3] == second[:3], f'{first} {second}')
            check('c. W reaches the island, and E steps off there', cross('key W', r'dam boat: stepped off at the island'))
            boarded = None
            for _ in range(6):
                put('gevr_script.txt', '0 key S 350\n')   # he still faces the island
                time.sleep(1.2)
                boarded = press_e(r'dam boat: boarded')
                if boarded:
                    break
            check('d. walked back to the hull, E boards again', bool(boarded))
            check("d. a gamepad's stick rides it back, and off at the jetty",
                  cross('axis lefty 1.0', r'dam boat: stepped off at the north jetty'))
            check('e. E boards once more', bool(press_e(r'dam boat: boarded')))
            before = where()
            # the stick floats where the finger lands (flat_touch.cpp): down, up the screen, held there
            put('gevr_script.txt', '0 touch down 200 700\n100 touch move 200 600\n200 touch move 200 450\n1700 touch up\n')
            time.sleep(3)
            after = where()
            check('e. a finger rides it out', before and after and math.dist(before[:2], after[:2]) > 700,
                  f'{before and before[:2]} to {after and after[:2]}')
            yaw = [after] + [hold(c, 500) for c in ('key A', 'key D', 'axis leftx -1.0', 'axis leftx 1.0')]
            turn = [math.sin(b[2] - a[2]) if a and b else 0.0 for a, b in zip(yaw, yaw[1:])]
            check('f. A and D turn the bow, and the gamepad as they do',
                  min(map(abs, turn)) > 0.2 and turn[0] * turn[1] < 0 and turn[0] * turn[2] > 0 and turn[1] * turn[3] > 0,
                  f'yaw {[p and p[2] for p in yaw]}')
        check('the game ran to the end', game.poll() is None)
    finally:
        if game.poll() is None:
            game.kill()
        game.wait()
        out.close()
    if failed:
        print(f'run folder kept: {folder}')
        print('\n'.join(l for l in logs(folder).splitlines() if 'dam boat' in l)[-3000:])
    else:
        shutil.rmtree(folder, ignore_errors=True)
    print('FAIL' if failed else 'PASS: the Dam speedboat rides with keys, a gamepad and a finger')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
