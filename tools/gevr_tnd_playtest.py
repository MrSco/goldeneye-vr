"""Tomorrow Never Dies 64's Party, played: Bond walks in with nothing drawn (#400).
    python tools/gevr_tnd_playtest.py <folder with GoldenEyeVR.exe> --rom ROM.z64 --tnd TND64.z64 [--keep]

Party's door list checks Bond's right hand through one of the hack's script hooks
(2B FE "8007A0B0+P00000870+E..."): with nothing drawn, his fists, the watch laser or
the phone, the bouncer lets him in; anything else sets stage flag 0x800, his cue to
fight. The port dropped every hook of the hack, so the flag was set at once and the
bouncer killed Bond from the start, in VR and flat (#400). This plays it: the
menus, the level hook (gevr_level.txt) to Party on Agent, then Bond stands still,
unarmed, for 70 seconds, and checks:
  a. the cartridge: Tomorrow Never Dies 64 is bound and Party's setup loads;
  b. the hook: the right-hand check runs (gevr_footsteps.c logs it);
  c. the bouncer: Bond's health stays full and he lives (the GEVR_TEST_TICKS
     "test-health:" line; with the hooks dropped he was shot within a minute);
  d. no crash.
The window stays hidden and muted, nothing goes online (127.0.0.1,
GEVR_TEST_LOOPBACK), and the run folder is made in a temp folder (kept with --keep
or on a failure).
"""
import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

EXE = 'GoldenEyeVR.exe' if os.name == 'nt' else 'GoldenEyeVR'   # the Linux build has no .exe
# the run folder's copy: GEVR_PLAYTEST_EXE names it otherwise (a kill-by-name cleanup elsewhere)
RUN_EXE = os.environ.get('GEVR_PLAYTEST_EXE') or EXE

# Each title START waits for its screen ("wait after menu=N", port/tests/test_boot_straight.py
# title_starts): the intros go by frames, and on a busy computer a press went to the one before.
# five STARTs past the intros to the mode select, where the level hook takes it to
# Party's briefing; STARTs into the mission, then nothing: Bond stands where he starts
SCRIPT = """0 axis leftx 0 1
4500 wait after menu=1 sched
6000 pad start 100
6500 wait after menu=2 sched
8000 pad start 100
8500 wait after menu=3 sched
10000 pad start 100
10500 wait after menu=4 sched
12000 pad start 100
12500 wait after menu=5 sched
14000 pad start 100
22000 pad start 100
26000 pad start 100
30000 pad start 100
100000 shot end
101000 quit
"""
PARTY = 34   # Party is the hack's mission 2, in GoldenEye's Facility slot (UsetuparkZ)


def log(msg):
    print(msg, flush=True)


def run(exe_dir, rom, tnd, folder, timeout):
    folder = Path(folder)
    if folder.exists():
        shutil.rmtree(folder)
    (folder / 'data').mkdir(parents=True)
    shutil.copy2(exe_dir / EXE, folder / RUN_EXE)
    for dll in exe_dir.glob('*.dll'):
        shutil.copy2(dll, folder / dll.name)
    shutil.copy2(rom, folder / 'data' / 'ge.z64')
    shutil.copy2(tnd, folder / 'data' / 'tnd64.z64')
    (folder / 'goldeneye.ini').write_text('[Video]\nDefaultWidth=1280\nDefaultHeight=720\nDefaultFullscreen=0\n')
    (folder / 'goldeneye-vr.ini').write_text('[VR]\nCampaign=2\n')   # 2: Tomorrow Never Dies
    (folder / 'gevr_level.txt').write_text(f'{PARTY} 0\n')
    (folder / 'script.txt').write_text(SCRIPT)
    env = dict(os.environ)
    for k in ('GEVR_FRIENDS_URL', 'GEVR_LOBBY_URL', 'GEVR_REPORTS_URL'):
        env[k] = 'http://127.0.0.1:9'
    env['GEVR_UPDATES_URL'] = 'http://127.0.0.1:9/u'
    env['GEVR_TEST_LOOPBACK'] = '1'
    env['GEVR_TEST_TICKS'] = '1'
    env['SDL_AUDIODRIVER'] = 'dummy'
    flags = subprocess.CREATE_NO_WINDOW if os.name == 'nt' else 0
    with open(folder / 'out.txt', 'wb') as out:
        p = subprocess.Popen([str(folder / RUN_EXE), '--portable', '--hidden', '--mute-audio', '--no-launcher',
                              '--input-script', 'script.txt'],
                             cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags)
        try:
            code = p.wait(timeout=timeout)
        except subprocess.TimeoutExpired:
            p.kill()
            code = 'timeout'
    return code


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('exe_dir')
    ap.add_argument('--rom', required=True, help='the retail GoldenEye cartridge')
    ap.add_argument('--tnd', required=True, help='Tomorrow Never Dies 64 Expanded 06-22')
    ap.add_argument('--keep', action='store_true')
    args = ap.parse_args()
    exe_dir = Path(args.exe_dir)
    if not (exe_dir / EXE).is_file():
        sys.exit(f'no {EXE} in {exe_dir}')
    work = Path(tempfile.mkdtemp(prefix='gevr-tnd-playtest-'))
    log(f'run folder in {work}')
    results = []

    def check(name, ok, detail=''):
        results.append(bool(ok))
        log(f'{"PASS" if ok else "FAIL"} {name}{": " + detail if detail else ""}')

    folder = work / 'party'
    code = run(exe_dir, args.rom, args.tnd, folder, 180)
    text = (folder / 'gevr.log').read_text(errors='replace') if (folder / 'gevr.log').is_file() else ''
    check('a. Tomorrow Never Dies 64 is bound', 'Tomorrow Never Dies 64 ready' in text)
    check('a. Party\'s setup loads', 'converted setup UsetuparkZ' in text)
    check('b. Party\'s right-hand check runs', 'footsteps: 2B FE 8007A0B0+P00000870+E' in text)
    start = text.find('converted setup UsetuparkZ')
    health = [m.group(1) for m in re.finditer(r'test-health: game \d+ p0 (\d+(?: dead)?)', text[start:])] if start >= 0 else []
    check('c. the bouncer stands by: Bond stays at full health, alive', health and all(h == '100' for h in health)
          and (folder / 'shots' / 'end.bmp').is_file(), f'health {health[:12]}')
    check('d. no crash', code == 0, f'exit {code}')
    ok = all(results)
    if ok and not args.keep:
        shutil.rmtree(work, ignore_errors=True)
    else:
        log(f'run folder kept: {work}')
    log('PASS: Party (#400)' if ok else 'FAIL: Party (#400)')
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
