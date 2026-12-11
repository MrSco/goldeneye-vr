"""Your House's safety warning (docs/house-mixed-reality.md, safety), played on the hidden PC build.

The first time YOUR HOUSE is turned on in the Horde lobby (the row's toggle, here the gevr_net.txt
hook's "house"), the panel asks before anyone plays in their home: I understand keeps the house
on and is saved (HouseWarned=1), so turning it on again asks nothing; Not now turns the house off.
Once accepted, it is never asked again. Needs a PC build and the ROM, found as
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


def wait_for(game, folder, pattern, seconds):
    end = time.time() + seconds
    while game.poll() is None and time.time() < end:
        found = re.search(pattern, logs(folder))
        if found:
            return found
        time.sleep(0.25)
    return None


def hook(folder, word):
    (Path(folder) / 'gevr_net.txt').write_bytes(word.encode() + b'\n')


def click(folder, x, y):
    """the panel's canvas units, as test_house_horde.py's Resume"""
    (Path(folder) / 'gevr_script.txt').write_bytes(f'500 point {x} {y}\n900 point {x + 2} {y + 2}\n1400 click 80\n'.encode())


RESUME = (130, 885)   # the panel's own Resume, bottom left (test_house_horde.py's)


def toggles(folder):
    return len(re.findall(r'nethook: your house (on|off)', logs(folder)))


def toggle(game, folder):
    """the row's toggle once, waiting for the game to take it"""
    had = toggles(folder)
    hook(folder, 'house')
    end = time.time() + 20
    while game.poll() is None and time.time() < end and toggles(folder) == had:
        time.sleep(0.25)


def run(build, rom, folder, warned, answer, saved_on=0):
    """hosts Horde, turns YOUR HOUSE on (and off and on again); answer 'yes', 'no', 'quit' (the
    game closed at the prompt), 'resume' (the panel closed by its Resume, unanswered, then YOUR
    HOUSE turned on again), None (it is not asked) or 'none' (no toggling at all): the log and
    the ini the game saved"""
    cmd, env, flags = prepare(build, rom, folder, '0 axis leftx 0 1\n240000 quit\n', {'gevr_net.txt': 'host horde\n'})
    (Path(folder) / 'goldeneye-vr.ini').write_text(
        f'[VR]\nFrameRate=60\nHordeStage=34\nHordeHouse={saved_on}\nHouseWarned={warned}\n')
    cmd += ['--house', str(ROOT / 'port/tests/house_fixture.txt')]
    with open(Path(folder) / 'out.txt', 'wb') as out:
        game = subprocess.Popen(cmd, cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags)
        try:
            # another test's host on this PC holds the port: host again once it is free
            start, failed = time.time(), 0
            while game.poll() is None and time.time() - start < 120:
                text = logs(folder)
                if text.count('nethook: host failed') > failed:
                    failed = text.count('nethook: host failed')
                    time.sleep(5)
                    hook(folder, 'host horde')
                elif re.search(r'horde: \d+ reachable station pads', text):
                    break
                time.sleep(0.5)
            time.sleep(2)
            if answer == 'none':
                time.sleep(3)
                return logs(folder), ''
            toggle(game, folder)
            if answer:
                buttons = wait_for(game, folder, r'house: the safety warning\'s buttons at (\d+) (\d+) and (\d+) (\d+)', 20)
                if buttons and answer == 'quit':
                    time.sleep(1)
                    game.kill()   # gone at the prompt, unanswered
                elif buttons and answer == 'resume':
                    click(folder, *RESUME)
                    wait_for(game, folder, r'house: the safety warning (accepted|declined|closed unanswered)', 20)
                    time.sleep(2)
                    toggle(game, folder)   # asked again: the first was never answered
                    wait_for(game, folder, r"(?s)notice: your house's safety warning.*notice: your house's safety warning", 20)
                    time.sleep(2)
                elif buttons:
                    x, y = (int(buttons.group(1)), int(buttons.group(2))) if answer == 'yes' else \
                           (int(buttons.group(3)), int(buttons.group(4)))
                    click(folder, x, y)
                    wait_for(game, folder, r'house: the safety warning (accepted|declined)', 20)
            else:
                time.sleep(3)
            if answer in ('yes', None):
                # off and on again: asked no more
                toggle(game, folder)
                toggle(game, folder)
                time.sleep(3)
        finally:
            game.kill()
            game.wait()
    ini = Path(folder) / 'goldeneye-vr.ini'
    return logs(folder), ini.read_text(errors='replace') if ini.exists() else ''


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('SKIP: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 0
    temp = Path(tempfile.mkdtemp(prefix='gevr-house-warning-'))
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    log, ini = run(build, rom, temp / 'yes', 0, 'yes')
    said = re.findall(r'nethook: your house (on|off)', log)
    check('the first time, the panel asks', log.count("notice: your house's safety warning") == 1
          and 'panel: open' in log)
    check('YOUR HOUSE stays off until it is read', said[:1] == ['off'], str(said))
    check('I understand turns it on', 'house: the safety warning accepted; Your House on' in log
          and 'Your House off' not in log)
    check('it is saved', re.search(r'^HouseWarned=1', ini, re.M) is not None
          and re.search(r'^HordeHouse=1', ini, re.M) is not None)
    check('turned off and on again, asked no more', said == ['off', 'off', 'on']
          and log.count("notice: your house's safety warning") == 1, str(said))

    log, ini = run(build, rom, temp / 'no', 0, 'no')
    check('Not now leaves YOUR HOUSE off', 'house: the safety warning declined; Your House off' in log
          and re.search(r'^HordeHouse=0', ini, re.M) is not None)
    check('not saved as read', re.search(r'^HouseWarned=0', ini, re.M) is not None)

    # closed by the panel's Resume (or B, or Menu) in the Horde lobby, unanswered: Not now. Left
    # asked, the online pause showed the warning in place of itself every time it opened
    # (review, 2026-12-10); asked again on the next YOUR HOUSE
    log, ini = run(build, rom, temp / 'resume', 0, 'resume')
    check('closed unanswered by Resume: Not now, YOUR HOUSE off',
          'house: the safety warning closed unanswered; Your House off' in log
          and 'nethook: your house on' not in log and re.search(r'^HordeHouse=0', ini, re.M) is not None)
    check('closed unanswered: not saved as read, asked again on the next YOUR HOUSE',
          re.search(r'^HouseWarned=0', ini, re.M) is not None
          and log.count("notice: your house's safety warning") == 2
          and log.count("house: the safety warning's buttons at") == 2)

    # gone at the prompt: nothing saved on, so the next Horde is not in the house
    log, ini = run(build, rom, temp / 'quit', 0, 'quit')
    check('left at the prompt, YOUR HOUSE is not saved on', 'nethook: your house on' not in log
          and re.search(r'^HordeHouse=1', ini, re.M) is None, ''.join(re.findall(r'HordeHouse=\d', ini)))
    # a YOUR HOUSE saved on with the warning never read (an older version's ini): Horde plays the
    # map as it is
    log, _ = run(build, rom, temp / 'unread', 0, 'none', saved_on=1)
    check('saved on but never read: no house', re.search(r'horde: \d+ reachable station pads', log) is not None
          and 'horde: in the house' not in log)

    log, ini = run(build, rom, temp / 'read', 1, None)
    check('read before: never asked', 'nethook: your house on' in log
          and "notice: your house's safety warning" not in log)

    if failed:
        print(f'run folder kept: {temp}')
    else:
        shutil.rmtree(temp, ignore_errors=True)
    print('FAIL' if failed else 'PASS: Your House asks once, before anyone plays in their home')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
