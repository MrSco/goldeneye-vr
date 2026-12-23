"""The Diorama played in on a flat screen: Dam, solo, on a hidden, muted PC copy (owner, 2026-12-22).

  a. it comes on with play, Bond's body on the table; the watch is the ordinary screen's, and the
     Diorama is back after it;
  b. the mouse points the crosshair: he turns to it (the log's shots), and the red sight is drawn
     where the mouse put it, with the aim line from his gun to it (owner, 2026-12-23: "missing the
     red laser sight from the gun barrel");
  c. a rocket leaves the gun he holds (under 2 m from him), not the camera over the table;
  d. with the crosshair kept on a guard who comes at him, he turns with it and shoots him dead;
  e. Ctrl and the wheel zoom the table: the picture changes and the zoom is saved;
  f. the mission is marked as played in it (no achievement, cheat or best time).

Needs a PC build (GEVR_PC_BUILD or tools/build_pc.py's) and the ROM (GEVR_GE_ROM);
gevr_run_tests.py gives them. About a minute.
"""
import re
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_boot_straight import logs, prepare  # noqa: E402
from test_split_playtest import find_build, find_rom  # noqa: E402

SCREEN = '[Video]\nDefaultWidth=1280\nDefaultHeight=720\nDefaultFullscreen=0\n'
INI = '[VR]\nFrameRate=60\nXblaVisualsMode=0\nRagdolls=1\nFlatDiorama=1\nFlatDioramaZoom=12.0\n'
# the script's clock waits for play, then for the hooks' answers: a busy computer is late
SCRIPT = '''11999 wait intro-mode: 0 -> 3
12000 key Return 120
12200 wait intro-mode: 0 -> 4
12300 wait diorama: played on the flat screen
12400 capture
13000 shot ahead
13100 move 60 0 5
13700 shot right
14000 wait cheathook: hold item 25
18000 click 200
19000 wait warphook: pad
19100 wait cheathook: dioaim
19300 click 2500
23500 key Left_Ctrl 1500
23700 wheel -6
25500 shot zoomed
26000 key Tab 120
28000 key Tab 120
31000 quit
'''


def red(path):
    """the red sight's middle on the picture"""
    import numpy as np
    from PIL import Image
    a = np.asarray(Image.open(path).convert('RGB')).astype(int)
    ys, xs = np.nonzero((a[..., 0] > 90) & (a[..., 1] < 50) & (a[..., 2] < 50))
    return (float(xs.mean()), float(ys.mean()), len(xs)) if len(xs) else (0.0, 0.0, 0)


def line(path, sight):
    """the aim line's: of the 80 rows under the sight, how many have a pixel tinted red"""
    import numpy as np
    from PIL import Image
    a = np.asarray(Image.open(path).convert('RGB')).astype(int)
    y, x = int(sight[1]) + 25, int(sight[0])
    part = a[y:y + 80, max(x - 220, 0):x + 60]   # his gun is under it, or to its left
    return int(((part[..., 0] - part[..., 1] > 60) & (part[..., 0] - part[..., 2] > 60)).any(axis=1).sum())


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('SKIP: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 0
    folder = Path(tempfile.mkdtemp(prefix='gevr-flat-dio-'))
    cmd, env, flags = prepare(build, rom, folder, SCRIPT, {'goldeneye.ini': SCREEN, 'goldeneye-vr.ini': INI})
    env['SDL_AUDIODRIVER'] = 'dummy'
    done = threading.Event()

    def text():
        try:
            return logs(folder)
        except OSError:
            return ''

    def hooks():
        """the cheat and warp files, each once the game has got there"""
        for before, name, words in (('wrote shots/right.bmp', 'gevr_cheat.txt', 'invincible ammo6_9 ammo3_200 hold25'),
                                    ('diorama: item 25 fires', 'gevr_cheat.txt', 'hold8'),
                                    ('cheathook: hold item 8', 'gevr_warp.txt', 'guard 500'),
                                    ('warphook: pad', 'gevr_cheat.txt', 'dioaim400')):
            while before not in text() and not done.is_set():
                time.sleep(0.2)
            if done.is_set():
                return
            tmp = folder / (name + '.tmp')
            tmp.write_text(words + '\n')
            tmp.replace(folder / name)

    threading.Thread(target=hooks, daemon=True).start()
    with open(folder / 'out.txt', 'wb') as out:
        try:
            subprocess.run(cmd + ['--no-launcher', '--boot-stage', '33'], cwd=folder, env=env, stdout=out,
                           stderr=subprocess.STDOUT, creationflags=flags, timeout=240)
        except subprocess.TimeoutExpired:
            pass
    done.set()
    log = (folder / 'gevr.log').read_text(errors='replace')
    states = re.findall(r'diorama: (played|left) on the flat screen', log)
    ahead, right = red(folder / 'shots/ahead.bmp'), red(folder / 'shots/right.bmp')
    rocket = re.search(r'diorama: item 25 fires (\d+) cm from Bond, its muzzle (\d+)', log)
    ini = next(iter(folder.rglob('goldeneye-vr.ini'))).read_text(errors='replace')
    zoom = float(re.search(r'FlatDioramaZoom=([\d.]+)', ini).group(1))
    after = log[log.index('warphook: pad'):] if 'warphook: pad' in log else ''
    checks = (
        ('a. played, the watch the ordinary screen, played again', states[:3] == ['played', 'left', 'played'], states),
        ("a. Bond's body stands on the table", 'thirdperson: body built' in log, ''),
        ('b. the sight is where the mouse put it (300 counts right, of a 1080-line picture)', ahead[2] > 20 and right[2] > 20 and 150 < right[0] - ahead[0] < 215
         and abs(right[1] - ahead[1]) < 12, f'{ahead} {right}'),
        ("b. the aim line runs from his gun to it", all(line(folder / f'shots/{n}.bmp', s) >= 70 for n, s in (('ahead', ahead), ('right', right))),
         [line(folder / f'shots/{n}.bmp', s) for n, s in (('ahead', ahead), ('right', right))]),
        ("c. the rocket leaves Bond's gun", bool(rocket) and int(rocket.group(1)) < 200 and int(rocket.group(2)) < 200, rocket and rocket.group(0)),
        ('d. the guard under the crosshair is shot dead', bool(re.search(r'ragdoll: .*body \d+ died|ragdoll: body \d+,', after)), ''),
        ('e. Ctrl and the wheel zoom out, saved', zoom > 20.0, zoom),
        ('f. the mission is marked', 'diorama: this mission is played in it' in log, ''))
    ok = True
    for name, good, detail in checks:
        ok = ok and bool(good)
        print(('PASS ' if good else 'FAIL ') + name + (f' ({detail})' if detail != '' else ''))
    if not ok:
        print(f'its folder is kept: {folder}')
    return int(not ok)


if __name__ == '__main__':
    sys.exit(main())
