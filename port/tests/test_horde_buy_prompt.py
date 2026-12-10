"""Horde's buy prompts over the stations, played on the hidden PC build.

Owner 2026-12-10: "the messages in horde for buying weapons and boxes should appear over the
weapon and appear when you approach it instead of being pinned in my view and the messages get
cut off too when i don't have enough points it just says NEED at the end of the line".

The host's Horde on Facility (no house), wave 1, 500 points. Bond is put on the Shotgun's wall
buy (750) and on the Mystery Box (950) in turn (gevr_warp.txt), and backs off a step so the
station is ahead. Each time the station's prompt is drawn in the world (gevr_horde.c
gevrHordeDrawPrompt, gunfire.c gevrDrawWorldLabel): straight over the station's marker as it is
seen, above it, on lines of their own, every letter of its text drawn, the last line the whole
reason ("NEED 250 MORE PTS"). Played twice: the cartridge's look and Bean's (the player's own
XBLA files, GEVR_BEAN_FILES or the main checkout's build/xbla-files). Each copy's view is kept
in shots/ for a look. Needs a PC build and the ROM, found as test_split_playtest.py finds them.
"""
# gevr_run_tests: hosts on the game's port
import re
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from test_boot_straight import logs, prepare
from test_house_horde import RESUME
from test_oddjob_hats_play import bean_files
from test_split_playtest import find_build, find_rom

STATIONS = (('SHOTGUN', 'shotgun', 750), ('the box', 'box', 950))


def play(build, rom, folder, bean):
    """the run: the stations' lines, each prompt drawn, then quit; the log"""
    cmd, env, flags = prepare(build, rom, folder, '300000 quit\n', {'gevr_net.txt': 'host horde\n'})
    (Path(folder) / 'goldeneye-vr.ini').write_text(
        '[VR]\nFrameRate=60\nHordeStage=34\nHordeHouse=0\nHordeStartWave=1\n')
    link = None
    if bean:
        link = Path(folder) / 'texture-packs' / 'ge007-bean' / 'files'
        link.parent.mkdir(parents=True, exist_ok=True)
        subprocess.run(['cmd', '/c', 'mklink', '/J', str(link), bean], check=True, capture_output=True)
    hook = Path(folder) / 'gevr_net.txt'
    script = Path(folder) / 'gevr_script.txt'
    try:
        with open(Path(folder) / 'out.txt', 'wb') as out:
            game = subprocess.Popen(cmd, cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT,
                                    creationflags=flags)
            start, step, at, failed, which = time.time(), 0, 0.0, 0, 0
            try:
                while game.poll() is None and time.time() - start < 240:
                    text = logs(folder)
                    if step == 0 and text.count('nethook: host failed') > failed:
                        failed = text.count('nethook: host failed')   # another test's host: again
                        time.sleep(5)
                        hook.write_bytes(b'host horde\n')
                    elif step == 0 and re.search(r'horde: \d+ reachable station pads', text):
                        time.sleep(2)
                        hook.write_bytes(b'wave\n')
                        step = 1
                    elif step == 1 and 'nethook: start wave' in text:
                        script.write_bytes(RESUME.encode())
                        (Path(folder) / 'gevr_cheat.txt').write_bytes(b'invincible\n')
                        step, at = 2, time.time()
                    elif step == 2 and time.time() - at > 3:
                        name, shot, _ = STATIONS[which]
                        pad = re.search(rf'horde: station \d+, {name}: pad (\d+)', text)
                        if not pad:
                            break
                        (Path(folder) / 'gevr_warp.txt').write_bytes(f'{pad.group(1)}\n'.encode())
                        step, at = 3, time.time()
                    elif step == 3 and time.time() - at > 2:
                        # a step back: the station ahead, in reach
                        script.write_bytes(f'100 axis lefty 1 300\n1500 shot {STATIONS[which][1]}\n'.encode())
                        step, at = 4, time.time()
                    elif step == 4 and time.time() - at > 3 and f'prompt over {STATIONS[which][0]} ' in text:
                        which += 1
                        if which == len(STATIONS):
                            break
                        step, at = 2, time.time() - 3
                    elif step == 4 and time.time() - at > 20:
                        break
                    time.sleep(0.5)
            finally:
                game.kill()
                game.wait()
    finally:
        if link is not None:   # the junction only, never the player's files behind it
            subprocess.run(['cmd', '/c', 'rmdir', str(link)], capture_output=True)
    return logs(folder)


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    bean = bean_files()
    if not bean:
        print("FAIL: needs Bean's files (GEVR_BEAN_FILES, or the main checkout's build/xbla-files)")
        return 1
    root = Path(tempfile.mkdtemp(prefix='gevr-horde-prompt-'))
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    for look, files in (('cartridge', None), ('Bean', bean)):
        log = play(build, rom, root / look, files)
        check(f'{look}: the wave starts', 'nethook: start wave' in log)
        for name, shot, cost in STATIONS:
            line = re.search(rf'horde: slot 0 prompt over {name} at (-?\d+) (-?\d+) (-?\d+) '
                             rf'\(shown at (-?\d+) (-?\d+) (-?\d+)\), (\d+) lines, (\d+) of (\d+) letters: (.*)', log)
            check(f'{look}: {name}: its prompt is drawn in the world', line is not None,
                  re.search(rf'horde: slot 0 at {name}.*', log).group(0) if re.search(rf'horde: slot 0 at {name}', log)
                  else 'never at it')
            if not line:
                continue
            x, y, z, sx, sy, sz, lines, drawn, letters = (int(v) for v in line.groups()[:9])
            parts = line.group(10).strip().split('|')
            check(f'{look}: {name}: over the station as it is seen, above it',
                  abs(x - sx) <= 1 and abs(z - sz) <= 1 and y > sy + 10, line.group(0))
            check(f'{look}: {name}: every letter drawn, on lines of their own',
                  drawn == letters and letters > 0 and lines >= len(parts) >= 3, line.group(0))
            check(f'{look}: {name}: the last line is the whole reason',
                  parts[-1] == f'NEED {cost - 500} MORE PTS', parts[-1])
            check(f'{look}: {name}: the view kept', (root / look / 'shots' / f'{shot}.bmp').exists(),
                  str(root / look / 'shots' / f'{shot}.bmp'))
    print(f'(the copies: {root})')
    if failed:
        print(f'FAIL: {len(failed)} check(s)')
        return 1
    print('PASS: the buy prompts stand over their stations, whole')
    return 0


if __name__ == '__main__':
    sys.exit(main())
