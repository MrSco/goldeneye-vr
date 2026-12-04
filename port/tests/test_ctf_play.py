"""Capture the flag (Practice scenario 13), played on the hidden PC build.

Two copies, side by side (Practice hosts on a port of its own), on Bunker II:

a. seven Hard bots, until they have taken a flag and something followed
   (up to 270 s: on Bunker II they make one or two takes in two minutes,
   fewer on a busy PC's frame rate): the bases are the two start pads farthest apart;
   every player starts, and respawns, on a pad of its own side; the bots
   take flags, always the other side's; every event the host logs follows
   the one before it, and every capture scores for the side that made it.
b. one bot, the host warped about (the gevr_warp.txt hook): standing at
   the blue base takes the blue flag, and home at the red base captures it
   (score 1-0); both flags stand drawn in their own colour (a shot of each
   base, the tinted pixels counted); then the bot takes the red flag and is
   seen carrying it (warp "slot 1": behind the bot).

Needs a PC build and the ROM, found as test_split_playtest.py finds them.
Nothing goes online (127.0.0.1, GEVR_TEST_LOOPBACK).
"""
import re
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

from test_boot_straight import logs, prepare
from test_online_folder import FIRST, TO_MULTIPLAYER, script
from test_split_playtest import find_build, find_rom

# where each base's flag is in plain view on Bunker II (stage 27): "at x y z degrees"
RED_VIEW = 'at 0 434 -2583 0'        # in at the red base's outside door
BLUE_VIEW = 'at -3404 69 4939 180'   # through the bars of the blue base's cell
EVENT_RX = r'net: ctf: event (\d+): slot (-?\d+) (took|dropped|returned|CAPTURED|went home:) the (red|blue) flag \(score (\d+)-(\d+)\)'
SIDE = {'red': 0, 'blue': 1}


def play_script(quit_ms):
    return script(TO_MULTIPLAYER + [f'18500 mouse 290 {FIRST["practice"]}', f'18800 mouse 291 {FIRST["practice"] + 1}',
                                    '19500 pad a 100', '22500 pad start 100', f'{quit_ms} quit'])


def ini(bots, difficulty):
    return (f'[VR]\nFrameRate=60\nMpScenario=13\nMpBotCount={bots}\nMpBotDifficulty={difficulty}\n'
            'MpStage=27\nMpLength=1\n')


def own_log(folder):
    f = Path(folder) / 'gevr.log'
    return f.read_text(errors='replace') if f.exists() else ''


def run_bots(build, rom, folder):
    """plays until a bot has taken a flag and another event followed it (the
    checks need both), or the script quits at 300 s; the match is 5 minutes"""
    cmd, env, flags = prepare(build, rom, folder, play_script(300000), {'goldeneye-vr.ini': ini(7, 3)})
    with open(Path(folder) / 'out.txt', 'wb') as out:
        p = subprocess.Popen(cmd, cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags)
        end = time.time() + 320
        try:
            while p.poll() is None and time.time() < end:
                events = re.findall(EVENT_RX, own_log(folder))
                if any(e[2] == 'took' for e in events) and len(events) >= 2:
                    break
                time.sleep(1.0)
        finally:
            code = p.poll()
            if code is None:
                p.kill()
                code = 'stopped'
            p.wait()
    return code, logs(folder)


def tinted(shot, side):
    """the pixels strongly in a side's colour, under the top line and the radar"""
    from PIL import Image
    im = Image.open(shot).convert('RGB')
    w, h = im.size
    n = 0
    for (r, g, b) in im.crop((0, 60, w, h)).getdata():
        if side == 0 and r > 180 and r - g > 60 and r - b > 60:
            n += 1
        elif side == 1 and b > 180 and b - r > 50 and b - g > 30:
            n += 1
    return n


def run_warp(build, rom, folder, notes):
    """the scripted run: returns the shots' tinted counts"""
    folder = Path(folder)
    cmd, env, flags = prepare(build, rom, folder, play_script(240000), {'goldeneye-vr.ini': ini(1, 2)})
    counts = {}
    with open(folder / 'out.txt', 'wb') as out:
        p = subprocess.Popen(cmd, cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags)
        try:
            def wait(rx, secs, since=0):
                end = time.time() + secs
                while time.time() < end and p.poll() is None:
                    m = re.search(rx, own_log(folder)[since:])
                    if m:
                        return m
                    time.sleep(0.2)
                return None

            def warp(spot, secs=3.0):
                since = len(own_log(folder))
                (folder / 'gevr_warp.txt').write_text(spot + '\n')
                return wait(r'warphook: (pad -?\d+ ->|pad -?\d+ has no|no slot)', secs, since)

            def shot(name):
                since = len(own_log(folder))
                (folder / 'gevr_script.txt').write_text(f'0 shot {name}\n')
                wait(rf'wrote shots/{name}\.bmp', 10, since)
                return folder / 'shots' / f'{name}.bmp'

            bases = wait(r'net: ctf: bases at (\S+) (\S+) (\S+) and (\S+) (\S+) (\S+)', 120)
            if not bases:
                notes.append('no bases')
                return counts
            red, blue = [float(v) for v in bases.groups()[:3]], [float(v) for v in bases.groups()[3:]]
            (folder / 'gevr_cheat.txt').write_text('invincible\n')
            time.sleep(12.0)   # the bot leaves its base
            for _ in range(5):   # the blue base: the bot may be standing on it yet
                since = len(own_log(folder))
                warp(f'at {blue[0]:.0f} {blue[1]:.0f} {blue[2]:.0f} 0')
                if wait(r'slot 0 took the blue flag', 2.0, since):
                    break
                time.sleep(2.0)
            warp(f'at {red[0]:.0f} {red[1]:.0f} {red[2]:.0f} 180')
            wait(r'slot 0 CAPTURED the blue flag', 3.0)
            for side, view in ((0, RED_VIEW), (1, BLUE_VIEW)):
                warp(view)
                counts[side] = []
                for k in range(2):   # the flag turns: one of two shots a second apart sees its cloth
                    time.sleep(0.6)
                    counts[side].append(tinted(shot(f'base{side}_{k}'), side))
            # far off, then wait for the bot to take the red flag; stand behind it
            warp(f'at {blue[0]:.0f} {blue[1]:.0f} {blue[2] + 400:.0f} 0')
            if wait(r'slot 1 took the red flag', 150):
                for k in range(8):
                    warp('slot 1 300')
                    shot(f'carried{k}')
                    if 'the red flag is drawn (carried)' in own_log(folder):
                        break
        finally:
            p.kill()
            p.wait()
    return counts


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    root = Path(tempfile.mkdtemp(prefix='gevr-ctf-'))
    results, notes = {}, []

    def play_bots():
        results['bots'] = run_bots(build, rom, root / 'bots')

    def play_warp():
        results['warp'] = run_warp(build, rom, root / 'warp', notes)

    threads = [threading.Thread(target=play_bots), threading.Thread(target=play_warp)]
    for t in threads:
        t.start()
    for t in threads:
        t.join()

    failed = []

    def check(label, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + label + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(label)

    for name in ('bots', 'warp'):
        own = own_log(root / name)
        check(f'{name}: Capture the flag applied', re.search(r'config applied: stage 27 scenario 13 ', own))

    # a. the bots
    own = own_log(root / 'bots')
    m = re.search(r'ctf: bases at start pads (\d+) and (\d+) of (\d+), (\d+) m apart', own)
    check('bots: the bases are two start pads far apart', m and m.group(1) != m.group(2) and int(m.group(4)) >= 20,
          m.group(0) if m else 'no bases')
    pads = {t: [int(v) for v in re.search(rf'ctf: the {name} side\'s pads:([\d ]*)', own).group(1).split()]
            for t, name in ((0, 'red'), (1, 'blue')) if re.search(rf'ctf: the {name} side\'s pads:', own)}
    check('bots: each side its own pads, from its base', len(pads) == 2 and m and pads[0][:1] == [int(m.group(1))]
          and pads[1][:1] == [int(m.group(2))] and not set(pads[0]) & set(pads[1]), str(pads))
    starts = {int(s): (int(t), int(p)) for s, t, p in re.findall(r'ctf: slot (\d) \(side (\d)\) starts at pad (\d+)', own)}
    side_of = {s: t for s, (t, _) in starts.items()}
    check('bots: eight players, four a side', len(starts) == 8 and sorted(side_of.values()) == [0] * 4 + [1] * 4, str(starts))
    check('bots: everyone starts on their own side', pads and all(p in pads.get(t, []) for t, p in starts.values()), str(starts))
    respawns = [(int(s), int(t), int(p)) for s, t, p in re.findall(r'ctf: slot (\d) \(side (\d)\) respawns at pad (\d+)', own)]
    check('bots: and respawns on it', respawns and pads and all(p in pads.get(t, []) and side_of.get(s) == t
                                                               for s, t, p in respawns), f'{len(respawns)} respawns')
    events = [(int(n), int(s), what, SIDE[flag], int(r), int(b)) for n, s, what, flag, r, b in re.findall(EVENT_RX, own)]
    check('bots: each event follows the last', events and [e[0] for e in events] == list(range(1, len(events) + 1)),
          str([e[:4] for e in events]))
    took = [e for e in events if e[2] == 'took']
    check("bots: the bots take flags, the other side's", took and all(side_of.get(e[1]) == 1 - e[3] for e in took),
          str([(e[1], e[3]) for e in took]))
    score, scored = [0, 0], True
    for e in events:
        if e[2] == 'CAPTURED':
            score[1 - e[3]] += 1
            scored = scored and side_of.get(e[1]) == 1 - e[3]
        scored = scored and [e[4], e[5]] == score
    check('bots: a capture scores for its side alone', scored, f'{len(events)} events, score {score}')

    # b. the warps
    own = own_log(root / 'warp')
    counts = results.get('warp', {})
    check('warp: standing at the blue base takes its flag', re.search(r'event \d+: slot 0 took the blue flag', own), '; '.join(notes))
    check('warp: home at the red base captures it, 1-0', re.search(r'event \d+: slot 0 CAPTURED the blue flag \(score 1-0\)', own))
    check('warp: the red flag stands drawn in red', max(counts.get(0, [0])) > 800, str(counts.get(0)))
    check('warp: the blue flag stands drawn in blue', max(counts.get(1, [0])) > 800, str(counts.get(1)))
    check('warp: the bot takes the red flag', re.search(r'event \d+: slot 1 took the red flag', own))
    check('warp: and is seen carrying it', 'ctf: the red flag is drawn (carried)' in own)
    print('PASS' if not failed else f'FAIL: {len(failed)} check(s) (logs in {root})')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
