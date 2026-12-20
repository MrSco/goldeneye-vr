"""Horde in "Your House" (docs/house-mixed-reality.md, step 3), played on the hidden PC build.

The host's Horde with the house on (HordeHouse=1 in the ini, the fixture house given by --house)
loads its theme level, Facility, with the house in it: Bond starts on a house pad and every guard
comes in at a house entrance, at most 8 alive. Breaches (step 5) stay shut until their wave: wave 5
blows two open, and guards come in by them, never by a shut one. The kitchen window is a way in
too: its glass breaks (GoldenEye's shatter) the first time a guard climbs in. The wall buys and the
box's spots (step 6) go on the clear walls of the rooms Bond can walk to; one carried to the
kitchen's far wall in the setup break (the GEVR_HOUSE_MOVE hook, as a hand would) is there again
in the next run. Wave 5 is a swarm round, whose usual cap for
one player is 12, so the run starts there. The same Horde with the house off plays Facility
as it is. START WAVE comes from the gevr_net.txt hook; the one-player pause window that the
setup break opens is closed with its Resume button. Needs a PC build and the ROM, found as
test_split_playtest.py finds them.
"""
# gevr_run_tests: hosts on the game's port
import re
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from test_boot_straight import logs, prepare
from test_split_playtest import find_build, find_rom

ROOT = Path(__file__).resolve().parents[2]
# the pause window's Resume, in its canvas units (1707 x 960 in the 640 x 360 window)
RESUME = '1000 point 130 885\n1500 point 133 891\n2000 click 80\n'


def horde(build, rom, folder, house, wave=5, env_extra=None, crate=False):
    cmd, env, flags = prepare(build, rom, folder, '0 axis leftx 0 1\n300000 quit\n', {'gevr_net.txt': 'host horde\n'},
                              env_extra)
    (Path(folder) / 'goldeneye-vr.ini').write_text(
        f'[VR]\nFrameRate=60\nHordeStage=34\nHordeHouse={house}\nHouseWarned=1\nHordeStartWave={wave}\n')
    cmd += ['--house', str(ROOT / 'port/tests/house_fixture.txt')]
    # a run again in the same folder: the last run's logs would read as this one's (its station
    # pads line sends 'wave' over the host hook before the game reads it)
    for name in ('gevr.log', 'gevr.prev.log', 'vr_debug.txt'):
        (Path(folder) / name).unlink(missing_ok=True)
    hook = Path(folder) / 'gevr_net.txt'
    with open(Path(folder) / 'out.txt', 'wb') as out:
        game = subprocess.Popen(cmd, cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags)
        start, step, waved, failed, dropped = time.time(), 0, 0.0, 0, not crate
        warped, held = 0.0, False
        try:
            while game.poll() is None and time.time() - start < 240:
                text = logs(folder)
                # another test's host on this PC holds the port: host again once it is free
                if step == 0 and text.count('nethook: host failed') > failed:
                    failed = text.count('nethook: host failed')
                    time.sleep(5)
                    hook.write_bytes(b'host horde\n')
                elif step == 0 and re.search(r'horde: \d+ reachable station pads', text):
                    time.sleep(2)
                    hook.write_bytes(b'wave\n')
                    step = 1
                elif step == 1 and 'nethook: start wave' in text:
                    (Path(folder) / 'gevr_script.txt').write_bytes(RESUME.encode())
                    step, waved = 2, time.time()
                # a crate 60 cm ahead of Bond, as a death drops one (gevr_cheat.txt crate<D>)
                elif step == 2 and not dropped and re.search(r'horde: wave \d+ guard at pad', text[text.rfind('nethook: start wave'):]):
                    (Path(folder) / 'gevr_cheat.txt').write_bytes(b'invincible\ncrate60\n')
                    dropped = True
                # then Bond, standing, on the Klobb's pad (gevr_warp.txt), and B held 2.2 s: the buy
                elif step == 2 and crate and dropped and not warped and 'cheathook: crate' in text:
                    klobb = re.search(r'horde: station 1, KLOBB: pad (\d+)', text)
                    if klobb:
                        (Path(folder) / 'gevr_warp.txt').write_bytes(f'{klobb.group(1)}\n'.encode())
                    warped = time.time()
                elif step == 2 and warped and not held and time.time() - warped > 2:
                    (Path(folder) / 'gevr_script.txt').write_bytes(b'500 pad b 2200\n')
                    held = True
                # the swarm wave's 21 guards come in a few seconds once the countdown ends
                elif step == 2 and (time.time() - waved > 30 or 'horde: no spawn pad' in text):
                    break
                time.sleep(0.5)
        finally:
            game.kill()
            game.wait()
    return logs(folder)


def crate_taken(check, log, where):
    """The test's crate (gevrHordeTestCrate) at Bond's feet is his: the reach asked, the host gives
    it. The host's line test once counted objects (the house's furniture, a level's crates, the
    stations' own markers) and refused unseen (headset 2026-12-07, owner: picking up ammo drops
    "kinda janky")."""
    dropped = re.search(r"horde: crate (\d+) dropped at .*the test's, 60 away", log)
    check(f'{where}: the test crate drops', dropped is not None,
          re.search(r'cheathook: crate.*', log).group(0) if 'cheathook: crate' in log else 'no hook line')
    if dropped:
        crate = dropped.group(1)
        refused = re.findall(rf'horde: crate {crate} for slot 0 refused: (.*)', log)
        taken = re.search(rf'horde: crate {crate} taken by slot 0.*', log)
        check(f'{where}: Bond takes it', taken is not None, taken.group(0) if taken else '; '.join(refused) or 'not taken')
        check(f'{where}: and it is not refused first', not refused, '; '.join(refused))


def buy_held(check, log, where):
    """Bond standing on the Klobb's pad, B held: the prompt, the hold, its end, and the host's yes
    (or the station's own answer), never a refusal. The house's pads lie on its floor, ~167 below a
    standing player's eyes, past the 150 the body was allowed (headset 2026-12-07)."""
    at = re.search(r'horde: slot 0 at KLOBB, .*', log)
    warp = re.search(r'warphook: pad .*', log)
    check(f'{where}: standing at the Klobb, its prompt', at is not None,
          at.group(0) if at else warp.group(0) if warp else 'no warp')
    check(f'{where}: B holds on it', 'horde: hold on KLOBB by B' in log)
    done = 'horde: hold done on KLOBB by B' in log
    check(f'{where}: the hold ends in a buy', done)
    refused = re.search(r'horde: KLOBB for slot 0 refused: .*', log)
    check(f'{where}: the host does not refuse it', done and refused is None, refused.group(0) if refused else '')


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('SKIP: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 0
    temp = Path(tempfile.mkdtemp(prefix='gevr-house-horde-'))
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    log = horde(build, rom, temp / 'house', 1, crate=True)
    check('the round chooses the house', 'house: chosen:' in log)
    crate_taken(check, log, 'in the house')
    buy_held(check, log, 'in the house')
    placed = re.search(r'house: \d+ tiles on \d+ floors added to the stan at .*rooms (\d+)\.\.(\d+)', log)
    pads = re.search(r'house: (\d+) pads \(from (\d+)\)', log)
    check('the house goes into Facility, the theme', placed is not None and pads is not None)
    inside = re.search(r'horde: in the house, (\d+) floor pads, (\d+) spawn pads \(\d+ inside them\), Bond starts on pad (-?\d+)', log)
    check('Horde takes the house pads', inside is not None and int(inside.group(1)) > 0 and int(inside.group(2)) > 0,
          inside.group(0) if inside else 'no line')
    if inside and pads:
        first, count = int(pads.group(2)), int(pads.group(1))
        check('Bond starts on a house pad', first <= int(inside.group(3)) < first + count, inside.group(0))
    check('the wave starts', re.search(r'nethook: start wave \(can start 1', log) is not None)
    spawns = re.findall(r'horde: wave (\d+) guard at pad (\d+) \(room (-?\d+)\), (\d+) alive', log)
    check('guards come', len(spawns) >= 8, f'{len(spawns)} spawned')
    check('it is the swarm wave (5)', bool(spawns) and all(w == '5' for (w, *_) in spawns))
    if placed and pads:
        rooms = range(int(placed.group(1)), int(placed.group(2)) + 1)
        first, count = int(pads.group(2)), int(pads.group(1))
        # the house stands in the level (step 10 part 3): a guard comes in on a house pad in a house
        # room, or out of the level round it on a level pad in a level room
        stray = [s for s in spawns if (int(s[2]) in rooms) != (first <= int(s[1]) < first + count)]
        check('every guard comes in on a house pad in a house room, or a level pad round it', bool(spawns) and not stray,
              f'{stray[0]}' if stray else '')
        level = [s for s in spawns if int(s[1]) < first]
        check('some come out of the level round it', len(level) > 0, f'{len(level)} of {len(spawns)}')
    most = max((int(s[3]) for s in spawns), default=0)
    check('8 alive at most (a swarm round allows 12 elsewhere)', most == 8, f'most {most}')
    check('a spawn pad is always found', 'horde: no spawn pad' not in log)
    # spread over the ways in, the least used first (owner 2026-12-06: "they all also seemed to
    # spawn from the same place in front of me")
    used = {}
    for s in spawns:
        used[s[1]] = used.get(s[1], 0) + 1
    check('the guards come in by two ways or more', len(used) >= 2, str(used))
    # each comes in by the least used way that passes: a more used one only when every less used
    # one was ruled out (near or in sight of Bond, shut, taken). How many go by one way hangs on
    # where Bond walks during the burst (2026-12-08: 8 of 16 by the kitchen window, then 10 when
    # a door's slice drew a little longer), so the test is the rule, not a share.
    ways = set(used)
    # the level's pads round the house share one count (gevr_horde.c hordeSpawnFrom): each
    # goes as the wave's level spawns over two for each door linked to the level's floor
    linked = re.search(r'doors out join it, (\d+) linked', log)
    joined = int(linked.group(1)) if linked else 0
    check('the house log says how many doors are linked', linked is not None)
    first = int(pads.group(2)) if pads else 0
    def uses(w):
        if joined > 0 and int(w) < first:
            return sum(c for v, c in count.items() if int(v) < first) // (2 * joined)
        return count.get(w, 0)
    count = {}
    jumped = []
    wave = None
    # the game's log alone: logs() reads vr_debug.txt too, where each line comes again
    own = temp / 'house' / 'gevr.log'
    own = own.read_text(errors='ignore') if own.exists() else log
    for line in re.findall(r'horde: wave \d+ guard at pad \d+ \(room -?\d+\), \d+ alive.*|'
                           r'horde: no way in passes: the last resort, pad \d+.*', own):
        this = re.match(r'horde: wave (\d+)', line)
        if this and this.group(1) != wave:
            wave, count = this.group(1), {}   # a new wave starts the counts over (hordePadUses)
        last = re.match(r'horde: no way in passes: the last resort, pad (\d+)', line)
        if last:
            if jumped and jumped[-1][0] == last.group(1):
                jumped.pop()   # the last resort's own pick, not a way in's
            continue
        got = re.match(r'horde: wave \d+ guard at pad (\d+) .*; (\d+) less used ruled out', line)
        if not got:
            jumped.append(('?', line))
            continue
        pad, passed = got.group(1), int(got.group(2))
        fewer = sum(1 for w in ways if w != pad and uses(w) < uses(pad))
        if fewer > passed:
            jumped.append((pad, line))
        count[pad] = count.get(pad, 0) + 1
    check('each guard comes in by the least used way that passes', bool(count) and not jumped,
          f'{len(jumped)}: {jumped[:2]}')
    # breaches (step 5): sites on the fixture's outside walls, closed until the waves blow them
    # open; wave 5 has two open (gevr_house_breach.c gevrHouseBreachesForWave)
    breach_pads = dict(re.findall(r'house: breach (\d+) on pad (-?\d+)', log))
    # the round's own load: the stage loads again when the run starts, and each load's breaches
    # start shut
    last_load = log.rfind('house: breach 0 on pad')
    blown = re.findall(r'house: breach \(opening (\d+)\) blown open', log[last_load:])
    check('the house has breaches', len(breach_pads) >= 3, str(breach_pads))
    check('wave 5 blows two open, once each', len(blown) == 2 and len(set(blown)) == 2, str(blown))
    open_pads = {breach_pads[str(i)] for i in range(len(blown)) if str(i) in breach_pads}
    shut = [s for s in spawns if s[1] in breach_pads.values() and s[1] not in open_pads]
    check('no guard comes in by a breach still shut', not shut, str(shut[:1]))
    # Bond never fires, so the alive count only climbs: one that fell meant a guard came in on
    # a breach as it blew, into its blast (its pad stays shut while the blast burns)
    alive = [int(n) for n in re.findall(r'horde: wave \d+ guard at pad \d+ \(room -?\d+\), (\d+) alive', log[last_load:])]
    check('no guard dies as he comes in', alive == sorted(alive) and len(set(alive)) == len(alive), str(alive))
    # one open breach is on a floor Bond can walk to (breach 0 is in the bedroom, which has no
    # stairs), so it is one of a few spawn pads and the 8 a run lets in are a small sample: the
    # count is taken over the three wave 5 runs and the wave 10 run below
    # windows (step 5): the fixture's kitchen window is low and on an outside wall; a guard can
    # climb in at the pad inside it, and the glass breaks the first time one does
    this_load = log[last_load:]
    windows = dict((pad, opening) for opening, pad in
                   re.findall(r'house: window \(opening (\d+)\) in room \d+: guards climb in at pad (\d+)', this_load))
    check('the kitchen window is a way in', len(windows) == 1, str(windows))
    used = {s[1] for s in re.findall(r'horde: wave (\d+) guard at pad (\d+)', this_load) if s[1] in windows}
    broken = re.findall(r'house: a guard breaks the window \(opening (\d+)\)', this_load)
    check('a guard comes in by the window', len(used) == 1, f'{len(used)} windows used')
    check('its glass breaks once, the first time', sorted(broken) == sorted(windows[p] for p in used), str(broken))
    # wall buys and the box (step 6): in the two rooms downstairs (no stairs reach the bedroom),
    # the wall buys on their clear walls, the box (a crate) on the open floor (the fixture has no
    # table), spread over both, each its own spot (the small fixture runs short of spots 1.2 m
    # apart, so some are 0.6 m apart); the stations are placed again when the run starts, so the
    # last 12
    stations = re.findall(r'house: (box spot|wall buy) (\d+) on the (wall|table|floor) in room (\d+) at '
                          r'(-?[\d.]+) (-?[\d.]+) (-?[\d.]+) \(pad (\d+)\)', this_load)[-12:]
    check('four box spots and eight wall buys', [s[0] for s in stations].count('box spot') == 4
          and [s[0] for s in stations].count('wall buy') == 8, f'{len(stations)} stations')
    check('all downstairs', bool(stations) and all(s[3] in ('0', '1') for s in stations), str(stations[:1]))
    walls = [s for s in stations if s[0] == 'wall buy' and s[2] == 'wall']
    check('the wall buys on the walls', len(walls) >= 5, str(len(walls)))
    check('the box on the floor', bool(stations) and stations[0][2] == 'floor', str(stations[:1]))
    check('spread over both rooms', {s[3] for s in stations} == {'0', '1'})
    check('wall buys at chest height', bool(walls) and all(abs(float(s[5]) - 1.25) < 0.01 for s in walls))
    # every spot the rooms have, each its own (a ground-floor breach under the bedroom takes
    # a stretch of the front wall: 8 spots downstairs, 10 before it)
    spots_used = re.findall(r'house: \d+ station spots, \d+ in the rooms the start reaches \(mask [0-9a-f]+\), (\d+) used', this_load)
    distinct = len({s[4:7] for s in stations})
    check('each its own spot', bool(spots_used) and distinct == int(spots_used[-1]) >= 8,
          f'{distinct} spots, {spots_used[-1:]} used')
    check('Horde stands its markers there', 'horde: station markers placed' in this_load)
    # life-size in the house (owner 2026-12-06: "the weapon pickups are huge"), 2.5x on a level
    check("the house markers are their items' own size", 'guns x1.0, buys x1.0)' in this_load)

    # moving one in the setup break: carried to the kitchen's far wall, let go, it hangs there and
    # is kept for this scan; the next run in the same house finds it there
    move = {'GEVR_HOUSE_MOVE': '4 7.75 1.4 0.8'}
    log = horde(build, rom, temp / 'move', 1, env_extra=move)
    runs = [log]
    put = re.search(r'house: station 4 put down on the wall in room 1 at 7\.70 1\.40 0\.80', log)
    check('a wall buy carried to the kitchen wall hangs on it', put is not None,
          ''.join(re.findall(r'house: station 4 [^\n]*', log)[-1:]))
    check('its marker moves with it', 'horde: station markers placed again' in log)
    check('the spot is kept', (temp / 'move' / 'gevr_house_stations.txt').exists())
    log = horde(build, rom, temp / 'move', 1)
    runs.append(log)
    check('the next run has it where it was put',
          re.search(r'house: station 4 where a player put it: the wall in room 1 at 7\.70 1\.40 0\.80', log) is not None)
    check('and Horde uses it', re.search(r'house: wall buy 0 on the wall in room 1 at 7\.70 1\.40 0\.80', log) is not None)
    for again in runs:
        load = again[again.rfind('house: breach 0 on pad'):]
        spawns += re.findall(r'horde: wave (\d+) guard at pad (\d+) \(room (-?\d+)\), (\d+) alive', load)
    by_breach = [s for s in spawns if s[1] in open_pads]

    # a boss wave (10): every breach open (gevrHouseBreachesForWave(10) = 6, the fixture has 4),
    # and the bosses come in by doors and breaches, never the window
    log = horde(build, rom, temp / 'boss', 1, wave=10)
    this_load = log[log.rfind('house: breach 0 on pad'):]
    windows = re.findall(r'guards climb in at pad (\d+)', this_load)
    blown = set(re.findall(r'house: breach \(opening (\d+)\) blown open', this_load))
    check('wave 10 blows every breach open', len(blown) == len(re.findall(r'house: breach \d+ on pad', this_load)), str(sorted(blown)))
    bosses = re.findall(r'horde: wave 10 guard at pad (\d+) \(room -?\d+\), \d+ alive, a boss', this_load)
    check('bosses come', len(bosses) > 0, f'{len(bosses)}')
    check('no boss climbs in by a window', not [b for b in bosses if b in windows], str(bosses))
    # and the wave 10 run, every breach open: its guards (bosses too) by any breach
    boss_spawns = re.findall(r'horde: wave (\d+) guard at pad (\d+) \(room (-?\d+)\), (\d+) alive', this_load)
    by_breach += [s for s in boss_spawns if s[1] in breach_pads.values()]
    check('guards come in by an open breach', len(by_breach) > 0,
          f'{len(by_breach)} of {len(spawns) + len(boss_spawns)} in four runs')

    log = horde(build, rom, temp / 'level', 0, crate=True)
    check('with the house off, no house', 'house: chosen:' not in log and 'horde: in the house' not in log)
    crate_taken(check, log, 'on a level')
    buy_held(check, log, 'on a level')
    check('on a level the wall guns read across the room (2.5x)', 'guns x2.5, buys x1.5)' in log)
    spawns = re.findall(r'horde: wave (\d+) guard at pad (\d+) \(room (-?\d+)\), (\d+) alive', log)
    most = max((int(s[3]) for s in spawns), default=0)
    check("with the house off, Facility's swarm round reaches 12 alive", most == 12, f'most {most}')
    if failed:
        print(f'run folder kept: {temp}')
    else:
        shutil.rmtree(temp, ignore_errors=True)
    print('FAIL' if failed else 'PASS: Horde plays in the house, guards at its entrances, 8 at a time')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
