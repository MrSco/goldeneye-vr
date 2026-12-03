"""Online spectating, played: two hidden copies of the PC game on this computer.

    python tools/gevr_spectate_playtest.py <folder with GoldenEyeVR.exe> [--rom ROM.z64] [--keep]

Copy A hosts a deathmatch with bots (the Host button, through the gevr_net.txt
test hook) and starts it from the pre-match lobby; copy B joins it to watch
("spectate 127.0.0.1"). Then it checks what each would have sat through:

  a. B watches the match;
  b. B loaded the match's stage once before it watched: one front-load, and at
     most one "stage: switching to", the match's (owner, 2026-12-02: three
     loading screens on a Quest spectating a match; the same stage was loaded
     twice over, boss.c gevrBootStageOnce). The game boots to its title and
     joins from there (docs/in-game-launcher.md): one switch, to the map;
  c. A loaded the lobby once: between hosting and the lobby's START, one switch
     (the title stage, the pre-match lobby's), not the same stage twice;
  d. both copies still running.

The windows stay hidden (--hidden) and nothing goes online (the services' URLs
point at 127.0.0.1:9; GEVR_TEST_LOOPBACK=1 keeps every socket on 127.0.0.1, so
no firewall prompt). The run folders are made in a temp folder, kept with
--keep or on a failure. Exit code 1 when a check fails.
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
EXE = 'GoldenEyeVR.exe'
RUN_EXE = os.environ.get('GEVR_PLAYTEST_EXE') or EXE

# the host's lobby START button, from the script hook (as tools/gevr_coop_playtest.py drives a copy)
HOST_SCRIPT = '0 axis leftx 0 1\n14000 point 208 893\n14200 click 80\n'


def default_rom():
    """The main checkout keeps the ROM at its root; a worktree finds it through git."""
    roots = [ROOT]
    try:
        common = subprocess.run(['git', 'rev-parse', '--git-common-dir'], cwd=ROOT, capture_output=True,
                                text=True).stdout.strip()
        if common:
            roots.append((ROOT / common).resolve().parent)
    except OSError:
        pass
    for r in roots:
        if (r / '007 - GoldenEye.z64').is_file():
            return str(r / '007 - GoldenEye.z64')
    return None


def log(msg):
    print(msg, flush=True)


class Copy:
    def __init__(self, name, folder):
        self.name, self.folder, self.proc = name, folder, None

    def start(self, env):
        out = open(self.folder / 'out.txt', 'wb')
        self.proc = subprocess.Popen([str(self.folder / RUN_EXE), '--portable', '--hidden', '--input-script', 'script.txt'],
                                     cwd=self.folder, env=env, stdout=out, stderr=subprocess.STDOUT,
                                     creationflags=getattr(subprocess, 'CREATE_NO_WINDOW', 0))

    def alive(self):
        return self.proc is not None and self.proc.poll() is None

    def lines(self):
        p = self.folder / 'gevr.log'
        return p.read_text(encoding='utf-8', errors='replace').splitlines() if p.exists() else []

    def has(self, text):
        return any(text in l for l in self.lines())

    def hook(self, filename, text):
        (self.folder / filename).write_text(text)

    def stop(self):
        if self.alive():
            self.proc.kill()
            self.proc.wait(10)


def wait(cond, secs, copies):
    end = time.time() + secs
    while time.time() < end:
        if cond():
            return True
        if not all(c.alive() for c in copies):
            return False
        time.sleep(0.5)
    return False


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('exe_dir', help='the folder with GoldenEyeVR.exe and its DLLs (a build folder)')
    ap.add_argument('--rom', default=os.environ.get('GEVR_GE_ROM') or default_rom(),
                    help='the GoldenEye ROM (default: the main checkout\'s "007 - GoldenEye.z64")')
    ap.add_argument('--keep', action='store_true', help='keep the run folders (always kept on a failure)')
    ap.add_argument('--work', help='make the run folders here instead of a new temp folder')
    args = ap.parse_args()

    exe_dir = Path(args.exe_dir)
    if not (exe_dir / EXE).is_file():
        sys.exit(f'no {EXE} in {exe_dir}')
    if not args.rom or not Path(args.rom).is_file():
        sys.exit(f'no ROM at {args.rom}')
    work = Path(args.work) if args.work else Path(tempfile.mkdtemp(prefix='gevr-spectate-playtest-'))

    copies = []
    for name, player, script in (('host', 'Host Agent', HOST_SCRIPT), ('spec', 'Spec Agent', '0 axis leftx 0 1\n')):
        d = work / name
        if d.exists():
            shutil.rmtree(d)
        (d / 'data').mkdir(parents=True)
        shutil.copy2(exe_dir / EXE, d / RUN_EXE)
        for dll in exe_dir.glob('*.dll'):
            shutil.copy2(dll, d / dll.name)
        shutil.copy2(args.rom, d / 'data' / 'ge.z64')
        # MpBotMode=2: bots fill the match, so there is a match to watch
        (d / 'goldeneye-vr.ini').write_text(f'[VR]\nFrameRate=60\nMpMode=0\nPlayerName={player}\nMpBotMode=2\n')
        (d / 'script.txt').write_text(script)
        copies.append(Copy(name, d))
    host, spec = copies
    log(f'run folders in {work}')

    env = dict(os.environ)
    for k in ('GEVR_FRIENDS_URL', 'GEVR_LOBBY_URL', 'GEVR_REPORTS_URL'):
        env[k] = 'http://127.0.0.1:9'
    env['GEVR_UPDATES_URL'] = 'http://127.0.0.1:9/u'
    env['GEVR_TEST_LOOPBACK'] = '1'

    results = []

    def check(name, ok, detail=''):
        results.append((name, ok, detail))
        log(f'  {"PASS" if ok else "FAIL"}  {name}{"  (" + detail + ")" if detail else ""}')

    try:
        host.start(env)
        wait(lambda: host.has('vr: session driven'), 90, [host])
        time.sleep(3)
        host.hook('gevr_net.txt', 'host deathmatch\n')
        launched = wait(lambda: host.has('Match launched'), 90, [host])
        in_match = launched and wait(lambda: any('stage: switching to' in l and 'switching to 90' not in l
                                                 for l in host.lines()), 90, [host])
        check('the host launches a deathmatch and starts it', in_match)
        if in_match:
            time.sleep(6)
            spec.start(env)
            wait(lambda: spec.has('vr: session driven'), 90, [host, spec])
            time.sleep(3)
            spec.hook('gevr_net.txt', 'spectate 127.0.0.1\n')
            watching = wait(lambda: spec.has('spectator: watching'), 90, [host, spec])
            check('a. the spectator watches the match', watching)
            time.sleep(3)

            lines = spec.lines()
            upto = next((i for i, l in enumerate(lines) if 'spectator: watching' in l), len(lines))
            loads = [l for l in lines[:upto] if 'stage: front-load' in l]
            switches = [re.search(r'stage: switching to (\d+)', l).group(1) for l in lines[:upto] if 'stage: switching to' in l]
            check('b. the spectator loads the match stage once before watching',
                  len(loads) == 1 and len(switches) <= 1 and '90' not in switches,
                  f'{len(loads)} front-loads, switches before watching: {", ".join(switches) or "none"}')

            lines = host.lines()
            hosted = next((i for i, l in enumerate(lines) if 'Match launched' in l), len(lines))
            started = next((i for i, l in enumerate(lines) if "the lobby's START" in l), len(lines))
            switches = [re.search(r'stage: switching to (\d+)', l).group(1) for l in lines[hosted:started]
                        if 'stage: switching to' in l]
            check('c. the host loads the lobby once',
                  switches == ['90'], f'switches between hosting and START: {", ".join(switches) or "none"}')
        check('d. both copies still running', host.alive() and (spec.alive() or not in_match))
    finally:
        for c in copies:
            c.stop()

    failed = [r for r in results if not r[1]]
    if failed or args.keep:
        log(f'run folders kept in {work}')
    else:
        shutil.rmtree(work, ignore_errors=True)
    log(f'{len(results) - len(failed)} of {len(results)} checks passed')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
