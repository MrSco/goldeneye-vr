"""Guards follow Bond from room to room in "Your House" (docs/house-mixed-reality.md), on the hidden PC build.

Owner 2026-12-07, solo Horde in his house: "enemies only come from the room I started. They don't
come to other rooms. If I go into another room, they kind of just stand still and wait until I come
back into the room again." His upstairs rooms join only through a hallway the scan never read, so
their pads are separate walks: Horde kept only the start's walk's ways in, and a guard on another
walk had no way to Bond (GoldenEye's chase says "no go!" and stands).

Two houses, each a Horde round (Facility, wave 1) with Bond invincible and still in the living room
until four of the wave are in with him, then warped into the kitchen (gevr_warp.txt "at"):
- the fixture, whose two rooms join by a door: the guards walk in through it, none goes off stage;
- the fixture with that door gone and a door out of the kitchen instead, so the rooms join only
  outside the scan: every way in stays a spawn pad, and each guard comes into the kitchen by its
  door within 45 s. The house stands in the level (step 10 part 3, 2026-12-09), so he walks out
  and round through the level's paths, a way of pads joining them round the house where it cut
  them; one that goes round off stage instead (gevr_horde.c hordeHouseOffstage) comes in by the
  kitchen or the level, never the living room.
Needs a PC build and the ROM, found as test_split_playtest.py finds them.
"""
# gevr_run_tests: hosts on the game's port
import re
import shutil
import subprocess
import sys
import tempfile
import time
from datetime import datetime
from pathlib import Path

from test_boot_straight import logs, prepare
from test_house_horde import RESUME
from test_split_playtest import find_build, find_rom

ROOT = Path(__file__).resolve().parents[2]
FIXTURE = ROOT / 'port/tests/house_fixture.txt'
# house metres: in the fixture's kitchen (house room 1), by its window, 3 m from its doors
KITCHEN = (5.7, 0.0, 3.3)
WATCH = 50                  # the game's seconds after Bond lands in the kitchen (the wave all in ends it sooner)
# the walk is timed in the game's seconds: the horde's room lines carry its play clock (gevr_horde.c
# s_play_ticks), and GEVR_TEST_STEADY_CLOCK makes every frame one tick (frametiming.c), so a busy
# computer (a suite beside it) plays the same game more slowly instead of walking the guards round
# in fewer, longer steps; it failed by chance that way (2026-12-11)
CLOCK = re.compile(r"horde: (?:house clock|player 0 in room -?\d+ at|guard \d+ reaches Bond's room -?\d+ at) ([\d.]+) s$", re.M)
GUARD_IN = re.compile(r"horde: guard (\d+) reaches Bond's room (-?\d+) at ([\d.]+) s$")
PLAYER_IN = re.compile(r"horde: player 0 in room (-?\d+) at ([\d.]+) s$")


def game_since_kitchen(text):
    """the game's seconds since Bond's last room change (the warp into the kitchen), by its latest clock line"""
    rooms = re.findall(r"horde: player 0 in room -?\d+ at ([\d.]+) s$", text, re.M)
    times = CLOCK.findall(text)
    return float(times[-1]) - float(rooms[-1]) if len(rooms) >= 2 and times else 0.0


def all_in(text):
    """every guard that reached Bond in the room he started in has reached him in the room he is in now"""
    rooms = [int(r) for r in re.findall(r"horde: player 0 in room (-?\d+) at", text)]
    if len(rooms) < 2:
        return False
    met = {}
    for g, r in re.findall(r"horde: guard (\d+) reaches Bond's room (-?\d+) at", text):
        met.setdefault(int(r), set()).add(int(g))
    return bool(met.get(rooms[0])) and met.get(rooms[0], set()) <= met.get(rooms[-1], set())


def split_house(folder):
    """the fixture with the door between the living room and the kitchen gone, and a door out of
    the kitchen to the outside instead: the rooms join only through space the scan never read"""
    lines = FIXTURE.read_text().splitlines()
    inner = [l for l in lines if l.startswith(('opening 0 door 5.000', 'opening 1 door 5.120'))]
    assert len(inner) == 2, inner
    out = []
    for line in lines:
        if line in inner:
            continue
        out.append(line)
        if line.startswith('opening 0 door 1.000 0.000'):   # the front door: the kitchen's beside it
            out.append('opening 1 door 6.200 0.000 7.100 0.000 0.000 2.000')
    path = Path(folder) / 'split_house.txt'
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text('\n'.join(out) + '\n')
    return path


def stamped(folder):
    """gevr.log's lines with their times"""
    p = Path(folder) / 'gevr.log'
    text = p.read_text(errors='replace') if p.exists() else ''
    lines = []
    for line in text.splitlines():
        m = re.match(r'(\d{4}-\d\d-\d\d \d\d:\d\d:\d\d) (.*)', line)
        if m:
            lines.append((datetime.strptime(m.group(1), '%Y-%m-%d %H:%M:%S'), m.group(2)))
    return lines


def play(build, rom, folder, house):
    cmd, env, flags = prepare(build, rom, folder, '0 axis leftx 0 1\n300000 quit\n', {'gevr_net.txt': 'host horde\n'})
    (Path(folder) / 'goldeneye-vr.ini').write_text(
        '[VR]\nFrameRate=60\nHordeStage=34\nHordeHouse=1\nHouseWarned=1\nHordeStartWave=1\n')
    cmd += ['--house', str(house)]
    env['GEVR_TEST_STEADY_CLOCK'] = '1'
    for name in ('gevr.log', 'gevr.prev.log', 'vr_debug.txt'):
        (Path(folder) / name).unlink(missing_ok=True)
    hook = Path(folder) / 'gevr_net.txt'
    with open(Path(folder) / 'out.txt', 'wb') as out:
        game = subprocess.Popen(cmd, cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags)
        start, step, waved, warped, failed = time.time(), 0, 0.0, 0.0, 0
        try:
            while game.poll() is None and time.time() - start < 420:   # wall: a busy computer's slower game
                text = logs(folder)
                if step == 0 and text.count('nethook: host failed') > failed:
                    failed = text.count('nethook: host failed')   # another test's host: again once it is free
                    time.sleep(5)
                    hook.write_bytes(b'host horde\n')
                elif step == 0 and re.search(r'horde: \d+ reachable station pads', text):
                    time.sleep(2)
                    hook.write_bytes(b'wave\n')
                    step = 1
                elif step == 1 and 'nethook: start wave' in text:
                    (Path(folder) / 'gevr_script.txt').write_bytes(RESUME.encode())
                    step, waved = 2, time.time()
                elif step == 2 and time.time() - waved > 4:
                    (Path(folder) / 'gevr_cheat.txt').write_bytes(b'invincible\n')
                    step = 3
                # four of the wave in with him (or a while: they walk in from the level), Bond
                # into the kitchen
                elif step == 3 and (len(set(re.findall(r"horde: guard (\d+) reaches Bond's room", text))) >= 4
                                    or time.time() - waved > 60):
                    o = re.search(r'house: \d+ tiles on \d+ floors added to the stan at (-?\d+) (-?\d+) (-?\d+) cm', text)
                    at = [int(o.group(k + 1)) + 100 * KITCHEN[k] for k in range(3)]
                    (Path(folder) / 'gevr_warp.txt').write_bytes(f'at {at[0]:.0f} {at[1]:.0f} {at[2]:.0f} 90\n'.encode())
                    step, warped = 4, time.time()
                elif step == 4 and time.time() - warped > 2:
                    (Path(folder) / 'gevr_cheat.txt').write_bytes(b'where\n')
                    step = 5
                elif step == 5 and (all_in(text) or game_since_kitchen(text) > WATCH):
                    break
                time.sleep(0.5)
        finally:
            game.kill()
            game.wait()
    return logs(folder), stamped(folder)


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('SKIP: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 0
    temp = Path(tempfile.mkdtemp(prefix='gevr-house-rooms-'))
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    def round_in(label, house):
        log, lines = play(build, rom, temp / label, house)
        placed = re.search(r'house: \d+ tiles on \d+ floors added to the stan at .*rooms (\d+)\.\.(\d+)', log)
        check(f'{label}: the house goes into Facility', placed is not None)
        living, kitchen = (int(placed.group(1)), int(placed.group(1)) + 1) if placed else (-1, -2)
        warp = next((i for i, (_, l) in enumerate(lines) if l.startswith('warphook: pad')), None)
        where = re.findall(r'cheathook: where: at .* \(room (-?\d+)\)', log)
        check(f'{label}: Bond is warped into the kitchen', warp is not None and where[-1:] == [str(kitchen)],
              f'{where[-1:]} for room {kitchen}')
        before = lines[:warp] if warp is not None else lines
        after = lines[warp:] if warp is not None else []
        # the guards in before the warp: each reached Bond in the living room
        waiting = {int(m.group(1)) for _, l in before for m in [GUARD_IN.match(l)] if m and int(m.group(2)) == living}
        check(f'{label}: the wave comes in to Bond in the living room', len(waiting) >= 3, f'{sorted(waiting)}')
        # in the game's seconds from Bond's arrival in the kitchen
        arrived = next((float(m.group(2)) for _, l in after for m in [PLAYER_IN.match(l)] if m and int(m.group(1)) == kitchen), None)
        reached = {}
        for _, l in after:
            m = GUARD_IN.match(l)
            if m and arrived is not None and int(m.group(2)) == kitchen and int(m.group(1)) in waiting \
                    and int(m.group(1)) not in reached:
                reached[int(m.group(1))] = round(float(m.group(3)) - arrived, 1)
        round_off = [l for _, l in after if 'goes round off stage' in l]
        return log, waiting, reached, round_off, kitchen

    # rooms joined by a door: the guards walk through it after him
    log, waiting, reached, round_off, kitchen = round_in('door', FIXTURE)
    # three in four in 20 s (one may stay at the door, shooting through it). The chase list waits up
    # to 10 s at a time once it loses sight of Bond nearer than 15 m, all of a house: before
    # gevr_horde.c sent a guard standing unseen after him again, two in four came in 30 s.
    soon = [g for g, s in reached.items() if s <= 20]
    check('door: the guards follow Bond into the kitchen, soon', len(soon) >= max(2, (3 * len(waiting) + 3) // 4),
          f'{len(soon)} of {len(waiting)} in 20 s: {reached}')
    check('door: they walk there (none goes round off stage)', not round_off, round_off[0] if round_off else '')

    # rooms joined only outside the scan (the owner's upstairs, joined by an unscanned hallway)
    log, waiting, reached, round_off, kitchen = round_in('split', split_house(temp))
    inside = re.search(r'horde: in the house, \d+ floor pads, (\d+) spawn pads \((\d+) inside them\)', log)
    kept = re.search(r'horde: \d+ reachable station pads, (\d+) spawn pads \((\d+) inside them\)', log)
    check("split: every way in stays a spawn pad, the kitchen's too", inside is not None and kept is not None
          and inside.groups() == kept.groups(), f'{inside.group(0) if inside else ""} / {kept.group(0) if kept else ""}')
    check('split: every guard of the wave comes into the kitchen to Bond', bool(waiting) and set(reached) == waiting,
          f'{sorted(reached)} of {sorted(waiting)}')
    # a guard left in the living room walks out of its door and round through the level to the
    # kitchen's: 35 s the longest seen (2026-12-09); the bug was never
    check('split: soon (in 45 s each)', bool(reached) and max(reached.values()) <= 45, str(reached))
    ways = [re.search(r'in at pad (\d+) \(room (-?\d+)\), [\d.]+ m off, to Bond in room (-?\d+)', l) for l in round_off]
    living = kitchen - 1
    check('split: any that goes round off stage comes in by the kitchen or the level, not the living room', all(
        w and int(w.group(2)) != living and w.group(3) == str(kitchen) for w in ways), round_off[0] if round_off else 'none went')
    walked = [g for g in reached if not any(f'guard {g} goes round off stage' in l for l in round_off)]
    check('split: some walk round through the level to the kitchen door', len(walked) > 0, f'{walked} of {sorted(reached)}')
    if failed:
        print(f'run folder kept: {temp}')
    else:
        shutil.rmtree(temp, ignore_errors=True)
    print('FAIL' if failed else 'PASS: guards follow Bond from room to room in the house')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
