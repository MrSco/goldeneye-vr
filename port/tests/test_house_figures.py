"""The Diorama's figures on the game's own AI (docs/house-mixed-reality.md, step 7), played on
the hidden PC build.

The fixture house (port/tests/house_fixture.txt) stands in for the headset's room, at the
figures' scale (GEVR_HOUSE_FIGURES: 600 world cm a metre, a 180 cm guard 30 cm tall). The PC
has no hands, so GEVR_FIGURE_DROP (src/game/gevr_house_figures.c) lets go of Facility's first
living guard over the living room's floor, as a hand would. Checked:

  a. the level loads with the room in it at the figures' scale, beside Facility;
  b. the guard lands in the room: his level chr moves onto its floor there;
  c. Bond, warped into the room facing him, is seen and fought with the guard's own AI
     (an attack action, Bond's health falls): no room-only AI;
  d. the guard stays on the room's floor while he fights;
  e. put back on the table (GEVR_FIGURE_BACK), he stands where he was plucked from;
  f. Bond plucked and let go over the room lands in it the same way and plays there as
     himself, and goes home when put back;
  g. without the room, no figures: the level loads as it is;
  h. with no scan at all, the play area is the figures' room: a guard let go there lands in it
     as his own level chr (no room-only AI anywhere).
  i. a restart of the same mission with a guard down in the room forgets him: the old run's
     put-back never reaches the fresh stage's guard in his slot.
  j. the Diorama off as the mission loads, in a headset (GEVR_HOUSE_FIGURES=live stands in for
     one): the room is there all the same, so a Diorama switched on mid-mission plucks at once,
     and the guard let go lands and fights on his own AI.

The window stays hidden and silent. Needs a PC build and the ROM.
"""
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
DROP = (1.2, 1.2)    # the living room, clear of the couch
WATCH = (4.2, 2.6)   # Bond, across the room from him
ATTACK = {8, 9, 10, 11, 12, 13, 18}   # ACT_ATTACK .. ACT_RUNPOS, ACT_SURPRISED (bondconstants.h)


def play(build, rom, folder, figures=True, back=None, seconds=70, who=0, house=True, drop=DROP, watch=WATCH, restart=False,
         live=False):
    cmd, env, flags = prepare(build, rom, folder, '5000 pad start 100\n6500 pad start 100\n%d quit\n' % (seconds * 1000))
    cmd += ['--no-launcher', '--boot-stage', '34']
    if house:
        cmd += ['--house', str(ROOT / 'port/tests/house_fixture.txt')]
    if who == -1:
        # Bond needs his body to stand in the room: the Diorama always plays him in third
        # person, the PC's flat third person stands in for it
        with open(Path(folder) / 'goldeneye-vr.ini', 'a') as ini:
            ini.write('ThirdPerson=1\n')
    if figures:
        env['GEVR_HOUSE_FIGURES'] = 'live' if live else '1'
        env['GEVR_FIGURE_DROP'] = f'{who} {drop[0]} {drop[1]}'
        if who == 0 and watch:
            env['GEVR_FIGURE_WATCH'] = f'{watch[0]} {watch[1]}'
        if back is not None:
            env['GEVR_FIGURE_BACK'] = str(back)
    if live:
        # the Diorama off as the stage loads: switched on mid-mission
        with open(Path(folder) / 'goldeneye-vr.ini', 'a') as ini:
            ini.write('MixedReality=0\n')
    if restart:
        # the mission's restart (Backspace, a speedrunner's reset: the timer on allows it)
        with open(Path(folder) / 'goldeneye-vr.ini', 'a') as ini:
            ini.write('SpeedrunTimer=1\n')
    warp = Path(folder) / 'gevr_warp.txt'
    with open(Path(folder) / 'out.txt', 'wb') as out:
        game = subprocess.Popen(cmd, cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags)
        start, warped, restarted = time.time(), False, 0.0
        try:
            while game.poll() is None and time.time() - start < seconds + 30:
                text = logs(folder)
                if restart and not restarted and 'lands in the room at' in text:
                    (Path(folder) / 'gevr_script.txt').write_bytes(b'500 key Backspace 300\n')
                    restarted = time.time()
                # the restarted stage's first seconds, past the old run's put-back time
                if restarted and time.time() - restarted > back + 10:
                    break
                watch = re.search(r'figures test: watch (at -?\d+ -?\d+ -?\d+ -?\d+)', text)
                if watch and not warped:
                    warp.write_bytes(watch.group(1).encode() + b'\n')   # the game deletes it once read
                    warped = True
                if back is not None and 'back on the table at' in text:
                    time.sleep(2)
                    break
                if not figures and 'stage: loading: lvlStageLoad done' in text:
                    time.sleep(3)
                    break
                time.sleep(0.25)
        finally:
            if game.poll() is None:
                game.kill()
            game.wait()
    return logs(folder)


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    temp = Path(tempfile.mkdtemp(prefix='gevr-house-figures-'))
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    for take in range(3):
        log = play(build, rom, temp / f'fight{take}', back=25)
        # a guard who has died by then (his own grenade, now and then) has no home to go to
        if ', dead; ' not in log:
            break
    check('a. the room is chosen for the figures', "house: chosen for the Diorama's figures: 3 rooms on 2 floors" in log)
    placed = re.search(r'house: \d+ tiles on \d+ floors added to the stan at .*rooms (\d+)\.\.(\d+)', log)
    check('a. its floors go into Facility', placed is not None)
    drop = re.search(r'figures test: drop guard (\d+) over house', log)
    check('b. a guard is dropped', drop is not None)
    land = re.search(r'figures: guard (\d+) lands in the room at house (-?[\d.]+) (-?[\d.]+) (-?[\d.]+) '
                     r'\(world (-?\d+) (-?\d+) (-?\d+), room (\d+)\)', log)
    check('b. he lands on the room floor where he was let go', land is not None and drop is not None
          and land.group(1) == drop.group(1) and abs(float(land.group(2)) - DROP[0]) < 0.05
          and abs(float(land.group(4)) - DROP[1]) < 0.05,
          land.group(0) if land else 'no landing')
    if placed and land:
        check('b. on one of the room\'s own tiles', int(placed.group(1)) <= int(land.group(8)) <= int(placed.group(2)),
              f'room {land.group(8)} of {placed.group(1)}..{placed.group(2)}')
    check('c. Bond goes into the room', re.search(r'warphook: pad \d+ -> ', log) is not None)
    poses = re.findall(r'figures: guard \d+ at house (-?[\d.]+) (-?[\d.]+) (-?[\d.]+), action (\d+)(, dead)?; '
                       r"Bond's health (-?[\d.]+)", log)
    actions = {int(p[3]) for p in poses}
    check('c. the guard fights Bond with his own AI', bool(actions & ATTACK), f'actions {sorted(actions)}')
    healths = [float(p[5]) for p in poses]
    check("c. his shots hurt Bond", bool(healths) and min(healths) < 1.0, f'health {min(healths) if healths else "?"}')
    inside = all(-0.1 <= float(p[0]) <= 8.1 and -0.1 <= float(p[2]) <= 4.1 for p in poses)
    check('d. he stays on the room\'s floor', bool(poses) and inside, f'{len(poses)} poses')
    home = re.search(r'figures: guard (\d+) back on the table at (-?\d+) (-?\d+) (-?\d+)', log)
    check('e. put back, he goes home', home is not None, home.group(0) if home else 'not back')

    log = play(build, rom, temp / 'bond', back=8, who=-1, seconds=40)
    land = re.search(r'figures: Bond 0 lands in the room at house (-?[\d.]+) (-?[\d.]+) (-?[\d.]+) \(world .* room (\d+)\)', log)
    placed = re.search(r'house: \d+ tiles on \d+ floors added to the stan at .*rooms (\d+)\.\.(\d+)', log)
    check('f. Bond lands in the room', land is not None and placed is not None
          and int(placed.group(1)) <= int(land.group(4)) <= int(placed.group(2)), land.group(0) if land else 'no landing')
    poses = re.findall(r'figures: Bond 0 at house (-?[\d.]+) (-?[\d.]+) (-?[\d.]+)', log)
    check('f. and stands on its floor', bool(poses) and all(-0.1 <= float(p[0]) <= 8.1 and -0.1 <= float(p[2]) <= 4.1 for p in poses),
          f'{len(poses)} poses')
    check('f. put back, he goes home', re.search(r'figures: Bond 0 back on the table at', log) is not None)

    log = play(build, rom, temp / 'plain', figures=False, seconds=25)
    check("g. without the figures' room, the house is life size", "for the Diorama's figures" not in log
          and 'house: chosen: 3 rooms on 2 floors' in log)
    check('g. nothing is dropped', 'figures test' not in log and 'figures: guard' not in log)

    # a restart of the same mission with a guard down in the room: the stage loads fresh under the
    # same stage number, and the figure he was belongs to the stage just freed; the old put-back
    # must not reach the fresh guard in his slot (with the old load's home tile)
    log = play(build, rom, temp / 'restart', back=12, watch=None, seconds=60, restart=True)
    again = log.find('speedrun: restarting stage')
    check('i. a guard lands, then the mission restarts', 'lands in the room at' in log and again >= 0)
    after = log[again:] if again >= 0 else ''
    check('i. the restart forgets the figures', "figures: the stage's figures forgotten for the new load" in after)
    stale = re.search(r'figures: guard \d+ (back on the table|found no room)[^\n]*', after)
    check('i. nothing of the old run reaches the fresh stage', again >= 0 and stale is None,
          stale.group(0) if stale else '')

    area = (0.5, -0.8)
    log = play(build, rom, temp / 'area', back=12, house=False, drop=area, watch=None, seconds=40)
    check("h. no scan: the play area is the figures' room", "house: no scan; the figures' room is the play area" in log
          and "house: chosen for the Diorama's figures: 1 rooms on 1 floors" in log)
    land = re.search(r'figures: guard (\d+) lands in the room at house (-?[\d.]+) (-?[\d.]+) (-?[\d.]+) ', log)
    check('h. a guard let go there lands in it', land is not None and abs(float(land.group(2)) - area[0]) < 0.05
          and abs(float(land.group(4)) - area[1]) < 0.05, land.group(0) if land else 'no landing')
    check('h. and goes home when put back', re.search(r'figures: guard \d+ back on the table at', log) is not None)

    # the Diorama off at the load, switched on mid-mission (owner, 2026-12-05: it plucked in 0.5.34)
    log = play(build, rom, temp / 'live', back=25, live=True)
    check("j. the Diorama off at the load: the figures' room is there all the same",
          "house: chosen for the Diorama's figures: 3 rooms on 2 floors" in log)
    land = re.search(r'figures: guard (\d+) lands in the room at house (-?[\d.]+) (-?[\d.]+) (-?[\d.]+) ', log)
    check('j. a guard let go mid-mission lands in it', land is not None and abs(float(land.group(2)) - DROP[0]) < 0.05,
          land.group(0) if land else 'no landing')
    poses = re.findall(r'figures: guard \d+ at house (-?[\d.]+) (-?[\d.]+) (-?[\d.]+), action (\d+)', log)
    actions = {int(p[3]) for p in poses}
    check('j. and fights Bond on his own AI (chrTick)', bool(actions & ATTACK), f'actions {sorted(actions)}')

    if failed:
        print(f'run folder kept: {temp}')
    else:
        shutil.rmtree(temp, ignore_errors=True)
    print('FAIL' if failed else "PASS: the Diorama's plucked guards play on in the room with the game's own AI")
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
