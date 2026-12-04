"""A bots match's deaths, played: the renderer's texture cache stays put (reports #56).

A Quest 2 crashed ten minutes into a bots match with the XBLA look and an HD pack: each
of the player's deaths left about 120 uploads of the blood mask in fast3d's texture
cache (a fresh buffer of per-frame memory at every step of its run, an HD upload each),
and the headset's graphics memory ran out. test_frame_texture_cache.py checks the
mechanism; this plays it: Practice against seven bots on the reporter's stage with
their Power Weapons, the player standing still until killed several times, on a hidden,
muted PC copy with the XBLA files and the HD pack.

  a. the player died at least three times, and the blood ran each time
  b. the texture cache stays put across deaths: before the fix each one added ~123
     entries (337 -> 1688 on the headset; 404 -> 868 in five minutes on a PC)

Needs a PC build (GEVR_PC_BUILD, tools/build_pc.py's default, or build/pc-*), the retail
ROM (GEVR_GE_ROM), the extracted XBLA files (GEVR_BEAN_FILES) and the HD pack
(GEVR_HD_PACK, a GoldenEye-007-HD checkout); gevr_run_tests.py gives them all.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_boot_straight import prepare  # noqa: E402
from test_online_folder import FIRST, TO_MULTIPLAYER, script  # noqa: E402
from test_split_playtest import find_build, find_rom  # noqa: E402

SECONDS = 480   # at most; the run ends once DEATHS are in (about 2.5 minutes alone)
DEATHS = 4
PLAY = TO_MULTIPLAYER + [f'18500 mouse 290 {FIRST["practice"]}', f'18800 mouse 291 {FIRST["practice"] + 1}',
                         '19500 pad a 100', '22500 pad start 100', f'{SECONDS * 1000} quit']
# the reporter's match (reports #56): Power Weapons, seven bots, Complex
INI = ('[VR]\nFrameRate=60\nXblaVisualsMode=1\nActiveTexturePack=ge007-bean\n'
       'MpScenario=0\nMpBotCount=7\nMpBotDifficulty=2\nMpBotMode=2\nMpStage=31\nMpLength=0\n'
       'MpWeaponSet=4\nMpHealth=5\nMpDual=2\nMpLoadouts=1\nMpFunFlags=64\nMpChr=20\n')
STAMP = r'(\d\d):(\d\d):(\d\d) '


def link(target, at):
    at.parent.mkdir(parents=True, exist_ok=True)
    if os.name == 'nt':
        subprocess.run(['cmd', '/c', 'mklink', '/J', str(at), str(Path(target).resolve())], check=True,
                       stdout=subprocess.DEVNULL)
    else:
        os.symlink(Path(target).resolve(), at)


def unlink(at):
    """the link only, never what it points at"""
    if os.path.lexists(at) or at.is_dir():
        if os.name == 'nt':
            subprocess.run(['cmd', '/c', 'rmdir', str(at)], check=True)
        else:
            os.unlink(at)


def seconds(m):
    return int(m.group(1)) * 3600 + int(m.group(2)) * 60 + int(m.group(3))


def main():
    build, rom = find_build(), find_rom()
    bean, hd = os.environ.get('GEVR_BEAN_FILES'), os.environ.get('GEVR_HD_PACK')
    if not build or not rom or not bean or not hd or not (Path(bean) / 'original').is_dir() \
            or not (Path(hd) / 'GOLDENEYE').is_dir():
        print('SKIP: needs a PC build, the ROM, the XBLA files and the HD pack '
              '(GEVR_PC_BUILD, GEVR_GE_ROM, GEVR_BEAN_FILES, GEVR_HD_PACK)')
        return 0
    folder = Path(tempfile.mkdtemp(prefix='gevr-death-tex-'))
    links = [folder / 'texture-packs' / 'ge007-bean' / 'files', folder / 'texture-packs' / 'ge007-hd']
    try:
        cmd, env, flags = prepare(build, rom, folder, script(PLAY), {'goldeneye-vr.ini': INI})
        link(bean, links[0])
        link(hd, links[1])
        with open(folder / 'out.txt', 'wb') as out:
            p = subprocess.Popen(cmd, cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags)
            # played until the deaths are in (a loaded machine plays slower than a fixed time
            # allows): DEATHS of the player and the last one's blood run, or the script's quit
            start, last = time.time(), None
            while p.poll() is None and time.time() - start < SECONDS + 90:
                time.sleep(2)
                try:   # gevr.log alone: logs() adds out.txt, the same lines again
                    died = len(re.findall(r'killed player 0:', (folder / 'gevr.log').read_text(errors='replace')))
                except OSError:
                    died = 0
                if died >= DEATHS and last is None:
                    last = time.time()
                if last is not None and time.time() - last > 16:
                    break
            if p.poll() is None:
                p.kill()
                p.wait()
        log = (folder / 'gevr.log').read_text(errors='replace')   # not logs(): out.txt repeats its lines
    finally:
        for at in links:   # first, always: a delete must never reach the XBLA files or the pack
            unlink(at)
    result = verdict(log)
    if result:
        # kept for a look, its links already gone: which pack folder the game chose and why
        print(f'run folder kept: {folder}')
        for line in log.splitlines():
            if re.search(r'texpack:|launcher:|ActiveTexturePack|gevr bean: (enabled|available|missing)', line):
                print('  ' + line[:200])
    else:
        shutil.rmtree(folder, ignore_errors=True)
    return result


def verdict(log):
    """the checks on the run's gevr.log: 0 when they pass"""
    deaths = [seconds(m) for m in re.finditer(STAMP + r'net: kill: player \d+ killed player 0:', log)]
    bloods = len(re.findall(r'blood: arg=1 offset=\d+/\d+ finished=1', log))
    cache = [(seconds(m), int(m.group(4))) for m in re.finditer(STAMP + r'texcache: (\d+) entries', log)]
    fails = 0

    def check(name, ok, detail):
        nonlocal fails
        print(f'{"PASS" if ok else "FAIL"} {name}: {detail}')
        fails += not ok

    check('a. deaths', len(deaths) >= 3 and bloods >= 3, f'{len(deaths)} deaths of the player, {bloods} blood runs finished')
    # each death after the first (the first meets the blood mask's HD image for the first time):
    # the cache's entries before it, and the most in the 15 s after
    grew = []
    for t in deaths[1:]:
        before = [n for (s, n) in cache if s < t]
        after = [n for (s, n) in cache if t <= s <= t + 15]
        if before and after:
            grew.append(max(after) - before[-1])
    # texcache lines come only with a pack on (gfx_pc.cpp gevr_texpack_frame)
    pack = 'on' if 'texpack: switched on' in log else 'never switched on'
    check('b. cache across deaths', len(grew) >= 2 and max(grew) < 40,
          f'entries added per death {grew} (before the fix ~123 each); entries {[n for (_, n) in cache][-1:] or "none"}, '
          f'{len(cache)} texcache lines, pack {pack}')
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
