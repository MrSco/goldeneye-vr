"""Search and destroy (Practice scenario 14), played on the hidden PC build.

Two copies, side by side (Practice hosts on a port of its own), on Bunker II:

a. seven Hard bots, 170 s, the host (red, idle) put on site B each round: the sites are two start pads, apart; every player
   starts on a pad of its own side; the rounds follow one another (each
   begins after the last ended, numbered in turn) and each round's result
   scores for its winner alone; at each round's start every player is back
   (a respawn each, on its own side), and nobody respawns twice in a round
   (the dead wait for the next); a round is won.
b. one bot, the host (red, the attackers) warped about (the gevr_warp.txt
   hook): on site A holding the use button (the pad's B, gevr_script.txt)
   plants the bomb at A; the bomb is drawn there; the round ends, defused by
   the bot or gone off, and the next begins with the host back on its side.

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

ROUND_RX = r'net: snd: event (\d+): round (\d+) begins \(score (\d+)-(\d+)\)'
END_RX = r'net: snd: event (\d+): round (\d+) to (red|blue): ([a-z ]+), slot (-?\d+) \(score (\d+)-(\d+)\)'
PLANT_RX = r'net: snd: event (\d+): slot (\d+) planted at ([AB])'
SITES_RX = r'net: snd: sites at (\S+) (\S+) (\S+) and (\S+) (\S+) (\S+)'


def play_script(quit_ms):
    return script(TO_MULTIPLAYER + [f'18500 mouse 290 {FIRST["practice"]}', f'18800 mouse 291 {FIRST["practice"] + 1}',
                                    '19500 pad a 100', '22500 pad start 100', f'{quit_ms} quit'])


def ini(bots, difficulty):
    return (f'[VR]\nFrameRate=60\nMpScenario=14\nMpBotCount={bots}\nMpBotDifficulty={difficulty}\n'
            'MpStage=27\nMpLength=1\n')


def own_log(folder):
    f = Path(folder) / 'gevr.log'
    return f.read_text(errors='replace') if f.exists() else ''


def run_bots(build, rom, folder):
    """the bots play; the host (red, idle) is warped onto site B each round, where the defenders end it"""
    folder = Path(folder)
    cmd, env, flags = prepare(build, rom, folder, play_script(170000), {'goldeneye-vr.ini': ini(7, 3)})
    with open(folder / 'out.txt', 'wb') as out:
        p = subprocess.Popen(cmd, cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags)
        try:
            end, seen = time.time() + 220, 0
            while time.time() < end and p.poll() is None:
                text = own_log(folder)
                sites = re.search(SITES_RX, text)
                rounds = [int(n) for n in re.findall(r'net: snd: event \d+: round (\d+) begins', text)]
                if sites and rounds and rounds[-1] != seen:
                    seen = rounds[-1]
                    time.sleep(4.0)   # past the round's first seconds
                    b = [float(v) for v in sites.groups()[3:]]
                    (folder / 'gevr_warp.txt').write_text(f'at {b[0]:.0f} {b[1]:.0f} {b[2]:.0f} 0\n')
                time.sleep(0.5)
            code = p.wait(timeout=max(1, end - time.time()))
        except subprocess.TimeoutExpired:
            code = 'timeout'
        finally:
            if p.poll() is None:
                p.kill()
                p.wait()
    return code, logs(folder)


def run_warp(build, rom, folder, notes):
    folder = Path(folder)
    cmd, env, flags = prepare(build, rom, folder, play_script(200000), {'goldeneye-vr.ini': ini(1, 1)})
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

            sites = wait(SITES_RX, 120)
            if not sites or not wait(r'net: snd: event \d+: round 1 begins', 30):
                notes.append('no sites or no round')
                return
            a = [float(v) for v in sites.groups()[:3]]
            (folder / 'gevr_cheat.txt').write_text('invincible\n')
            time.sleep(4.0)   # past the round's first seconds
            for _ in range(4):   # on A, the use button held past the plant's three seconds
                since = len(own_log(folder))
                warp(f'at {a[0]:.0f} {a[1]:.0f} {a[2]:.0f} 0')
                (folder / 'gevr_script.txt').write_text('0 pad b 4000\n')
                if wait(r'slot 0 planted at A', 6.0, since):
                    break
            # stand back, facing the bomb: it is drawn
            warp(f'at {a[0]:.0f} {a[1]:.0f} {a[2] - 300:.0f} 0')
            wait(r'snd: the bomb is drawn', 5.0)
            if not wait(r'net: snd: event \d+: round 1 to ', 60):
                notes.append('round 1 never ended')
            wait(r'snd: slot 0 \(side 0\) round 2 respawn', 15)
        finally:
            p.kill()
            p.wait()


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    root = Path(tempfile.mkdtemp(prefix='gevr-snd-'))
    results, notes = {}, []

    def play_bots():
        results['bots'] = run_bots(build, rom, root / 'bots')

    def play_warp():
        run_warp(build, rom, root / 'warp', notes)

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
        check(f'{name}: Search and destroy applied', re.search(r'config applied: stage 27 scenario 14 ', own_log(root / name)))

    # a. the bots
    own = own_log(root / 'bots')
    m = re.search(r'snd: sites A and B at start pads (\d+) and (\d+) of (\d+), (\d+) m apart', own)
    check('bots: the sites are two start pads apart', m and m.group(1) != m.group(2) and int(m.group(4)) >= 10,
          m.group(0) if m else 'no sites')
    pads = {t: [int(v) for v in re.search(rf'snd: the {name} side\'s pads:([\d ]*)', own).group(1).split()]
            for t, name in ((0, 'red'), (1, 'blue')) if re.search(rf'snd: the {name} side\'s pads:', own)}
    starts = {int(s): (int(t), int(p)) for s, t, p in re.findall(r'snd: slot (\d) \(side (\d)\) starts at pad (\d+)', own)}
    side_of = {s: t for s, (t, _) in starts.items()}
    check('bots: eight players, four a side', len(starts) == 8 and sorted(side_of.values()) == [0] * 4 + [1] * 4, str(starts))
    check('bots: everyone starts on their own side', pads and all(p in pads.get(t, []) for t, p in starts.values()), str(starts))
    # the log in order: rounds begun and ended, respawns between
    rounds, ends, score, scored, order = [], [], [0, 0], True, True
    respawned = {}   # round -> slots respawned
    twice = []
    current = 0
    for line in own.splitlines():
        r = re.search(ROUND_RX, line)
        e = re.search(END_RX, line)
        s = re.search(r'snd: slot (\d) \(side (\d)\) (?:round \d+ respawn|respawns at pad (\d+))', line)
        if r:
            n = int(r.group(2))
            order = order and n == current + 1 and (not rounds or (ends and ends[-1] == current))
            current = n
            rounds.append(n)
            scored = scored and [int(r.group(3)), int(r.group(4))] == score
        elif e:
            ends.append(int(e.group(2)))
            score[0 if e.group(3) == 'red' else 1] += 1
            scored = scored and [int(e.group(6)), int(e.group(7))] == score
        elif s and 'respawns at pad' in line:
            slot = int(s.group(1))
            got = respawned.setdefault(current, [])
            if slot in got:
                twice.append((current, slot))
            got.append(slot)
            order = order and (not pads or int(s.group(3)) in pads.get(int(s.group(2)), []))
    check('bots: the rounds follow one another', len(rounds) >= 2 and order, f'rounds {rounds}, ends {ends}')
    check("bots: each round's result scores for its winner alone", ends and scored, f'score {score}')
    full = [n for n in rounds[1:] if sorted(respawned.get(n, [])) == list(range(8))]
    check('bots: every player is back at a round\'s start, on its side', full and order,
          str({k: sorted(v) for k, v in respawned.items()}))
    check('bots: the dead wait for the next round (no second respawn in one)', not twice, str(twice))

    # b. the warps
    own = own_log(root / 'warp')
    check('warp: holding use on site A plants the bomb there', re.search(r'event \d+: slot 0 planted at A', own),
          '; '.join(notes))
    check('warp: the bomb is drawn', 'snd: the bomb is drawn' in own)
    end = re.search(r'round 1 to (red|blue): (bomb defused|the bomb went off|defenders eliminated)', own)
    check('warp: the planted round ends by the bomb', end, end.group(0) if end else '')
    if end and end.group(2) == 'the bomb went off':
        check('warp: it goes off where it lay', 'snd: the bomb went off at' in own)
    check('warp: the next round begins with the host back', re.search(r'snd: slot 0 \(side 0\) round 2 respawn', own))
    print('PASS' if not failed else f'FAIL: {len(failed)} check(s) (logs in {root})')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
