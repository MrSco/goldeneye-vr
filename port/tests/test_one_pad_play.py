"""A flat game played with one gamepad and nothing else, as on the Apple TV (owner, 2026-12-26).

Two hidden, muted copies of the PC game at once, by a virtual pad's real buttons and sticks:

a. a mission: X is Previous weapon and A Next; A held and Fire tapped goes back too, GoldenEye's
   own way. Then the panel (Back): the left stick's crosshair chooses the Controls and
   Gamepad tabs with A, drags Look speed, and one d-pad tap is one step of the number shown;
b. the folder: on Coop Campaign's rows the stick has the crosshair, A chooses what it is on, and
   the d-pad steps the rows, the crosshair going with them.

Needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM); gevr_run_tests.py gives both.
"""
import math
import re
import struct
import sys
import time

from test_couch_kbm_play import Game, play_all
from test_online_folder import TO_COOP

SLOW = 0.36                             # of the stick: 0.2 of a push past its dead zone, so that a frame
SPEED = 0.05 + 0.95 * 0.2 ** 2          # late is a few pixels; of the canvas's width a second (flat_stick_pointer.h)
WIDTH = 1707                            # the panel's canvas in a 16:9 window, 960 high
# on it, in a mission (a 1280x720 shot's x / 0.75, (y - 15) / 0.75)
CONTROLS, GAMEPAD, LOOK_SPEED = (217, 163), (348, 210), (1037, 337)
RED = bytes((25, 30, 230))              # the crosshair's own colour (flat_launcher.cpp), as a bitmap has it


def hand(g):
    """player 1's gun, as it is drawn (lv.c test-players)"""
    found = re.findall(r'test-players: game \d+ .*?p0 hand (-?\d+)', g.log())
    return int(found[-1]) if found else None


def crosshair(g):
    """where the panel's crosshair is on the canvas, by its red in a shot of the window; None: nowhere"""
    shot(g, 'aim')
    bmp = (g.folder / 'shots' / 'aim.bmp').read_bytes()
    start, wide, high = struct.unpack_from('<I', bmp, 10)[0], *struct.unpack_from('<ii', bmp, 18)
    row, at = (wide * 3 + 3) & ~3, []
    for y in range(abs(high)):
        line = bmp[start + y * row:start + y * row + wide * 3]
        x = line.find(RED)
        while x >= 0:
            if x % 3 == 0:
                at.append((x // 3, high - 1 - y if high > 0 else y))
            x = line.find(RED, x + 1)
    if len(at) < 20:
        return None
    (left, right), (top, low) = ((min(v), max(v)) for v in zip(*at))
    return (left + right) / 2 / 0.75, ((top + low) / 2 - 15) / 0.75


def steer(g, x, y):
    """the panel's crosshair to x, y of the canvas: from its corner, down, then right; then looked at, and the
    rest of the way: a machine too slow for ten frames a second leaves it short (2026-12-28: by 100, and a slider
    was dragged back to the very number it had)"""
    ms = lambda way: int(1000 * abs(way) / (WIDTH * SPEED))
    g.put('gevr_script.txt', f'0 axis leftx -1 1700\n0 axis lefty -1 1700\n1800 axis lefty {SLOW} {ms(y)}\n'
                             f'{1900 + ms(y)} axis leftx {SLOW} {ms(x)}\n')
    g.taken('gevr_script.txt')
    time.sleep((2000 + ms(y) + ms(x)) / 1000)
    for _ in range(6):
        at = crosshair(g)
        if at is None:
            break
        right, down = x - at[0], y - at[1]
        if abs(right) < 14 and abs(down) < 14:
            return
        g.put('gevr_script.txt', f'0 axis leftx {math.copysign(SLOW, right)} {ms(right)}\n'
                                 f'{100 + ms(right)} axis lefty {math.copysign(SLOW, down)} {ms(down)}\n')
        g.taken('gevr_script.txt')
        time.sleep((300 + ms(right) + ms(down)) / 1000)
    g.check(f'the crosshair gets to {x}, {y}', False, f'at {at}')


def look_speed(g, was=None):
    """PadLookSpeed as it is saved, once it is no longer `was`"""
    end = time.monotonic() + 5
    while True:
        found = re.findall(r'^PadLookSpeed=([\d.]+)', (g.folder / 'goldeneye-vr.ini').read_text(errors='replace'), re.M)
        speed = float(found[-1]) if found else None
        if speed not in (None, was) or time.monotonic() > end:
            return speed
        time.sleep(0.2)


def shot(g, name):
    since = len(g.log())
    g.press(f'shot {name}', 0.1)
    g.wait(rf'wrote shots.{name}', 10, since)


def mission(g):
    if not g.check('Dam is up', g.wait(r'intro-mode: \d+ -> 4', 120)):
        return
    time.sleep(1)
    g.cheat('invincible hold8', 2.5)
    g.check('a KF7 in hand', hand(g) == 8, f'item {hand(g)}')
    g.press('pad x 120', 2.0)
    before = hand(g)
    g.check('X: the weapon before', before not in (None, 8), f'item {before}')
    g.press('pad a 120', 2.0)
    g.check('A: the next one again', hand(g) == 8, f'item {hand(g)}')
    # GoldenEye's own way: A steps on as it goes down, and each tap of Fire while it is held steps back
    g.put('gevr_script.txt', '0 pad a 2200\n500 axis righttrigger 1 120\n1300 axis righttrigger 1 120\n')
    g.taken('gevr_script.txt')
    time.sleep(4.0)
    g.check('A held, Fire tapped twice: the weapon before', hand(g) == before, f'item {hand(g)}')

    g.press('pad back 120', 2.0)
    steer(g, *CONTROLS)
    g.press('pad a 100', 1.0)
    steer(g, *GAMEPAD)
    g.press('pad a 100', 1.0)
    shot(g, 'gamepad')
    first = look_speed(g)
    steer(g, *LOOK_SPEED)
    g.put('gevr_script.txt', f'0 pad a 1500\n500 axis leftx {SLOW} 500\n')
    g.taken('gevr_script.txt')
    time.sleep(2.0)
    dragged = look_speed(g, first)
    shot(g, 'dragged')
    g.check('the crosshair drags Look speed', dragged != first, f'{first} -> {dragged}')
    g.press('pad dpup 100', 0.6)           # puts the crosshair away
    g.press('pad dpdown 100', 0.6)
    g.press('pad a 100', 0.6)
    speeds = [dragged]
    for _ in range(3):
        g.press('pad dpleft 80', 0.6)
        speeds.append(look_speed(g, speeds[-1]))
    shot(g, 'stepped')
    g.check('one d-pad tap is one step of its number', all(abs(a - b - 0.1) < 0.006 for a, b in zip(speeds, speeds[1:])),
            ' '.join(map(str, speeds)))


def folder(g):
    vr = g.folder / 'vr_debug.txt'
    text = lambda: vr.read_text(errors='replace') if vr.exists() else ''

    def says(pattern, seconds, since=0):
        end = time.monotonic() + seconds
        while pattern not in text()[since:] and time.monotonic() < end and g.game.poll() is None:
            time.sleep(0.1)
        return pattern in text()[since:]

    def info():
        found = re.findall(r'folder: info "(.*)"', text())
        return found[-1] if found else ''

    def nudge(line):
        """the stick up to the top of the page, from wherever the pointer was, then down a little at a time
        until the crosshair is on the row that says so"""
        g.press('axis lefty -1 1200', 1.5)
        for _ in range(45):
            if info() == line:
                return True
            g.press('axis lefty 0.32 100', 0.4)   # half a row
        return False

    open_games, code = 'Join a game someone else is hosting.', "Join a friend's game by its code."
    if not g.check('Coop Campaign is up', says('folder: rows on page 8:', 120)):
        return
    time.sleep(1.5)
    g.check('the stick puts the crosshair on Join with a Code', nudge(code), info())
    shot(g, 'crosshair')
    since = len(text())
    g.press('pad a 100', 0.5)
    g.check('A chooses what it is on', says('folder: rows on page 3:', 5, since))
    since = len(text())
    g.press('pad b 100', 0.5)
    if not says('folder: rows on page 8:', 2, since):
        g.press('pad b 100', 0.5)                 # the first ended the typing
    g.check('B: Coop Campaign again', says('folder: rows on page 8:', 5, since))
    time.sleep(1)
    nudge(code)
    g.press('pad dpup 100', 1.0)
    g.check('the d-pad steps to the row above', info() == open_games, info())
    shot(g, 'dpad')
    since = len(text())
    g.press('pad a 100', 0.5)
    g.check('A chooses its row, not the one under the crosshair', says('folder: rows on page 2:', 10, since))


def main():
    plays = [(mission, 'a', '0 axis leftx 0 1\n', None, ['--boot-stage', '33']),
             (folder, 'b', '0 axis leftx 0 1\n' + '\n'.join(TO_COOP) + '\n', None)]
    return play_all([p for p in plays if not sys.argv[1:] or p[1] in sys.argv[1:]])


if __name__ == '__main__':
    sys.exit(main())
