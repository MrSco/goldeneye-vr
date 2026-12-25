"""Boot into the game (docs/in-game-launcher.md), played on the hidden PC build.

  a. a ROM and nothing waiting: no launcher; the intros give way to the file
     select (menu 5) on START;
  b. no ROM: the launcher opens, its one screen (Add your ROM);
  c. a restart to the title (gevr_resume.txt, as leaving a mission writes it):
     straight in, and the file is used up;
  d. a join waiting (gevr_pending_join.txt, an invite or a link): no launcher,
     the game's online engine takes it (Multiplayer's Online folder open);
  e. a stale restart file (older than five minutes): ignored, straight in;
  f. Options on the file select (the pointer on it, a click) opens the panel;
  g. a restart to Options (Restart Game) comes back at the file select with
     Options open;
  h. what the launcher asked before the game is the game's now, in its panel
     at the title: a campaign that failed to load (gevr_campaign_failed.txt)
     opens the panel on its notice, B lets it go, and the file is used up;
  i. a solo briefing's START with Ghost race and Teleport movement on asks
     first ("This run won't count", the panel): B goes back to the briefing,
     the mission not started; a second START asks again; with Teleport off
     the same START starts the mission (menu 11) with nothing asked.
  j. a restart to Options > Mods' Base ROM (Change...): Add your ROM opens with the
     good ROM in it, as v0.5.34's ROM details' Change... did.
  k. the file select's line under the folders says what the game starts with (GE-X, the
     cheats), as v0.5.34's START summary did.
Needs a PC build and the ROM, found as test_split_playtest.py finds them;
without them it skips. Nothing goes online (127.0.0.1, GEVR_TEST_LOOPBACK).
"""
import os
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from test_split_playtest import find_build, find_rom

EXE = 'GoldenEyeVR.exe' if os.name == 'nt' else 'GoldenEyeVR'   # the Linux build has no .exe


def title_starts(presses=5):
    """The title's START presses, at 6000 ms and 2 s apart, each once its screen is up: menu 1
    for the first (the intros' second, which comes by itself), then 2, 3 and 4 (the intros),
    5 (the file select): five reach the mode select (menu 6). The intros go by frames and the
    script's clock is the wall's: on a busy computer (the full suite, 2026-12-18) menu 0 was still
    up at 6000 ms, the press went to it, and every later one landed a screen short, the file
    select where the mode select was meant (test_online_folder n: 'not hosting'). Each press now
    waits for its screen (pc_testinput.c "wait"; gevr_engine_shim.c logs every "menu-pump: after
    menu=N sched=..."), and keeps 1.5 s after it as before."""
    lines = []
    for k in range(presses):
        at = 6000 + 2000 * k
        lines += [f'{at - 1500} wait after menu={k + 1} sched', f'{at} pad start 100']
    return lines


TITLE = title_starts()   # the title to the mode select
TO_FILES = '\n'.join(TITLE + ['17000 quit']) + '\n'
QUICK = '4000 quit\n'
# the file select (menu 5), file 1 (A: the mode select), where gevr_level.txt jumps to
# Dam's briefing (menu 10); START there, B, START again, B
TO_BRIEFING = TITLE + ['16000 pad a 100']
UNRANKED = '\n'.join(TO_BRIEFING + ['21000 pad start 100', '23500 pad b 100', '25500 pad start 100',
                                    '28000 pad b 100', '30000 quit']) + '\n'
RANKED = '\n'.join(TO_BRIEFING + ['21000 pad start 100', '26000 quit']) + '\n'
INI_UNRANKED = '[VR]\nFrameRate=60\nGhostRace=1\nTeleport={}\n'
# the file select, then the pointer on Options (its top right, gevr_folder_option_OPTIONS_bound,
# in a 640x360 window's pillarboxed 4:3) and a click
TO_OPTIONS = '\n'.join(title_starts(4) + ['12500 wait after menu=5 sched', '15000 mouse 764 85', '15500 mouse 765 86', '16500 click 80', '18000 quit']) + '\n'


def prepare(build, rom, folder, script, files=None, env_extra=None):
    """a copy of the game in folder, set to play script: its command line, env and flags"""
    folder = Path(folder)
    (folder / 'data').mkdir(parents=True, exist_ok=True)   # a test's own data (a hack ROM) may be there
    for n in range(50):   # a second run in the folder: Windows may hold the first one's program a moment longer
        try:
            shutil.copy2(build / EXE, folder / EXE)
            break
        except PermissionError:
            if n == 49:
                raise
            time.sleep(0.2)
    for dll in build.glob('*.dll'):
        shutil.copy2(dll, folder / dll.name)
    if rom:
        shutil.copy2(rom, folder / 'data' / 'ge.z64')
    (folder / 'goldeneye.ini').write_text('[Video]\nDefaultWidth=640\nDefaultHeight=360\nDefaultFullscreen=0\n')
    (folder / 'goldeneye-vr.ini').write_text('[VR]\nFrameRate=60\n')
    (folder / 'script.txt').write_text(script)
    for name, text in (files or {}).items():
        (folder / name).write_bytes(text) if isinstance(text, bytes) else (folder / name).write_text(text)
    env = dict(os.environ, GEVR_TEST_LOOPBACK='1')
    for k in ('GEVR_FRIENDS_URL', 'GEVR_LOBBY_URL', 'GEVR_REPORTS_URL'):
        env[k] = 'http://127.0.0.1:9'
    env['GEVR_UPDATES_URL'] = 'http://127.0.0.1:9/u'
    env.update(env_extra or {})
    flags = subprocess.CREATE_NO_WINDOW if os.name == 'nt' else 0
    return [str(folder / EXE), '--portable', '--hidden', '--input-script', 'script.txt'], env, flags


def logs(folder):
    """vr_debug.txt, gevr.log and out.txt, in one"""
    text = ''
    for name in ('vr_debug.txt', 'gevr.log', 'out.txt'):
        p = Path(folder) / name
        # a restarting copy rotates gevr.log, and Windows refuses an open for that moment
        for attempt in range(20):
            try:
                text += p.read_text(errors='replace') if p.exists() else ''
                break
            except PermissionError:
                time.sleep(0.1)
    return text


def run(build, rom, folder, script, files=None, env_extra=None):
    cmd, env, flags = prepare(build, rom, folder, script, files, env_extra)
    with open(Path(folder) / 'out.txt', 'wb') as out:
        try:
            code = subprocess.run(cmd, cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags,
                                  timeout=120).returncode
        except subprocess.TimeoutExpired:
            code = 'timeout'
    return code, logs(folder)


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('SKIP: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 0
    temp = Path(tempfile.mkdtemp(prefix='gevr-boot-'))
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    now = int(time.time())
    code, log = run(build, rom, temp / 'straight', TO_FILES)
    check('a. a ROM: no launcher', 'launcher: not needed' in log and 'launcher: open' not in log, f'exit {code}')
    check('a. START reaches the file select', 'menu=5' in log)
    # what the game starts with, under the folders (v0.5.34's START summary): GE-X, and the gun size
    # with two ticked cheats (bits 0 and 2) as three
    code, log = run(build, rom, temp / 'summary', TO_FILES,
                    {'goldeneye-vr.ini': '[VR]\nFrameRate=60\nGexGuns=1\nGunSizeCheat=1\nCheats=5\n'})
    check('k. the file select says what the game starts with',
          'title: info line "Starts with: GE-X, 3 cheats"' in log, f'exit {code}')
    code, log = run(build, None, temp / 'norom', QUICK)
    check('b. no ROM: the launcher opens', 'launcher: open' in log and '(rom none)' in log, f'exit {code}')
    code, log = run(build, rom, temp / 'resume', QUICK, {'gevr_resume.txt': f'title {now}\n'})
    check('c. a restart to the title: straight in', 'launcher: not needed' in log and 'launcher: open' not in log
          and 'resume: restarted to title' in log)
    check('c. the restart file is used up', not (temp / 'resume' / 'gevr_resume.txt').exists())
    # Options > Mods' Base ROM, Change...: the restart opens Add your ROM though the ROM is good
    code, log = run(build, rom, temp / 'baserom', QUICK, {'gevr_resume.txt': f'rom {now}\n'})
    check('j. a restart to Base ROM: Add your ROM opens, the ROM in it', 'resume: restarted to rom' in log
          and 'launcher: open' in log and '(rom none)' not in log and 'launcher: not needed' not in log, f'exit {code}')
    code, log = run(build, rom, temp / 'join', QUICK, {'gevr_pending_join.txt': f'ABCD2345 {now}\n'})
    check('d. a join waiting: the game takes it, in the Online folder',
          'launcher: open' not in log and 'friends: joining lobby ABCD2345' in log and 'online: folder open' in log
          and 'after menu=14' in log)
    code, log = run(build, rom, temp / 'stale', QUICK, {'gevr_resume.txt': f'options {now - 3600}\n'})
    check('e. a stale restart file is ignored', 'launcher: not needed' in log and 'launcher: open' not in log)
    code, log = run(build, rom, temp / 'options', TO_OPTIONS)
    check('f. Options on the file select opens the panel', 'panel: open (Options)' in log, f'exit {code}')
    code, log = run(build, rom, temp / 'restart', '6000 quit\n', {'gevr_resume.txt': f'options {now}\n'})
    check('g. a restart to Options: the file select, Options open',
          'resume: restarted to options' in log and 'panel: open (Options)' in log and 'menu=5' in log
          and 'launcher: open' not in log)
    # where gevr_romload.c writes it: the base folder (fsFileOpenWrite; the run folder here)
    code, log = run(build, rom, temp / 'failed', '7000 pad b 100\n9000 quit\n',
                    {'gevr_campaign_failed.txt': 'Goldfinger 64 would not load: its ROM is damaged.'})
    check('h. a failed campaign: the panel opens on its notice at the title',
          'notice: the campaign failed' in log and 'panel: open (Options)' in log and 'launcher: open' not in log, f'exit {code}')
    check('h. B lets it go, the file used up', 'notice: closed' in log
          and not (temp / 'failed' / 'gevr_campaign_failed.txt').exists())
    code, log = run(build, rom, temp / 'unranked', UNRANKED, {'goldeneye-vr.ini': INI_UNRANKED.format(1),
                                                              'gevr_level.txt': 'dam 0\n'})
    asked = log.count('notice: this run won\'t count')
    check('i. at the briefing: the levelhook took it there', 'levelhook: dam' in log, f'exit {code}')
    check('i. START with an unranked rule on asks first, in the panel', asked >= 1 and 'panel: open' in log, f'{asked} asked')
    check('i. B goes back: the mission not started, a second START asks again',
          asked == 2 and log.count('notice: closed') == 2 and 'after menu=11' not in log)
    code, log = run(build, rom, temp / 'ranked', RANKED, {'goldeneye-vr.ini': INI_UNRANKED.format(0),
                                                          'gevr_level.txt': 'dam 0\n'})
    check('i. the original rules: START starts the mission, nothing asked',
          'levelhook: dam' in log and 'notice:' not in log and 'after menu=11' in log, f'exit {code}')
    if failed:
        print(f'run folders kept: {temp}')
    else:
        shutil.rmtree(temp, ignore_errors=True)
    print('FAIL' if failed else 'PASS: the game boots straight in, and the launcher opens only when something needs it')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
