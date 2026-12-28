"""Character IK arms (#423) online stay continuous through a scripted pose sweep.
# gevr_run_tests: hosts on the game's port

The owner, watching the Quest player's guard from the PC (2026-12-19): "IK arms
are like spinning/twirling around but seem to track well otherwise". The arm
solver took signed angles from atan2f, which in the game is GoldenEye's own
(0..2 pi): the elbows swung the long way round, the forearms flipped to their
twist limit. The native checks (test_avatar.py) linked libm and passed.

Copy A hosts a deathmatch with VR player arms: Character IK (RemoteVrArms=0) and
logs each solved arm a frame (GEVR_TEST_AVATAR_IK_LOG=1, gevr_avatar.c: the built
shoulder and elbow joints in the torso's axes, with the tracked hand they came
from). Copy B joins flat but sends a tracked VR pose whose hands loop through
the scripted sweep (GEVR_TEST_FAKE_AVATAR=1, GEVR_TEST_FAKE_AVATAR_SWEEP=1,
gevrPoseTestSweep): lowered to the sides, the hips and behind them, across the
body, the wrist rolled half a turn each way, above and behind the head, all
smooth. A stands in front of B (gevr_warp.txt "front 1"), and from A's log:

  a. A solves both of B's arms through a whole loop of the sweep, the hands
     reaching low, high, across and behind;
  b. in no tenth of a second does the elbow, or either bone's twist, move more
     than three times what the tracked hand did plus a degree a game frame (as
     avatar_math_native.c's sweep allows the solver alone each frame; here over a
     window, for the network's late packets): no spinning, no flips;
  c. both copies still running;
  d. a stop of B's own copy (0.45 s, once) is heard by A as a silence. Past 0.3 s of one the game lets
     go of the hands (gevrPoseSample) and takes them again when B is heard: not judged in b.

Twice: the cartridge's models, and with Bean's files (the skinned body). Shots of
A's view every half second go to shots/ (and to GEVR_TEST_SHOTS_OUT, when set) for
whoever looks at the arms. The windows stay hidden and nothing goes online
(GEVR_TEST_LOOPBACK=1). Needs a PC build, the ROM and Bean's files.
"""
import math
import os
import re
import shutil
import sys
import tempfile
import time
from pathlib import Path

from gevr_testcc import link_dir, unlink_dir
from test_catch_oddjob_sync import Copy, wait
from test_oddjob_hats_play import bean_files
from test_photo_sync import put
from test_split_playtest import find_build, find_rom

INI = ('[VR]\nFrameRate=60\nMpMode=0\nMpScenario=0\nMpBotMode=0\nMpBotCount=0\nMpStage=27\nMpLength=1\n'
       'MpLobby=1\nMpWarmup=0\nMpChr=0\nRemoteVrArms={}\n')
NUM = r'(-?[\d.]+(?:e-?\d+)?)'
IK = re.compile(r'avatar ik: player 1 side (\d) t (\d+) bones ' + ' '.join([NUM] * 2) + ' reach ' + ' '.join([NUM] * 3)
                + ' grip ' + ' '.join([NUM] * 4) + ' elbow ' + ' '.join([NUM] * 3) + ' upper ' + ' '.join([NUM] * 4)
                + ' forearm ' + ' '.join([NUM] * 4))
SILENT = re.compile(r'avatar ik: player 1 silent (\d+) us until (\d+)')
SWEEP_SECONDS = 19.1   # gevrPoseTestSweep's loop
SHOTS = 40             # every half second, a loop and a bit


def spawned(text):
    """the players the copy has spawned (bondview2.c's body load)"""
    return {int(p) for p in re.findall(r'look: player (\d+) \(look \d+\) wears body', text)}


def turned(a, b):
    """the angle between two unit quaternions (either sign)"""
    d = abs(sum(x * y for x, y in zip(a, b)))
    cross = math.sqrt(max(0.0, sum(x * x for x in a) * sum(y * y for y in b) - d * d))
    return 2 * math.atan2(cross, d)


def bent(a, b):
    """the angle between two directions"""
    d = sum(x * y for x, y in zip(a, b))
    cross = math.sqrt(max(0.0, sum(x * x for x in a) * sum(y * y for y in b) - d * d))
    return math.atan2(cross, d)


def frames(log):
    """each side's solved arms in order: (t s, bones, reach, grip, elbow, upper, forearm)"""
    out = {0: [], 1: []}
    for m in IK.finditer(log):
        v = [float(x) for x in m.groups()]
        side, t = int(v[0]), v[1] * 1e-6
        rows = out[side]
        if rows and t <= rows[-1][0]:
            continue   # a second build in the same frame: nothing new solved
        rows.append((t, v[2:4], v[4:7], v[7:11], v[11:14], v[14:18], v[18:22]))
    return out


WINDOW = 0.1   # seconds
STALL = 0.05   # a frame of this machine's own that took three or more
SETTLE = 0.3   # after one, the arm eases onto where the hand has got to
HELD = 0.3     # a player not heard from for so long is let go of (gevr_avatar_math.c POSE_STALL)
JUDGED = 19.1  # seconds of the sweep between stalls, for a result: its whole loop's worth


def silences(log):
    """the times (from, to, s) in which the player's hands were let go of: their copy had stood still"""
    return [(int(m[2]) * 1e-6 - int(m[1]) * 1e-6 + HELD, int(m[2]) * 1e-6) for m in SILENT.finditer(log)
            if int(m[1]) * 1e-6 > HELD]


class TooSlow(Exception):
    """this machine drew too little of the sweep to say anything of the arms"""


def jumps(rows, silent=()):
    """the moments where the arm moved more than the hand warrants: (excess, t, hand, arm, what)

    Over each tenth of a second, not each frame: the networked hand stands still
    for a frame when a packet comes late (the receive timeline, gevrPoseSample),
    while the solver's eased pole and roll go on closing on it. The hand's motion
    is its travel over the arm's length or the turn of its direction from the
    shoulder, whichever is more (a hand passing close by the shoulder turns the
    arm faster than it travels), plus the controller's turn.

    Not in the SETTLE after a stall of the machine: the hand has leapt in one frame and
    the solver closes on it over the next ones, the hand still (2026-12-24, a frame of
    0.24 s: 0.13 rad, less in each frame). Nor while the player is silent (silences) and in the SETTLE
    after: the hands are let go of and taken again (2026-12-28, the player's first frames in the level:
    0.32 rad in 0.1 s, the hand still). Also returned: the seconds judged."""
    steps = []
    for p, c in zip(rows, rows[1:]):
        dt = c[0] - p[0]
        if dt > STALL or any(a < c[0] and p[0] <= b for a, b in silent):
            steps.append(None)   # and past 250 ms the solver starts over (gevr_avatar.c)
            continue
        hand = max(math.dist(p[2], c[2]) / sum(c[1]), bent(p[2], c[2])) + turned(p[3], c[3])
        arm = {'elbow': math.dist(p[4], c[4]) / c[1][0], 'upper arm twist': turned(p[5], c[5]),
               'forearm twist': turned(p[6], c[6])}
        steps.append((c[0] - rows[0][0], dt, hand, arm))
    bad, closest, judged = [], (-1.0, 0, 0, 0, ''), 0.0
    start = 0
    stalled = -SETTLE
    for i, step in enumerate(steps):
        if step is None:
            start = i + 1
            stalled = rows[i + 1][0] - rows[0][0]
            continue
        if step[0] - stalled < SETTLE:
            start = i + 1
            continue
        while steps[start][0] < step[0] - WINDOW:
            start += 1
        window = steps[start:i + 1]
        if step[0] - window[0][0] + window[0][1] < WINDOW * 0.9:
            continue   # not a whole window since the last gap
        judged += step[1]
        hand = sum(w[2] for w in window)
        allowed = 3 * hand + 0.0175 * 60 * sum(w[1] for w in window)
        for what in window[0][3]:
            moved = sum(w[3][what] for w in window)
            row = (moved - allowed, step[0], hand, moved, what)
            if row[0] > 0:
                bad.append(row)
            if row[0] > closest[0]:
                closest = row
    return bad, closest, judged


def play(build, rom, root, bean, check, out):
    host, player = Copy(build, rom, root / 'host'), Copy(build, rom, root / 'player')
    (root / 'host' / 'goldeneye-vr.ini').write_text(INI.format(0))
    (root / 'player' / 'goldeneye-vr.ini').write_text(INI.format(0))
    host.env['GEVR_TEST_AVATAR_IK_LOG'] = '1'
    player.env['GEVR_TEST_FAKE_AVATAR'] = '1'
    player.env['GEVR_TEST_FAKE_AVATAR_SWEEP'] = '1'
    links = []
    if bean:
        for c in (host, player):
            link = c.folder / 'texture-packs' / 'ge007-bean' / 'files'
            link.parent.mkdir(parents=True, exist_ok=True)
            link_dir(bean, link)
            links.append(link)
    both = [host, player]
    try:
        host.start()
        wait(lambda: host.has('vr: session driven'), 90, [host])
        time.sleep(3)
        host.net('host deathmatch')
        check('the host hosts and opens the lobby', wait(lambda: host.has('net: Multiplayer server hosted on port')
                                                         and host.has('net: config applied: the pre-match lobby'), 90, [host]))
        player.start()
        wait(lambda: player.has('vr: session driven'), 90, both)
        time.sleep(3)
        player.net('join 127.0.0.1')
        joined = wait(lambda: player.has('Connected! Assigned local slot'), 60, both)
        check('the player joins', joined)
        if joined:
            time.sleep(8)   # the player loads the lobby
            player.net('play')
            time.sleep(2)
            host.net('start')
            check('both copies spawn both players', wait(lambda: spawned(host.log()) >= {0, 1}
                                                         and spawned(player.log()) >= {0, 1}, 120, both))
            time.sleep(3)
            put(host, 'gevr_warp.txt', 'front 1 120')
            check('the host stands in front of the player', wait(lambda: host.has('warphook: front of slot 1 at'), 20, both))
            check('a. the host solves the player\'s arms', wait(lambda: IK.search(host.log()) is not None, 30, both))
            put(host, 'gevr_script.txt', '\n'.join(f'{n * 500} shot ik{n:02d}' for n in range(SHOTS)))
            put(player, 'gevr_script.txt', '17000 stall 450')   # in the sweep's second loop: the first shows each reach
            time.sleep(SHOTS * 0.5 + 3)
        check('c. both copies still running', host.alive() and player.alive())
    finally:
        for c in both:
            c.stop()
        for link in links:
            unlink_dir(link)   # the junction only, never the player's files behind it
    if out:
        shots = host.folder / 'shots'
        if shots.is_dir():
            shutil.copytree(shots, out, dirs_exist_ok=True)

    arms, silent = frames(host.log()), silences(host.log())
    results = [jumps(arms[side], silent) for side in (0, 1)]
    if any(arms[side] and (len(arms[side]) < 600 or results[side][2] < JUDGED) for side in (0, 1)):
        raise TooSlow(', '.join(f'{len(arms[side])} frames, {results[side][2]:.1f} s between stalls' for side in (0, 1)))
    check('d. a stop of the player\'s copy is heard as a silence', any(b - a + HELD > 0.42 for a, b in silent),
          ', '.join(f'{b - a + HELD:.2f} s' for a, b in silent))
    for side, name in ((0, 'left'), (1, 'right')):
        rows = arms[side]
        span = rows[-1][0] - rows[0][0] if rows else 0
        ys = [r[2][1] / sum(r[1]) for r in rows]
        xs = [(r[2][0] if side else -r[2][0]) / sum(r[1]) for r in rows]
        zs = [r[2][2] / sum(r[1]) for r in rows]
        check(f'a. the {name} arm solved through a whole loop of the sweep', span >= SWEEP_SECONDS and len(rows) >= 600,
              f'{len(rows)} frames over {span:.1f} s')
        # low at the side, high overhead, across the body, behind the hip (reach over the arm's length)
        check(f'a. the {name} hand reached low, high, across and behind', bool(rows) and min(ys) < -0.6
              and max(ys) > 0.6 and min(xs) < -0.4 and max(zs) > 0.15,
              f'up {min(ys, default=0):.2f}..{max(ys, default=0):.2f}, out {min(xs, default=0):.2f}, back {max(zs, default=0):.2f}')
        bad, closest, _ = results[side]
        worst = max(bad, default=None)
        check(f'b. the {name} elbow and twists move no more than the hand warrants', not bad,
              f'{len(bad)} windows, worst {worst[3]:.3f} rad of {worst[4]} in 0.1 s at {worst[1]:.2f} s for the hand\'s {worst[2]:.3f}'
              if worst else f'closest {closest[0]:+.4f} ({closest[4]} at {closest[1]:.2f} s)')


def main():
    build, rom, bean = find_build(), find_rom(), bean_files()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    if not bean:
        print("FAIL: needs Bean's files (GEVR_BEAN_FILES, or the main checkout's build/xbla-files)")
        return 1
    root = Path(tempfile.mkdtemp(prefix='gevr-remote-ik-sweep-'))
    shots_out = os.environ.get('GEVR_TEST_SHOTS_OUT')
    failed = []
    for name, files in (('cartridge', None), ('bean', bean)):
        def check(label, ok, detail='', name=name):
            print(('PASS ' if ok else 'FAIL ') + f'{name}: ' + label + (f' ({detail})' if detail else ''), flush=True)
            if not ok:
                failed.append(f'{name}: {label}')
        for turn in range(1, 4):   # other tests can take the machine: played again, three times at most
            try:
                play(build, rom, root / f'{name}{turn}', files, check, Path(shots_out) / name if shots_out else None)
                break
            except TooSlow as slow:
                print(f'{name}: too slow to judge ({slow}), run {turn} of 3', flush=True)
        else:
            check('the sweep drawn fast enough to judge', False)
    print('PASS' if not failed else f'FAIL: {len(failed)} check(s) (logs in {root})')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
