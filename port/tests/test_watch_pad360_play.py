"""The watch's Controls page shows the player's gamepad, played: Dam on hidden, muted PC copies.

The page drew the Meta Touch pair whatever the player held. With a gamepad connected it now
draws an Xbox 360 pad (the owner's STL, port/src/gevr_pad360_model_data.c; src/game/gevr_touch.c
gevrPadRender), its parts moving and lighting as they are held, over lists of what each control
does from the player's binds in the N64 page's words. A player on the keyboard and mouse sees
those (port/src/gevr_kbm_model_data.c, gevrKbmRender); until 2026-12-21 it was the Touch pair,
its parts jumping with what the stack held (owner: "they kind of glitch out").

  a. a virtual gamepad plays: the log says the page shows the 360 pad, the pad's white body is
     on the page, and holding RT, A and Y lights their rows (RT: Fire, A: Weapon, B / Y: Action)
     and not LT's or X's (Prev weapon). With A and X apart the page has a seventh row: B / Y fell
     off it, unseen, until the full suite of 2026-12-28 (V: View had, on the keyboard's page)
  b. the keyboard alone (no pad connected): the log says the page shows the keyboard and mouse,
     white caps stand on it, the picture is the same shot after shot at rest (those without
     GoldenEye's own static, which fades the page now and then), and holding W and
     the left mouse button lights their rows (WASD: Move, L-Click: Fire) and not the right one's;
     its seventh row (V: View) is on the page
  c. a gamepad with A, X, B and Y each on something else: eight rows on the right, closer together
     (Y's was off the page: found in the code review of 2026-12-28), the last on the page and lit
  d. no page ran out of room for a row (gevr_touch.c gevrPadRow says so)

Needs a PC build (GEVR_PC_BUILD or tools/build_pc.py's) and the ROM (GEVR_GE_ROM);
gevr_run_tests.py gives them.
"""
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_boot_straight import logs, prepare  # noqa: E402
from test_split_playtest import find_build, find_rom  # noqa: E402

SKIP, PAUSE = 12000, 16000   # the intro skipped; START opens the watch on the mission status
SCREEN = '[Video]\nDefaultWidth=1280\nDefaultHeight=720\nDefaultFullscreen=0\n'
INI = '[VR]\nFrameRate=60\nXblaVisualsMode=0\n'

# The page's 320 x 240 at 3x in the 1280 x 720 window (4:3 in the middle): the pad stands
# above the lists, whose rows start at 133 and step 11, seven on a side (gevr_touch.c
# GEVR_TOUCH_ROW_Y, GEVR_PAD_ROW_PITCH), the left list at 36 or before it and the right at 164 or
# before it, as its widest line lets it.
PAD = (440, 160, 840, 390)
# Nothing but the page's green: even (a spread of 0.8) on a clean page, 10 and up in the static's
# noise. The static outlasts a second: three shots 0.35 s apart were once all in it (2026-12-24)
BLANK = (860, 110, 1000, 170)
RESTS, HELDS = 8, 6


def row_box(right, row, width=36, pitch=11):
    x = 160 + 3 * (158 if right else 30)
    y = 3 * (133 + pitch * row)
    return (x, y + 3, x + 3 * width, y + 3 * pitch - 6)


RT, A, X, BY = (row_box(True, k) for k in (0, 4, 5, 6))
LT = row_box(False, 0)
RT8, A8, X8, B8, Y8 = (row_box(True, k, pitch=9) for k in (0, 4, 5, 6, 7))
EIGHT = '[Input.Player1.Binds]\nA_BUTTON=Q, JOY1_A\nPREV_WEAPON=MOUSE_WHEEL_UP, JOY1_X\nB_BUTTON=E, JOY1_B\nCROUCH=C, JOY1_Y\n'
WASD, LCLICK, RCLICK, VIEW = row_box(False, 0), row_box(True, 1), row_box(True, 2), row_box(True, 6)


def script(pad):
    if pad:
        press = lambda t, what: f'{t} pad {what} 120'  # noqa: E731
        lines = [f'{SKIP - 1} wait intro-mode: 0 -> 3', press(SKIP, 'start'), f'{SKIP + 200} wait intro-mode: 0 -> 4',
                 press(PAUSE, 'start'), f'{PAUSE + 100} wait watch: open, game paused']
        turn = 'dpright'
    else:
        press = lambda t, what: f'{t} key {what} 120'  # noqa: E731
        lines = [f'{SKIP - 1} wait intro-mode: 0 -> 3', press(SKIP, 'Return'), f'{SKIP + 200} wait intro-mode: 0 -> 4',
                 press(PAUSE, 'Return'), f'{PAUSE + 100} wait watch: open, game paused']
        turn = 'Right'
    t = PAUSE + 1500
    for _ in range(2):   # mission status, inventory, controls
        lines.append(press(t, turn))
        t += 1500
    t += 1000
    for k in range(RESTS):
        lines.append(f'{t} shot rest_{k}')
        t += 600
    if pad:
        lines += [f'{t} axis righttrigger 1.0 4500', f'{t} pad a 4500', f'{t} pad y 4500']
        t += 900
        for k in range(HELDS):
            lines.append(f'{t} shot held_{k}')
            t += 550
        t += 1200
    else:
        lines += [f'{t} key W 4500', f'{t} click 4500']
        t += 900
        for k in range(HELDS):
            lines.append(f'{t} shot held_{k}')
            t += 550
        t += 1200
    lines.append(f'{t + 500} quit')
    return '\n'.join(lines) + '\n'


def white(img, box):
    """pixels near white (the pad's body, a lit row's letters; the page's green text has no red)"""
    import numpy as np
    a = np.asarray(img.convert('RGB').crop(box)).astype(int)
    return int((a.min(axis=2) > 170).sum())


def green(img, box):
    """pixels of a row's letters, lit or not"""
    import numpy as np
    a = np.asarray(img.convert('RGB').crop(box)).astype(int)
    return int((a[..., 1] > 100).sum())


def clean(images):
    """the shots with no static on the page"""
    import numpy as np
    return [im for im in images if np.asarray(im.convert('RGB').crop(BLANK))[..., 1].astype(int).std() < 3]


def play(build, rom, pad, binds=''):
    """{shot kind: [PIL images]}, gevr.log, the run's folder"""
    from PIL import Image
    folder = Path(tempfile.mkdtemp(prefix='gevr-pad360-'))
    cmd, env, flags = prepare(build, rom, folder, script(pad), {'goldeneye.ini': SCREEN + binds, 'goldeneye-vr.ini': INI})
    env['SDL_AUDIODRIVER'] = 'dummy'
    with open(folder / 'out.txt', 'wb') as out:
        try:
            subprocess.run(cmd + ['--no-launcher', '--boot-stage', '33'], cwd=folder, env=env, stdout=out,
                           stderr=subprocess.STDOUT, creationflags=flags, timeout=240)
        except subprocess.TimeoutExpired:
            pass
    shots = {}
    for f in sorted((folder / 'shots').glob('*.bmp')):
        shots.setdefault(f.stem.split('_')[0], []).append(Image.open(f).copy())
    print(f'{"gamepad, eight rows" if binds else "gamepad" if pad else "keyboard"}: clean shots: ' + ', '.join(f'{k} {len(clean(v))} of {len(v)}' for k, v in shots.items()))
    shots = {k: clean(v) for k, v in shots.items()}
    return shots, logs(folder), folder


def played(build, rom, pad, binds=''):
    """play, again when the static was over most of its shots: it comes by chance and may last (all but
    three of one run's, 2026-12-28)"""
    for _ in range(3):
        shots, log, folder = play(build, rom, pad, binds)
        if len(shots.get('rest', [])) >= 3 and shots.get('held'):
            break
    return shots, log, folder


def best(images, box):
    """the most of the shots"""
    return max((white(im, box) for im in images), default=0)


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('SKIP: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 0
    failures, folders = [], []
    with ThreadPoolExecutor(3) as pool:
        plays = [pool.submit(played, build, rom, *what) for what in ((True,), (False,), (True, EIGHT))]
        plays = [p.result() for p in plays]

    shots, log, folder = plays[0]
    folders.append(folder)
    body = best(shots.get('rest', []), PAD)
    print(f'gamepad: pad white {body}, held RT {best(shots.get("held", []), RT)}, '
          f'A {best(shots.get("held", []), A)}, X {best(shots.get("held", []), X)}, '
          f'B / Y {best(shots.get("held", []), BY)}, LT {best(shots.get("held", []), LT)} '
          f'(at rest RT {best(shots.get("rest", []), RT)})')
    if 'watch controls: the 360 pad' not in log:
        failures.append('gamepad: the page never showed the 360 pad')
    if len(shots.get('rest', [])) < 3 or not shots.get('held'):
        failures.append(f'gamepad: clean shots missing ({folder})')
    else:
        if body < 15000:
            failures.append(f'gamepad: no white pad on the page ({body} white pixels; ~30000)')
        if best(shots['held'], RT) < 40 or best(shots['held'], A) < 20 or best(shots['held'], BY) < 20:
            failures.append('gamepad: RT, A and Y held, their rows did not light')
        if max(best(shots['held'], LT), best(shots['held'], X), best(shots['rest'], RT)) > 10:
            failures.append('gamepad: a row lit that was not held')

    pad_log = log
    shots, eight_log, folder = plays[2]
    folders.append(folder)
    rest, held = shots.get('rest', []), shots.get('held', [])
    if len(rest) < 3 or not held:
        failures.append(f'eight rows: clean shots missing ({folder})')
    else:
        lit = {name: best(held, box) for name, box in (('RT', RT8), ('A', A8), ('X', X8), ('B', B8), ('Y', Y8))}
        there = max(green(im, Y8) for im in rest)
        print(f'gamepad, eight rows: held {lit}, Y at rest {there}')
        if min(lit['RT'], lit['A'], lit['Y']) < 8:   # letters, the smaller for the closer rows
            failures.append(f'eight rows: RT, A and Y held, their rows did not light ({lit})')
        if max(lit['X'], lit['B']) > 10:
            failures.append(f'eight rows: a row lit that was not held ({lit})')
        if there < 15:
            failures.append(f'eight rows: the last is not on the page ({there} pixels)')

    shots, log, folder = plays[1]
    folders.append(folder)
    body = best(shots.get('rest', []), PAD)
    rest, held = shots.get('rest', []), shots.get('held', [])
    print(f'keyboard: white {body}, held WASD {best(held, WASD)}, L-Click {best(held, LCLICK)}, '
          f'R-Click {best(held, RCLICK)} (at rest WASD {best(rest, WASD)})')
    if 'watch controls: the keyboard and mouse' not in log:
        failures.append('keyboard: the page never showed the keyboard and mouse')
    if len(rest) < 3 or not held:
        failures.append(f'keyboard: clean shots missing ({folder})')
    else:
        if body < 15000:
            failures.append(f'keyboard: no white keyboard on the page ({body} white pixels)')
        whites = sorted(white(im, PAD) for im in rest)
        if whites[-1] - whites[0] > 400:
            failures.append(f'keyboard: it moves with nothing held ({whites})')
        if best(held, WASD) < 40 or best(held, LCLICK) < 40:
            failures.append('keyboard: W and the left button held, their rows did not light')
        if best(held, RCLICK) > 10 or best(rest, WASD) > 10:
            failures.append('keyboard: a row lit that was not held')
        view = max(green(im, VIEW) for im in rest)
        if view < 15:
            failures.append(f'keyboard: no V: View row on the page ({view} pixels)')
    for name, text in (('gamepad', pad_log), ('gamepad, eight rows', eight_log), ('keyboard', log)):
        for line in text.splitlines():
            if 'watch controls: no room' in line:
                failures.append(f'{name}: {line[20:]}')

    if failures:
        print('FAIL: ' + '; '.join(failures))
        return 1
    for f in folders:
        shutil.rmtree(f, ignore_errors=True)
    print('PASS: a gamepad shows the 360 pad and the keyboard and mouse themselves, what is held lit')
    return 0


if __name__ == '__main__':
    sys.exit(main())
