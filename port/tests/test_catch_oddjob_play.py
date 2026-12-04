"""Catch Oddjob (Practice scenario 12), played on the hidden PC build.

Two copies, side by side (Practice hosts on a port of its own):

a. seven Hard bots on Bunker II, 100 s: rounds follow one another, each
   with the next player as Oddjob (slot order); each Oddjob's body becomes
   Oddjob's character (front.c's row 10) and goes back after, his hands empty
   once his head start is over (a bot Oddjob kept choosing a gun); the bots run
   him down: every kill in a round is of that round's Oddjob, by a hunter, and
   each catch ends the round with its catcher (net_rules.h, gevr_catch.c).
b. one Meat bot, the host standing still, 140 s: in round 2 the bot is Oddjob
   and nobody chases him, so he escapes when the minute is up, a point of his
   (or the host escapes round 1 first, the bot not finding him).

Needs a PC build and the ROM, found as test_split_playtest.py finds them.
Nothing goes online (127.0.0.1, GEVR_TEST_LOOPBACK).
"""
import re
import subprocess
import sys
import tempfile
import threading
from pathlib import Path

from test_boot_straight import logs, prepare
from test_online_folder import FIRST, TO_MULTIPLAYER, script
from test_split_playtest import find_build, find_rom

ODDJOB_ROW = 10   # front.c mp_chr_setup's Oddjob


def play_script(quit_ms):
    return script(TO_MULTIPLAYER + [f'18500 mouse 290 {FIRST["practice"]}', f'18800 mouse 291 {FIRST["practice"] + 1}',
                                    '19500 pad a 100', '22500 pad start 100', f'{quit_ms} quit'])


CASES = {
    'hunt': {'bots': 7, 'difficulty': 3, 'quit': 100000, 'timeout': 150},
    'escape': {'bots': 1, 'difficulty': 0, 'quit': 140000, 'timeout': 200},
}


def run(build, rom, folder, case):
    ini = (f'[VR]\nFrameRate=60\nMpScenario=12\nMpBotCount={case["bots"]}\nMpBotDifficulty={case["difficulty"]}\n'
           'MpStage=27\nMpLength=1\n')
    cmd, env, flags = prepare(build, rom, folder, play_script(case['quit']), {'goldeneye-vr.ini': ini})
    with open(Path(folder) / 'out.txt', 'wb') as out:
        try:
            code = subprocess.run(cmd, cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags,
                                  timeout=case['timeout']).returncode
        except subprocess.TimeoutExpired:
            code = 'timeout'
    return code, logs(folder)


def rounds_of(own):
    """each round: (number, Oddjob, last slot, last result, catcher, escapes), in order"""
    return [tuple(int(v) for v in m) for m in re.findall(
        r'catch: round (\d+), slot (-?\d+) is Oddjob \(last: slot (-?\d+), result (\d), catcher (-?\d+), escapes (\d+)\)', own)]


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    root = Path(tempfile.mkdtemp(prefix='gevr-catch-oddjob-'))
    results = {}

    def play(name):
        results[name] = run(build, rom, root / name, CASES[name])

    threads = [threading.Thread(target=play, args=(name,)) for name in CASES]
    for t in threads:
        t.start()
    for t in threads:
        t.join()

    failed = []

    def check(label, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + label + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(label)

    for name in CASES:
        code, log = results[name]
        gevr = root / name / 'gevr.log'
        own = gevr.read_text(errors='replace') if gevr.exists() else ''
        check(f'{name}: Practice starts', 'practice: start' in log, f'exit {code}')
        check(f'{name}: Catch Oddjob applied', re.search(r'config applied: stage 27 scenario 12 ', own))

    # a. the hunt
    own = (root / 'hunt' / 'gevr.log').read_text(errors='replace')
    rounds = rounds_of(own)
    check('hunt: four rounds or more', len(rounds) >= 4, f'{len(rounds)} rounds')
    check('hunt: round 1 is slot 0, numbered on', rounds[:1] and rounds[0][:2] == (1, 0)
          and all(r[0] == i + 1 for i, r in enumerate(rounds)), str([r[:2] for r in rounds]))
    check('hunt: the next player is the next Oddjob',
          all(b[1] == (a[1] + 1) % 8 and b[2] == a[1] for a, b in zip(rounds, rounds[1:])), str([r[1] for r in rounds]))
    bodies = re.findall(r'mp body: slot (\d) is now character (\d+)', own)
    dressed = {int(s) for s, c in bodies if int(c) == ODDJOB_ROW}
    back = {int(s) for s, c in bodies if int(c) != ODDJOB_ROW}
    oddjobs = {r[1] for r in rounds}
    check("hunt: each Oddjob wears Oddjob's body", oddjobs <= dressed, f'Oddjobs {sorted(oddjobs)}, dressed {sorted(dressed)}')
    # (not the last round's nor the one before: a caught Oddjob changes back as he respawns, maybe after the run)
    check('hunt: and his own again after', {r[1] for r in rounds[:-2]} <= back, f'back {sorted(back)}')
    # every kill, in its round's order: the victim is that round's Oddjob, the killer a hunter
    events = [(m.start(), 'round', int(m.group(1))) for m in re.finditer(r'catch: round \d+, slot (-?\d+) is Oddjob', own)]
    events += [(m.start(), 'kill', (int(m.group(1)), int(m.group(2))))
               for m in re.finditer(r'net: kill: player (\d+) killed player (\d+)', own)]
    oddjob, wrong, kills = None, [], 0
    for _, kind, value in sorted(events):
        if kind == 'round':
            oddjob = value
        else:
            kills += 1
            if value[1] != oddjob or value[0] == oddjob:
                wrong.append(value)
    check('hunt: the hunters kill only Oddjob', kills >= 3 and not wrong, f'{kills} kills, wrong {wrong}')
    held = re.findall(r'catch: Oddjob \(slot (\d)\) holds items (\d+) and (\d+)', own)
    check('hunt: Oddjob holds nothing (bots and the host alike)',
          len(held) >= 3 and all(r == '0' and l == '0' for _, r, l in held), str(held))
    caught = [r for r in rounds[1:] if r[3] == 1]
    check('hunt: a catch ends the round with its catcher',
          len(caught) >= 3 and all(r[4] >= 0 and r[4] != r[2] for r in caught), f'{len(caught)} catches')

    # b. the escape
    own = (root / 'escape' / 'gevr.log').read_text(errors='replace')
    rounds = rounds_of(own)
    check('escape: the bot is round 2\'s Oddjob', len(rounds) >= 2 and rounds[1][:2] == (2, 1), str([r[:2] for r in rounds]))
    # the bot's, or the standing host's in round 1 if the Meat bot never finds him (a loaded machine)
    escaped = [r for r in rounds if r[3] == 2]
    check('escape: an Oddjob escapes, a point', escaped and escaped[0][5] >= 1 and
          f'catch: Oddjob (slot {escaped[0][2]}) escaped' in own, str(rounds))
    print('PASS' if not failed else f'FAIL: {len(failed)} check(s) (logs in {root})')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
