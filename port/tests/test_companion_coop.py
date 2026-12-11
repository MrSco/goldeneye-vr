"""The Apple Watch in co-op (owner 2026-12-07: test the modes the watch has
not been played in). Co-op is a mission played online: the game sends mode
co-op with the mission's pages (objectives, briefing, its clock), the local
player's arcs and weapons, and the watch's presses run at the local player's
HUD (gevr_companion_game.c). A couch co-op of two is the same online co-op
party on loopback (net_core.c netCouchCoopStart, an ephemeral port), with
two players on one screen: the watch is player 1's.

The hidden, muted PC game: Multiplayer > Co-op on this screen, both pads
joined, Dam (tools/gevr_split_playtest.py's route; it lands on 00 Agent), the test playing
the iPhone and the watch on loopback (companion_rig.py):

1. The watch hears co-op: mode co-op, the mission and difficulty the party
   plays (as the game logs them), the mission's objectives
   (their texts sent), a briefing, the mission clock running, no radar.
2. The watch is player 1's: player 2's own watch (its START) neither raises
   the watch's pages nor pauses it.
3. The Action Button raises player 1's watch (a page, paused), a page turn
   from the watch turns it, the next press lowers it.
4. The hand's gun's model, asked for, comes back.
5. The watch's abort (the host's) ends the mission for the party: the game
   goes back to its menus.

Needs a PC build and the ROM, found as test_split_playtest.py finds them.
"""
import re
import tempfile
import time
from pathlib import Path

from companion_rig import (CMD_ABORT, CMD_MODEL, CMD_PAGE, CMD_WATCH, MODE_COOP, MODE_IDLE, PAGE_DOWN, PAUSED,
                           RADAR, Rig)
from test_boot_straight import logs
from test_split_playtest import find_build, find_rom

# tools/gevr_split_playtest.py TO_DAM: five STARTs past the intros, Multiplayer, Co-op
# (this screen), START, pad 2 joins, START, Dam, Agent, the objectives, the briefing
TO_DAM = """0 axis leftx 0 1
0 axis2 leftx 0 1
6000 pad start 100
8000 pad start 100
10000 pad start 100
12000 pad start 100
14000 pad start 100
16000 pad dpdown 60
17000 pad a 100
20000 pad a 100
22000 pad start 100
25000 pad2 a 100
27000 pad start 100
30000 pad a 100
33000 pad a 100
36000 pad a 100
39000 pad start 100
51000 pad start 100
"""
PLAY = TO_DAM + '300000 quit\n'
INI = '[VR]\nFrameRate=60\nWatchCompanion=1\n'
DIFFICULTIES = ['Agent', 'Secret Agent', '00 Agent', '007']   # the state's 0..3

build, rom = find_build(), find_rom()
if build is None or rom is None:
    print('FAIL: no PC build or no ROM')
    raise SystemExit(1)
rig = Rig(build, rom, Path(tempfile.mkdtemp(prefix='gevr-companion-coop-')), PLAY, INI, args=['--no-launcher'])
started = time.monotonic()
try:
    # ---- 1. co-op, as the watch hears it
    live = rig.steady(lambda s: s['mode'] == MODE_COOP and not s['flags'] & PAUSED, 3, 90)
    if live is None:
        rig.fail(f'no steady co-op states (mode, flags seen: {rig.modes()})')
    print(f'1. mode {live["mode"]}, "{live["name"]}", difficulty {live["difficulty"]}, '
          f'{live["objectives"]} objectives, clock {live["clock"] / 60:.1f} s')
    # the difficulty the party plays (net_core.c: "co-op config applied: ... difficulty 00 Agent")
    played = re.search(r'co-op config applied: mission (\w+) \(level \d+\) difficulty (.+)', logs(rig.folder))
    if played is None:
        rig.fail('the co-op mission config was not logged')
    want = DIFFICULTIES.index(played.group(2).strip())
    if live['name'] != played.group(1) or live['difficulty'] != want:
        rig.fail(f'co-op on "{live["name"]}", difficulty {live["difficulty"]} '
                 f'(the game plays {played.group(1)}, {played.group(2).strip()}: {want})')
    if not live['objectives'] or live['flags'] & RADAR or live['blipCount']:
        rig.fail(f'{live["objectives"]} objectives, flags {live["flags"]:#x}, {live["blipCount"]} blips')
    time.sleep(2)
    with rig.lock:
        texts, briefings = list(rig.objectives), rig.briefings
    if len(texts) != live['objectives'] or not all(texts):
        rig.fail(f'the objectives sent: {texts} (the state says {live["objectives"]})')
    if not briefings:
        rig.fail('no briefing sent in co-op')
    later = rig.wait_for(lambda s: s['mode'] == MODE_COOP, 3)
    if later is None or later['clock'] <= live['clock']:
        rig.fail(f'the mission clock does not run ({live["clock"]} -> {later and later["clock"]})')
    print(f'   objectives {texts}')

    # ---- 2. the watch is player 1's: player 2's own watch up (its START), then down
    before = len(logs(rig.folder).splitlines())
    t2 = time.monotonic()
    rig.hook('gevr_script.txt', '0 pad2 start 100')
    time.sleep(5)
    during = rig.since(t2 + 1.5, MODE_COOP)
    p2_lines = [l for l in logs(rig.folder).splitlines()[before:] if 'watch' in l.lower()]
    rig.hook('gevr_script.txt', '0 pad2 start 100')
    time.sleep(3)
    if not any('watch state' in l for l in p2_lines):
        rig.fail(f"player 2's START did not raise player 2's watch (the game logged {p2_lines[-3:]})")
    if not during:
        rig.fail(f"no co-op states while player 2's watch was up ({rig.modes(t2)})")
    if any(s['page'] != PAGE_DOWN or s['flags'] & PAUSED for s in during):
        s = next(s for s in during if s['page'] != PAGE_DOWN or s['flags'] & PAUSED)
        rig.fail(f"player 2's watch reached the Apple Watch: page {s['page']:#x}, flags {s['flags']:#x}")
    print(f"2. player 2's watch up: {len(during)} states, all player 1's (page down, not paused); "
          f"the game: {p2_lines[-3:]}")

    # ---- 3. the Action Button: player 1's watch up, a page turned, down
    t = rig.send(CMD_WATCH)
    up = rig.wait_for(lambda s: s['page'] != PAGE_DOWN and s['flags'] & PAUSED, 6, t)
    if up is None:
        rig.fail(f'the Action Button did not raise player 1\'s watch ({rig.modes(t)})')
    time.sleep(2.5)
    t = rig.send(CMD_PAGE, 2)
    turned = rig.wait_for(lambda s: s['page'] == 2, 6, t)
    if turned is None:
        rig.fail(f'the watch\'s page turn did not turn the game\'s watch (pages {sorted({s["page"] for s in rig.since(t)})})')
    time.sleep(1)
    t = rig.send(CMD_WATCH)
    down = rig.wait_for(lambda s: s['page'] == PAGE_DOWN and not s['flags'] & PAUSED, 8, t)
    if down is None:
        rig.fail('the next press did not lower player 1\'s watch')
    print(f'3. press: watch up on page {up["page"]}, turned to {turned["page"]}, down')

    # ---- 4. the hand's gun
    hand = down['hand']
    if hand > 1:
        time.sleep(1)
        rig.send(CMD_MODEL, 0, hand)
        data = rig.model(hand, 8)
        if data is None or data[0] != 1 or data[1] != hand:
            rig.fail(f'the model of item {hand} did not come back in co-op')
        print(f'4. the model of item {hand}: {len(data)} bytes')
    else:
        rig.fail(f'player 1 holds item {hand} in Dam (want the PP7)')

    # ---- 5. the host's abort ends the mission for the party
    time.sleep(1)
    t = rig.send(CMD_ABORT)
    menus = rig.wait_for(lambda s: s['mode'] == MODE_IDLE, 20, t)
    if menus is None:
        rig.fail(f'the watch\'s abort did not end the co-op mission ({rig.modes(t)})')
    if 'the Apple Watch aborted the mission' not in logs(rig.folder):
        rig.fail('the abort was not logged')
    print(f'5. aborted: the menus {menus["t"] - t:.1f} s later')
finally:
    rig.close()
print(f'logs in {rig.folder}')
print('PASS')
