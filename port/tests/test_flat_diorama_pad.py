"""The flat Diorama worked with a gamepad, and the view switched in play without the menu (owner,
2026-12-23: "what about diorama controls when using gamepad? and a way to switch views without having
to open the menu... the same grip and stick click combos should work right?"): Dam, solo, on a hidden,
muted PC copy with a virtual pad.

  h. the saved zoom and tilt are the ones it starts at (they came up 1:12 and 25 degrees);
  a. a tap of the right stick's click switches nothing; held a second it goes into the Diorama, and
     says how the pad works the table, in the pad's own names;
  b. LT and the right stick up and down raise and lower the view; the zoom stays;
  c. LB and LT (a headset's two grips) and the right stick zoom; the tilt stays;
  d. RT fires while LT is held: the trigger is never taken by the table;
  e. LB, LT and A step the roofs, LB, LT and B put the table back as it first was;
  f. the right stick's click held again is the first-person view; V goes to the Diorama and back;
  i. V with the watch up switches nothing (its Controls page lights the key);
  g. the click held with LT is not the view's (Bean's models, as on a headset).

Needs a PC build (GEVR_PC_BUILD or tools/build_pc.py's) and the ROM (GEVR_GE_ROM);
gevr_run_tests.py gives them. About a minute.
"""
import re
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_boot_straight import prepare  # noqa: E402
from test_split_playtest import find_build, find_rom  # noqa: E402

SCREEN = '[Video]\nDefaultWidth=1280\nDefaultHeight=720\nDefaultFullscreen=0\n'
INI = '[VR]\nFrameRate=60\nXblaVisualsMode=0\nFlatDiorama=0\nFlatDioramaZoom=20.0\nFlatDioramaTilt=58.0\n'
SCRIPT = '''11999 wait intro-mode: 0 -> 3
12000 pad start 120
12200 wait intro-mode: 0 -> 4
14000 pad rightstick 200
16000 pad rightstick 1300
17000 wait diorama: played on the flat screen
18500 shot hint
19000 axis lefttrigger 1.0 1600
19300 axis righty -1.0 400
21000 axis lefttrigger 1.0 1600
21300 axis righty 1.0 800
23000 axis lefttrigger 1.0 1600
23000 pad leftshoulder 1600
23300 axis righty -1.0 700
25000 axis lefttrigger 1.0 1200
25400 axis righttrigger 1.0 200
27000 axis lefttrigger 1.0 2600
27000 pad leftshoulder 2600
27500 pad a 120
28300 pad b 120
30500 axis lefttrigger 1.0 1800
30600 pad rightstick 1300
33000 pad rightstick 1300
35500 key V 120
37500 key V 120
39500 key Tab 120
41500 key V 120
43000 key Tab 120
44500 quit
'''


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('SKIP: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 0
    folder = Path(tempfile.mkdtemp(prefix='gevr-flat-dio-pad-'))
    cmd, env, flags = prepare(build, rom, folder, SCRIPT, {'goldeneye.ini': SCREEN, 'goldeneye-vr.ini': INI})
    env['SDL_AUDIODRIVER'] = 'dummy'
    with open(folder / 'out.txt', 'wb') as out:
        try:
            subprocess.run(cmd + ['--no-launcher', '--boot-stage', '33'], cwd=folder, env=env, stdout=out,
                           stderr=subprocess.STDOUT, creationflags=flags, timeout=240)
        except subprocess.TimeoutExpired:
            pass
    log = (folder / 'gevr.log').read_text(errors='replace')
    views = re.findall(r'view -> View: ([\w ]+?)\s*$', log, re.M)
    table = [(float(z), float(t)) for z, t in re.findall(r'diorama: the table at 1:([\d.]+), seen (\d+) degrees down', log)]
    told = re.findall(r'view: told "(.*)"', log)
    up, down, zoomed = (table + [(0, 0)] * 3)[:3]
    checks = (
        ('a. a tap switches nothing, the hold goes in; f. out again, V in and out',
         views == ['Diorama', 'First person', 'Diorama', 'First person'], views),
        ('a. the pad is told its own buttons', any('LT + right stick' in t and 'LB + LT' in t and 'R3' in t for t in told), told),
        ('b. LT and the stick up, then down: the view lower, then higher, the zoom as it was',
         up[1] < 50 and down[1] > up[1] + 15 and up[0] == down[0] == 20.0, table),
        ('h. it starts at the saved zoom and tilt', table[:1] and table[0][0] == 20.0 and 35 < table[0][1] < 50, table[:1]),
        ('c. LB, LT and the stick up: nearer, the tilt as it was', 0 < zoomed[0] < 16 and zoomed[1] == down[1], table),
        ('d. RT fires with LT held', re.search(r'trigger: hand 0 fires item', log) is not None, ''),
        ('e. LB, LT and A step the roofs, and B resets the table', 'Diorama roofs: Off' in told and 'Diorama reset' in told
         and table[-1:] == [(12.0, 58.0)], f'{told} {table[-1:]}'),
        ('g. the click held with LT, i. V with the watch up: neither switches the view', len(views) == 4 and 'watch: open' in log, views))
    ok = True
    for name, good, detail in checks:
        ok = ok and bool(good)
        print(('PASS ' if good else 'FAIL ') + name + (f' ({detail})' if detail != '' else ''))
    if not ok:
        print(f'its folder is kept: {folder}')
    return int(not ok)


if __name__ == '__main__':
    sys.exit(main())
