"""The watch's Controls page shows the player's gamepad, played: Dam on hidden, muted PC copies.

The page drew the Meta Touch pair whatever the player held. With a gamepad connected it now
draws an Xbox 360 pad (the owner's STL, port/src/gevr_pad360_model_data.c; src/game/gevr_touch.c
gevrPadRender), its parts moving and lighting as they are held, over lists of what each control
does from the player's binds in the N64 page's words. A player on the keyboard and mouse sees
those (port/src/gevr_kbm_model_data.c, gevrKbmRender); until 2026-12-21 it was the Touch pair,
its parts jumping with what the stack held (owner: "they kind of glitch out").

  a. a virtual gamepad plays: the log says the page shows the 360 pad, the pad's white body is
     on the page, and holding RT and A lights their rows (RT: Fire, A / X: Weapon) and not LT's
  b. the keyboard alone (no pad connected): the log says the page shows the keyboard and mouse,
     white caps stand on it, the picture is the same shot after shot at rest (those without
     GoldenEye's own static, which fades the page now and then), and holding W and
     the left mouse button lights their rows (WASD: Move, L-Click: Fire) and not the right one's

Needs a PC build (GEVR_PC_BUILD or tools/build_pc.py's) and the ROM (GEVR_GE_ROM);
gevr_run_tests.py gives them.
"""
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_boot_straight import logs, prepare  # noqa: E402
from test_split_playtest import find_build, find_rom  # noqa: E402

SKIP, PAUSE = 12000, 16000   # the intro skipped; START opens the watch on the mission status
SCREEN = '[Video]\nDefaultWidth=1280\nDefaultHeight=720\nDefaultFullscreen=0\n'
INI = '[VR]\nFrameRate=60\nXblaVisualsMode=0\n'

# The page's 320 x 240 at 3x in the 1280 x 720 window (4:3 in the middle): the pad stands
# above the lists, whose rows start at 133 and step 13 (gevr_touch.c GEVR_TOUCH_ROW_*), the
# left list at 36 and the right at 164.
PAD = (440, 160, 840, 390)
# Nothing but the page's green: even (a spread of 0.8) on a clean page, 10 and up in the static's
# noise. The static outlasts a second: three shots 0.35 s apart were once all in it (2026-12-24)
BLANK = (860, 110, 1000, 170)
RESTS, HELDS = 8, 6


def row_box(right, row, width=30):
    x = 160 + 3 * (164 if right else 36)
    y = 3 * (133 + 13 * row)
    return (x, y + 3, x + 3 * width, y + 27)


RT, LT, AX = row_box(True, 0, 16), row_box(False, 0, 16), row_box(True, 4)
WASD, LCLICK, RCLICK = row_box(False, 0), row_box(True, 1), row_box(True, 2)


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
        lines += [f'{t} axis righttrigger 1.0 4500', f'{t} pad a 4500']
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


def clean(images):
    """the shots with no static on the page"""
    import numpy as np
    return [im for im in images if np.asarray(im.convert('RGB').crop(BLANK))[..., 1].astype(int).std() < 3]


def play(build, rom, pad):
    """{shot kind: [PIL images]}, gevr.log, the run's folder"""
    from PIL import Image
    folder = Path(tempfile.mkdtemp(prefix='gevr-pad360-'))
    cmd, env, flags = prepare(build, rom, folder, script(pad), {'goldeneye.ini': SCREEN, 'goldeneye-vr.ini': INI})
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
    print(f'{"gamepad" if pad else "keyboard"}: clean shots: ' + ', '.join(f'{k} {len(clean(v))} of {len(v)}' for k, v in shots.items()))
    shots = {k: clean(v) for k, v in shots.items()}
    return shots, logs(folder), folder


def best(images, box):
    """the most of the shots"""
    return max((white(im, box) for im in images), default=0)


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('SKIP: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 0
    failures, folders = [], []

    shots, log, folder = play(build, rom, pad=True)
    folders.append(folder)
    body = best(shots.get('rest', []), PAD)
    print(f'gamepad: pad white {body}, held RT {best(shots.get("held", []), RT)}, '
          f'A / X {best(shots.get("held", []), AX)}, LT {best(shots.get("held", []), LT)} '
          f'(at rest RT {best(shots.get("rest", []), RT)})')
    if 'watch controls: the 360 pad' not in log:
        failures.append('gamepad: the page never showed the 360 pad')
    if len(shots.get('rest', [])) < 3 or not shots.get('held'):
        failures.append(f'gamepad: clean shots missing ({folder})')
    else:
        if body < 15000:
            failures.append(f'gamepad: no white pad on the page ({body} white pixels; ~30000)')
        if best(shots['held'], RT) < 40 or best(shots['held'], AX) < 20:
            failures.append('gamepad: RT and A held, their rows did not light')
        if best(shots['held'], LT) > 10 or best(shots['rest'], RT) > 10:
            failures.append('gamepad: a row lit that was not held')

    shots, log, folder = play(build, rom, pad=False)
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

    if failures:
        print('FAIL: ' + '; '.join(failures))
        return 1
    for f in folders:
        shutil.rmtree(f, ignore_errors=True)
    print('PASS: a gamepad shows the 360 pad and the keyboard and mouse themselves, what is held lit')
    return 0


if __name__ == '__main__':
    sys.exit(main())
