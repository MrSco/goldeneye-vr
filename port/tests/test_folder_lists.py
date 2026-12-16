"""The Multiplayer folder's list pages, level grid and solo Horde (owner 2026-12-06: "see them
all at once and choose"; "play horde mode MR solo first and foremost"; 2026-12-07: "I like how we
used to have the horde mode in multiplayer, not a separate option"), played on the hidden PC
build with a player's pad (src/game/gevr_online.c ONLINE_CHOICES, ONLINE_LEVELS, Practice's Mode):

  a. Multiplayer's first page has GE32's three rows, no Horde of its own; Practice's Mode (its
     first row) opens a list of two, Horde chosen: Practice's page turns to Horde's rows, Start
     Wave stepped to 3, A on Level opens the photo grid (front.c frontStageSelect*), right and A
     pick the next map, START plays it alone on this machine (net_core.c netHordeSoloHost): the
     run loads on that map at wave 3, and nothing is hosted for others (no lobby service, no LAN
     beacon);
  b. Practice: A on Scenario opens its list, down and A choose the second; A on Level opens
     the grid and a map is picked; A on Music opens its list, the third chosen; START plays the
     scenario and map chosen, the music saved;
  c. Host a Game: A on Mode opens the three modes, Horde chosen; Horde's Level opens the grid
     of Horde's maps, B backs out of it;
  d. with a room scan (--house, the fixture house; the safety notice read): Horde's grid has
     Your House first, and picking it plays the run in the house (the theme map kept);
  e. a solo Horde left (the setup break's pause window, Leave match..., Leave): the new run
     opens Practice again, still on Horde;
  f. Your House picked before the safety notice was read: the notice asks, its I understand
     turns the house on, and START plays the house.

Needs a PC build and the ROM, found as test_split_playtest.py finds them. Nothing goes online
(127.0.0.1, GEVR_TEST_LOOPBACK).
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from test_boot_straight import logs, prepare, run
from test_online_folder import LIFT, TO_FOLDER, TO_MULTIPLAYER, TO_PRACTICE, kill_copies, script
from test_split_playtest import find_build, find_rom

ROOT = Path(__file__).resolve().parents[2]


def pads(at, *presses, gap=500):
    """pad presses from at, gap ms apart"""
    return [f'{at + gap * k} pad {p} 100' for k, p in enumerate(presses)]


def point(at, y):
    """the pointer on a sub-page's row at y (window thousandths), then the pad's A"""
    return [f'{at} mouse 300 {y}', f'{at + 300} mouse 301 {y + 1}', f'{at + 800} pad a 100']


# a sub-page's rows by the pointer (test_online_folder.py ROW: 0x14 apart from 387 thousandths)
ROWS = [387 + 61 * k for k in range(8)]
# a list longer than eight rows sits LIFT higher (front.c FOLDER_LIFT): Practice's nine
LROWS = [y - LIFT for y in ROWS] + [387 - LIFT + 61 * 8]
# Practice on Horde (PracticeMode=2 in the ini): its rows Mode, Level, Start Wave
TO_HORDE = TO_PRACTICE
HORDE_INI = '[VR]\nFrameRate=60\nHordeStage=34\nHordeHouse=0\nPracticeMode=2\n'
# a. Practice's Mode (its first row), A: the list's second, Horde; Start Wave (now the third)
# right twice; Level (the second), A, the grid: right, A; START
HORDE = TO_PRACTICE + point(21000, LROWS[0]) + [
    '22500 shot modes'] + point(23000, ROWS[1]) + ['24500 shot horde', f'25000 mouse 300 {ROWS[2]}', f'25300 mouse 301 {ROWS[2] + 1}'] + pads(
    26000, 'dpright', 'dpright') + point(27500, ROWS[1]) + ['29000 shot grid'] + pads(29500, 'dpright', 'a') + [
    '31500 shot horde_picked', '32500 pad start 100', '74000 quit']
# b. Practice's rows by the pointer, A on each (Practice and the Scenario and Music lists are longer
# than eight rows: lifted): Scenario (second, under Mode), the list's second;
# Level (third), the grid's next by the pad; Music (eighth, the Weapons set not Custom), the
# list's third; START
PRACTICE = (TO_PRACTICE + point(21000, LROWS[1]) + ['22500 shot scenarios'] + point(23000, LROWS[1])
            + point(24500, LROWS[2]) + ['26500 shot practice_grid'] + pads(27000, 'dpright', 'a')
            + point(29000, LROWS[7]) + ['30500 shot music'] + point(31500, LROWS[2])   # Music's 19: lifted
            + ['33500 shot practice_done', '34500 pad start 100', '45000 quit'])
# c. Online's second row Host a Game; Mode (its first): A, down twice, A; Level: down, A; B
HOST = (TO_FOLDER + pads(21000, 'dpdown', 'a') + pads(22500, 'a') + ['23500 shot modes']
        + pads(24000, 'dpdown', 'dpdown', 'a') + ['26000 shot host_horde'] + pads(26500, 'dpdown', 'a')
        + ['28000 shot host_grid'] + pads(28500, 'b') + ['30000 shot host_back', '31000 quit'])
# d. Practice on Horde, A on Level (the second row); the grid up and left to its first tile,
# Your House; A; START
TO_HOUSE_TILE = TO_HORDE + point(21000, ROWS[1]) + ['22500 shot house_grid'] + pads(
    23000, 'dpup', 'dpup', 'dpup', 'dpleft', 'dpleft', 'dpleft', 'dpleft', 'dpleft', 'dpleft', 'dpleft', gap=300) + pads(26500, 'a')
HOUSE = TO_HOUSE_TILE + ['28000 shot house_page', '29000 pad start 100', '75000 quit']
# e. Practice on Horde, START; the setup break's pause window (one player: it opens by itself), its
# Leave match... and the question's Leave (canvas units, as test_online_folder.py PRACTICE's)
LEAVE = TO_HORDE + ['22000 pad start 100', '42000 point 1000 900', '42500 point 1059 910', '43000 click 80',
                    '44500 point 960 515', '44900 point 966 520', '45500 click 80', '46500 shot left', '70000 quit']
# f. as d., the notice not yet read: the grid's Your House, A; the notice answered live (run_house)
NOTICE = TO_HOUSE_TILE + ['29000 shot notice', '150000 quit']


def run_house(build, rom, folder, lines, warned=1, answer=False):
    """the folder's Horde with the fixture house (--house); answer: the safety notice's I
    understand clicked once it asks (test_house_warning.py's way), then START"""
    cmd, env, flags = prepare(build, rom, folder, script(lines))
    (Path(folder) / 'goldeneye-vr.ini').write_text(HORDE_INI + f'HouseWarned={warned}\n')
    cmd += ['--house', str(ROOT / 'port/tests/house_fixture.txt')]
    with open(Path(folder) / 'out.txt', 'wb') as out:
        game = subprocess.Popen(cmd, cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags)
        try:
            if answer:
                end, found = time.time() + 60, None
                while game.poll() is None and time.time() < end and not found:
                    found = re.search(r"house: the safety warning's buttons at (\d+) (\d+)", logs(folder))
                    time.sleep(0.25)
                if found:
                    x, y = int(found.group(1)), int(found.group(2))
                    (Path(folder) / 'gevr_script.txt').write_bytes(
                        f'500 point {x} {y}\n900 point {x + 2} {y + 2}\n1400 click 80\n3500 shot answered\n'
                        '5000 pad start 100\n25000 quit\n'.encode())
            code = game.wait(timeout=150)
        except subprocess.TimeoutExpired:
            game.kill()
            code = 'timeout'
    return code, logs(folder)


def picks(log, pattern):
    return [m.group(1) for m in re.finditer(pattern, log)]


LEVEL = r'folder: level (?!grid)([^\r\n]+)'


def match_planes(log):
    """the near and far planes the match's stage loaded for itself (bgfog.c fogLoadLevelEnvironment's
    log) after the last stage switch; None if it kept the front end's (front.c viSetZRange 100 to
    10000). A match of one player loaded none, and its near plane stood past the hands: the arm
    drew hollow (owner 2026-12-07, Horde started from the game's own menus)"""
    switches = list(re.finditer(r'stage: switching to (\d+)', log))
    if not switches:
        return None
    last = switches[-1]
    for m in re.finditer(r'fog: stage (\d+) environment, z range ([\d.]+) to ([\d.]+)', log[last.end():]):
        if m.group(1) == last.group(1):
            return float(m.group(2)), float(m.group(3))
    return None


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    temp = Path(tempfile.mkdtemp(prefix='gevr-lists-'))
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    # a. solo Horde
    code, log = run(build, rom, temp / 'horde', script(HORDE),
                    {'goldeneye-vr.ini': '[VR]\nFrameRate=60\nHordeStage=34\nHordeStartWave=1\nHordeHouse=0\nPracticeMode=0\n'})
    check("a: the first page has GE32's three rows", re.findall(r'folder: first page, (\d+) rows', log)[-1:] == ['3'],
          f'exit {code}')
    check("a: Practice's Mode lists Deathmatch and Horde", 'folder: Mode list, 2 choices' in log)
    check('a: Horde chosen there', 'folder: Mode is Horde' in log)
    check("a: Practice turns to Horde's rows", any('Waves of guards' in l for l in re.findall(r'folder: info "([^"]*)"', log)))
    check('a: Start Wave stepped to 3', 'horde: start wave 3' in log)
    check('a: Level opens the grid', re.search(r'folder: level grid, \d+ tiles', log) is not None)
    picked = picks(log, LEVEL)
    solo = re.search(r'solo horde: ([^,\r\n]+), wave (\d+)', log)
    check('a: the map picked is the one played, at wave 3', bool(picked) and solo is not None
          and solo.group(1) == picked[-1] and solo.group(2) == '3', f'{picked} {solo.group(0) if solo else None}')
    check('a: the run loads', re.search(r'horde: \d+ reachable station pads', log) is not None)
    planes = match_planes(log)
    check("a: the run loads its own near and far planes, not the menus'", planes is not None and planes[0] < 100,
          f'{planes}')
    check('a: hosted for no one else', 'online: hosting' not in log and 'beacon' not in log.lower(),
          ' | '.join(l for l in log.splitlines() if 'hosting' in l or 'beacon' in l.lower())[:300])

    # b. Practice's lists and grid
    code, log = run(build, rom, temp / 'practice', script(PRACTICE),
                    {'goldeneye-vr.ini': '[VR]\nFrameRate=60\nMpScenario=0\nMpWeaponSet=0\nMpMusic=0\nMpStage=27\n'})
    check('b: Scenario opens its list', re.search(r'folder: Scenario list, \d+ choices', log) is not None, f'exit {code}')
    scenario = picks(log, r'folder: Scenario is ([^\r\n]+)')
    check('b: the second scenario chosen', bool(scenario), f'{scenario}')
    stage = picks(log, LEVEL)
    check('b: a map picked from the grid', bool(stage), f'{stage}')
    music = picks(log, r'folder: Music is ([^\r\n]+)')
    check('b: Music opens its list, the third chosen', re.search(r'folder: Music list, \d+ choices', log) is not None
          and bool(music), f'{music}')
    played = re.search(r'practice: ([^,\r\n]+), ([^,\r\n]+), \d+ bot[^\r\n]*', log)
    # a Watch choice plays its scenario with the host watching (net_core.c netPracticeScenarioPosName)
    watch = bool(scenario) and scenario[-1].startswith('Watch')
    want = 'Gun Game' if scenario and scenario[-1] == 'Watch Gun Game' else None if watch else scenario[-1] if scenario else ''
    check('b: Practice plays them', played is not None and bool(stage) and played.group(1) == stage[-1]
          and (want is None or played.group(2) == want) and watch == ('the host watches' in played.group(0)),
          f'{played.group(0) if played else None} {stage} {scenario}')
    planes = match_planes(log)
    check('b: the match loads its own near and far planes', planes is not None and planes[0] < 100, f'{planes}')
    ini = (temp / 'practice' / 'goldeneye-vr.ini').read_text(errors='replace')
    check('b: the music saved', re.search(r'^MpMusic=2$', ini, re.M) is not None,
          ' '.join(l for l in ini.splitlines() if l.startswith('MpMusic')))

    # c. Host a Game's Mode list, Horde's grid
    code, log = run(build, rom, temp / 'host', script(HOST))
    check('c: Mode opens its list', 'folder: Mode list, 3 choices' in log, f'exit {code}')
    check('c: Horde chosen', 'folder: Mode is Horde' in log)
    check('c: Horde\'s Level opens its grid', re.search(r'folder: level grid, \d+ tiles(?!, Your House)', log) is not None)
    check('c: B backs out of it, nothing picked', not picks(log, LEVEL))

    # d. Your House in Horde's grid
    code, log = run_house(build, rom, temp / 'house', HOUSE)
    check('d: the grid has Your House', re.search(r'folder: level grid, \d+ tiles, Your House', log) is not None,
          f'exit {code}')
    check('d: Your House picked', 'folder: level Your House' in log)
    solo = re.search(r'solo horde: ([^,\r\n]+), wave', log)
    check('d: the run plays the house', solo is not None and '(your house)' in solo.group(1)
          and 'horde: in the house' in log, solo.group(0) if solo else '')

    # e. leaving a solo Horde
    folder = temp / 'leave'
    try:
        code, log = run(build, rom, folder, script(LEAVE), {'goldeneye-vr.ini': HORDE_INI})
        check('e: Leave clicked through', 'solo horde:' in log and 'resume: the next run opens online' in log, f'exit {code}')
        end = time.time() + 60
        # the resumed run's Practice page ("practice: folder open" is only the resume's), on Horde
        back = re.compile(r'practice: folder open.*?folder: info "Waves of guards', re.S)
        while time.time() < end and not back.search(logs(folder)):
            time.sleep(1)
        check('e: the new run opens Practice, still on Horde', back.search(logs(folder)) is not None,
              ' | '.join(l for l in logs(folder).splitlines() if 'folder open' in l)[-300:])
    finally:
        kill_copies(folder)

    # f. the safety notice asked from the folder
    code, log = run_house(build, rom, temp / 'notice', NOTICE, warned=0, answer=True)
    check('f: Your House asks the notice first', 'folder: level Your House, the safety notice asked' in log, f'exit {code}')
    check('f: I understand turns it on', 'house: the safety warning accepted; Your House on' in log)
    solo = re.search(r'solo horde: ([^,\r\n]+), wave', log)
    check('f: START plays the house', solo is not None and '(your house)' in solo.group(1), solo.group(0) if solo else '')

    keep = os.environ.get('GEVR_SHOTS_OUT')   # the shots kept to look at (a passing test's folder goes)
    if keep:
        Path(keep).mkdir(parents=True, exist_ok=True)
        for shot in temp.glob('*/shots/*.bmp'):
            shutil.copy(shot, Path(keep) / f'{shot.parent.parent.name}_{shot.name}')
    print('PASS' if not failed else 'FAIL: ' + ', '.join(failed) + f' (logs in {temp})')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
