"""The Apple Watch in GoldenEye's own split screen (owner 2026-12-07: test
the modes the watch has not been played in). Multiplayer > Local
Multiplayer is GoldenEye's offline versus, two to four players on one
screen, no session. The watch is player 1's: its arcs, weapons, score and
radar (gevr_companion_game.c gevrCompanionGather). Offline there was no
radar on the watch, though each view draws its own (radar.c's view needed a
session): gevrPlayerRadar(slot, 0) is player 1's now.

The hidden, muted PC game: Local Multiplayer, the second virtual pad joins,
START to the Multiplayer Options (the saved match: Temple, 10 minutes),
START, both players past PRESS START, the test playing the iPhone and the
watch on loopback (companion_rig.py):

1. The watch hears multiplayer: the map's name, no difficulty, no
   objectives or briefing.
2. The radar: flagged, player 1 at the centre and player 2 on it, inside
   its edge.
3. The match clock: flagged as time left, counting down at the game's rate.
4. The watch is player 1's: player 2's START (its own pause) neither pauses
   the watch nor shows a page; the Action Button pauses player 1 and the
   next press plays on.
5. The weapons: the inventory, the hand's item in it, a gun's model (the
   hand's, or the KF7) captured mid-match.

Needs a PC build and the ROM, found as test_split_playtest.py finds them.
"""
import os
import tempfile
import time
from pathlib import Path

from companion_rig import CMD_MODEL, CMD_WATCH, MODE_MP, PAGE_DOWN, PAUSED, RADAR, CLOCK_LEFT, Rig
from test_boot_straight import logs
from test_online_folder import FIRST, FIRST_X, TO_MULTIPLAYER, script
from test_split_playtest import find_build, find_rom

# Local Multiplayer (the first page's third row): the join page; pad 2 joins; START: the
# Multiplayer Options; START: the match; each player's A past its PRESS START
PLAY = (['0 axis2 leftx 0 1'] + TO_MULTIPLAYER
        + [f'18500 mouse {FIRST_X} {FIRST["local"]}', f'18800 mouse {FIRST_X + 1} {FIRST["local"] + 1}', '19500 pad a 100',
           '22000 pad2 a 100', '24500 pad start 100', '28000 pad start 100',
           '32000 pad a 100', '33000 pad2 a 100', '300000 quit'])
INI = '[VR]\nFrameRate=60\nWatchCompanion=1\n'
# each player's PRESS START is checked: on, though the runner turns it off (tools/gevr_run_tests.py)
os.environ['GEVR_TEST_NO_PRESS_START'] = '0'

build, rom = find_build(), find_rom()
if build is None or rom is None:
    print('FAIL: no PC build or no ROM')
    raise SystemExit(1)
rig = Rig(build, rom, Path(tempfile.mkdtemp(prefix='gevr-companion-split-')), script(PLAY), INI)
try:
    # ---- 1. the match, as the watch hears it
    live = rig.steady(lambda s: s['mode'] == MODE_MP and not s['flags'] & PAUSED, 3, 90)
    if live is None:
        rig.fail(f'no steady multiplayer states from the split screen ({rig.modes()})')
    if 'host' in logs(rig.folder).lower() and 'practice:' in logs(rig.folder):
        rig.fail('the split screen started a session (a Practice), not GoldenEye\'s own versus')
    print(f'1. mode {live["mode"]}, "{live["name"]}", difficulty {live["difficulty"]:#x}')
    if not live['name'] or live['difficulty'] != 0xFF or live['objectives']:
        rig.fail(f'name "{live["name"]}", difficulty {live["difficulty"]}, {live["objectives"]} objectives')

    # ---- 2. the radar: player 1 at the centre, player 2 on it
    seen = rig.wait_for(lambda s: s['mode'] == MODE_MP and s['flags'] & RADAR and s['blipCount'] == 2, 10)
    if seen is None:
        last = rig.since(0, MODE_MP)[-1]
        rig.fail(f'no radar on the watch in the split screen: flags {last["flags"]:#x}, {last["blipCount"]} blips')
    me, other = seen['blips'][0], seen['blips'][1]
    if me[:2] != (0, 0) or other[0] ** 2 + other[1] ** 2 > 128 ** 2 or other[5] == 0:
        rig.fail(f'the blips: player 1 {me}, player 2 {other}')
    print(f'2. radar: player 1 {me[:2]}, player 2 {other[:2]}')

    # ---- 3. the clock
    a = rig.wait_for(lambda s: s['mode'] == MODE_MP, 5)
    time.sleep(3)
    b = rig.wait_for(lambda s: s['mode'] == MODE_MP, 5)
    if a is None or b is None or not a['flags'] & CLOCK_LEFT:
        rig.fail(f'the clock: {a and hex(a["flags"])}')
    rate = (a['clock'] - b['clock']) / (b['t'] - a['t'])
    if not 40 < rate < 80:
        rig.fail(f'the clock left falls {rate:.1f} sixtieths a second ({a["clock"]} -> {b["clock"]})')
    print(f'3. clock: {a["clock"] / 60:.0f} s left, falling {rate:.1f}/s')

    # ---- 4. player 1's watch: player 2's pause is not the watch's; the Action Button is player 1's
    # (both past PRESS START, so player 2's START is its pause: gevr_pressstart.c, slots from 0)
    for slot in (0, 1):
        if not rig.log_has(f'pressstart: player {slot} pressed start', 5):
            rig.fail(f'player {slot + 1} never got past PRESS START')
    t2 = time.monotonic()
    rig.hook('gevr_script.txt', '0 pad2 start 100')
    time.sleep(4)
    during = rig.since(t2 + 1.5, MODE_MP)
    rig.hook('gevr_script.txt', '0 pad2 start 100')
    time.sleep(3)
    if not during or any(s['flags'] & PAUSED or s['page'] != PAGE_DOWN for s in during):
        rig.fail(f"player 2's pause reached the watch ({rig.modes(t2)})")
    t = rig.send(CMD_WATCH)
    up = rig.wait_for(lambda s: s['flags'] & PAUSED, 6, t)
    if up is None:
        rig.fail(f'the Action Button did not pause player 1 ({rig.modes(t)})')
    time.sleep(2.5)
    t = rig.send(CMD_WATCH)
    if rig.wait_for(lambda s: s['mode'] == MODE_MP and not s['flags'] & PAUSED, 8, t) is None:
        rig.fail('the next press did not play on')
    print(f"4. player 2's pause: {len(during)} states, none paused; the Action Button paused player 1, the next played on")

    # ---- 5. the weapons
    time.sleep(1)
    last = rig.since(0, MODE_MP)[-1]
    with rig.lock:
        inv = list(rig.inventory or [])
    if not inv or last['hand'] not in inv:
        rig.fail(f'the inventory {inv}, the hand {last["hand"]}')
    gun = last['hand'] if last['hand'] > 1 else 8
    rig.send(CMD_MODEL, 0, gun)
    data = rig.model(gun, 8)
    if data is None or data[0] != 1 or data[1] != gun:
        rig.fail(f'the model of item {gun} did not come back from the split screen')
    print(f'5. inventory {inv}, hand {last["hand"]}, the model of item {gun}: {len(data)} bytes')
finally:
    rig.close()
print(f'logs in {rig.folder}')
print('PASS')
