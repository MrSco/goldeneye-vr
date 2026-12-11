"""Horde in "Your House" when every way into the player's rooms is beside him (owner 2026-12-08).

The owner's Quest round had no guard all wave: his rooms joined the rest of the house only
through unscanned space, and every way into them (a window's climb-in spot under the headset)
stood within the spawn's 2.5 m of him, so no spawn pad ever passed. The fixture's bedroom is
the same: upstairs, no stairs, its only way in the breach that wave 1 blows open. Bond stands on
that breach's own pad, played on the hidden PC build:

  A. Bond starts in the bedroom (GEVR_HOUSE_START_ROOM=2). Guards still come, by the last
     resort: the walk's spot farthest from him, past arm's reach, all of them in the bedroom.
  B. Bond starts downstairs; once guards are in, he goes to the bedroom's breach pad. The guards
     downstairs, with no walk to him, go round off stage and come in on the bedroom's floor.

START WAVE comes from the gevr_net.txt hook, the pause window's Resume from the input script,
Bond's moves from gevr_warp.txt. Needs a PC build and the ROM, found as test_split_playtest.py
finds them.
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
from test_house_horde import RESUME
from test_split_playtest import find_build, find_rom

ROOT = Path(__file__).resolve().parents[2]
BEDROOM = 2   # the fixture's upstairs room (port/tests/house_fixture.txt): no stairs reach it


def bedroom_breach(text):
    """the pad of the breach in the bedroom, from this load's lines; None until both are logged"""
    load = text.rfind('house: breach 0 on pad')
    if load < 0:
        return None
    rooms = dict(re.findall(r'house: breach (\d+) \(opening \d+\) in room (\d+)', text))
    pads = dict(re.findall(r'house: breach (\d+) on pad (-?\d+)', text[load:]))
    for breach, room in rooms.items():
        if int(room) == BEDROOM and breach in pads:
            return int(pads[breach])
    return None


def play(build, rom, folder, start_in_bedroom):
    env = {'GEVR_HOUSE_START_ROOM': str(BEDROOM)} if start_in_bedroom else {}
    cmd, env, flags = prepare(build, rom, folder, '0 axis leftx 0 1\n300000 quit\n', {'gevr_net.txt': 'host horde\n'},
                              env)
    (Path(folder) / 'goldeneye-vr.ini').write_text(
        '[VR]\nFrameRate=60\nHordeStage=34\nHordeHouse=1\nHouseWarned=1\nHordeStartWave=1\n')
    cmd += ['--house', str(ROOT / 'port/tests/house_fixture.txt')]
    hook = Path(folder) / 'gevr_net.txt'
    warp = Path(folder) / 'gevr_warp.txt'
    with open(Path(folder) / 'out.txt', 'wb') as out:
        game = subprocess.Popen(cmd, cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags)
        start, step, failed, waved, moved = time.time(), 0, 0, 0.0, 0.0
        try:
            while game.poll() is None and time.time() - start < 240:
                text = logs(folder)
                if step == 0 and text.count('nethook: host failed') > failed:
                    failed = text.count('nethook: host failed')
                    time.sleep(5)
                    hook.write_bytes(b'host horde\n')
                elif step == 0 and re.search(r'horde: \d+ reachable station pads', text) and bedroom_breach(text) is not None:
                    # A: onto the breach's pad before the wave, so no guard comes in before he stands there
                    if start_in_bedroom:
                        warp.write_bytes(f'{bedroom_breach(text)}\n'.encode())
                        time.sleep(1.5)
                    hook.write_bytes(b'wave\n')
                    step = 1
                elif step == 1 and 'nethook: start wave' in text:
                    (Path(folder) / 'gevr_script.txt').write_bytes(RESUME.encode())
                    step, waved = 2, time.time()
                # B: once two guards are in downstairs, up to the bedroom's breach pad
                elif step == 2 and not start_in_bedroom and not moved and len(re.findall(
                        r'horde: wave \d+ guard at pad', text[text.rfind('nethook: start wave'):])) >= 2:
                    (Path(folder) / 'gevr_cheat.txt').write_bytes(b'invincible\n')
                    warp.write_bytes(f'{bedroom_breach(text)}\n'.encode())
                    moved = time.time()
                elif step == 2 and start_in_bedroom and (time.time() - waved > 30 or len(re.findall(
                        r'horde: wave \d+ guard at pad', text[text.rfind('nethook: start wave'):])) >= 4):
                    break
                elif step == 2 and moved and (time.time() - moved > 40 or len(re.findall(
                        r'horde: guard \d+ goes round off stage', text)) >= 2):
                    break
                elif step == 2 and time.time() - waved > 90:
                    break
                time.sleep(0.5)
        finally:
            game.kill()
            game.wait()
    return logs(folder)


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('SKIP: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 0
    temp = Path(tempfile.mkdtemp(prefix='gevr-house-cut-off-'))
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    # A. in the bedroom from the start, on its only way in
    log = play(build, rom, temp / 'a', True)
    placed = re.search(r'house: \d+ tiles on \d+ floors added to the stan at .*rooms (\d+)\.\.(\d+)', log)
    breach = bedroom_breach(log)
    check('A. the bedroom has a breach', breach is not None)
    check('A. the start is in the bedroom', f'GEVR_HOUSE_START_ROOM: the start is in house room {BEDROOM}' in log)
    warped = re.search(rf'warphook: .*pad {breach}\b.*', log) if breach is not None else None
    check("A. Bond stands on the breach's pad", warped is not None, f'pad {breach}')
    blown = re.findall(r'house: breach \(opening \d+\) blown open in room (\d+)', log)
    check('A. wave 1 blows the bedroom breach open', str(BEDROOM) in blown, str(blown))
    wave = log[log.rfind('nethook: start wave'):]
    spawns = re.findall(r'horde: wave \d+ guard at pad (\d+) \(room (-?\d+)\)', wave)
    check('A. guards come all the same', len(spawns) >= 3, f'{len(spawns)} spawned')
    resorts = [float(m) for m in re.findall(r'horde: no way in passes: the last resort, pad \d+, ([\d.]+) m', wave)]
    check('A. by the last resort', len(resorts) >= 1, f'{len(resorts)} lines')
    check("A. never within arm's reach of Bond", bool(resorts) and min(resorts) >= 1.2, str(resorts))
    if placed:
        bedroom = int(placed.group(1)) + BEDROOM
        elsewhere = [s for s in spawns if int(s[1]) != bedroom]
        check('A. every guard comes in in the bedroom, where Bond is', bool(spawns) and not elsewhere,
              str(elsewhere[:2]))

    # B. downstairs first, then up to the bedroom's breach pad: the guards downstairs come round
    log = play(build, rom, temp / 'b', False)
    placed = re.search(r'house: \d+ tiles on \d+ floors added to the stan at .*rooms (\d+)\.\.(\d+)', log)
    breach = bedroom_breach(log)
    wave = log[log.rfind('nethook: start wave'):]
    downstairs = re.findall(r'horde: wave \d+ guard at pad \d+ \(room (-?\d+)\)', wave)
    check('B. guards come in downstairs first', len(downstairs) >= 2, f'{len(downstairs)} spawned')
    warped = re.search(rf'warphook: .*pad {breach}\b.*', wave) if breach is not None else None
    check("B. Bond goes up to the bedroom breach's pad", warped is not None, f'pad {breach}')
    rounds = re.findall(r'horde: guard \d+ goes round off stage from room (-?\d+): in at pad (\d+) \(room (-?\d+)\)', wave)
    check('B. the guards downstairs come round to him', len(rounds) >= 1, f'{len(rounds)} came round')
    if placed:
        bedroom = int(placed.group(1)) + BEDROOM
        check('B. into the bedroom', bool(rounds) and all(int(r[2]) == bedroom for r in rounds), str(rounds[:2]))
        check("B. not by the breach he stands on", bool(rounds) and all(int(r[1]) != breach for r in rounds),
              str(rounds[:2]))

    if not failed:
        shutil.rmtree(temp, ignore_errors=True)
    print(f'{"FAIL" if failed else "PASS"}: {len(failed)} failed' + (f'; logs in {temp}' if failed else ''))
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
