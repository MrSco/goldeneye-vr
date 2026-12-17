"""Control's Boris and Natalya leave the level by script with Bodies stay on (#428).

A player's report: in Control, Boris did not disappear after he ran into the armory. Control's
lists end both story characters' exits with AI_RemoveMe (Boris: list 0x0412 sprints him to the
armory's pad 0xE5; Natalya: 0x0404 runs her to pad 0xE0). With Bodies stay on (solo only), the
body keeper treated that living exit like a death and kept him standing there for good.

This plays solo Control with BodiesStay=24. Bond walks up to Boris, who hands over the key and
surrenders (list 0x0411); Bond goes away, Boris sprints to the armory and must be removed.
Natalya's exit list is started as the level's own AI_SetChrAiList starts it (the
chrlist<chr>x<list> cheat; characters are found by the list each starts on), and the chrs cheat
checks that each one is removed. Needs a PC build
(GEVR_PC_BUILD) and the ROM (GEVR_GE_ROM). About a minute.
"""
import re
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from test_boot_straight import prepare
from test_split_playtest import find_build, find_rom

CONTROL = 23
CHR_RX = re.compile(r'cheathook: chrs: chr (-?\d+) body (\d+) list (0x\w+) \+(\d+) at (\S+) (\S+) (\S+) room -?\d+, '
                    r'(\w+), alpha (\d+), sees players \[[\d,]*\](, removed)?')


def log_text(folder):
    p = Path(folder) / 'gevr.log'
    for attempt in range(20):
        try:
            return p.read_text(errors='replace') if p.exists() else ''
        except PermissionError:
            time.sleep(0.1)
    return ''


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    folder = Path(tempfile.mkdtemp(prefix='gevr-control-exits-'))
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    cmd, env, flags = prepare(build, rom, folder, '5000 pad start 100\n6500 pad start 100\n150000 quit\n')
    cmd += ['--no-launcher', '--boot-stage', str(CONTROL)]
    with open(folder / 'goldeneye-vr.ini', 'a') as ini:
        ini.write('BodiesStay=24\n')
    cheat = folder / 'gevr_cheat.txt'
    game = subprocess.Popen(cmd, cwd=folder, env=env, stdout=open(folder / 'out.txt', 'wb'),
                            stderr=subprocess.STDOUT, creationflags=flags)

    def say(words, expect, secs=15):
        """cheat words; the log after them once expect shows (None after secs)"""
        while cheat.exists() and game.poll() is None:
            time.sleep(0.1)
        mark = len(log_text(folder))
        cheat.write_text(words)
        end = time.time() + secs
        while time.time() < end and game.poll() is None:
            text = log_text(folder)[mark:]
            if re.search(expect, text):
                return text
            time.sleep(0.2)
        return None

    def chrs():
        text = say('chrs', r'cheathook: chrs: \d+ \(\d+ slots free\)') or ''
        """{chrnum: dict(body, list, offset, pos, alive, alpha, removed)}; a kept body has given up its
        script ID (chr -1) once the original fade time is over: those get keys -1, -2, ..."""
        out = {}
        for m in CHR_RX.finditer(text):
            n = int(m.group(1))
            out[n if n >= 0 else -1 - sum(1 for k in out if k < 0)] = dict(
                body=int(m.group(2)), list=int(m.group(3), 16), offset=int(m.group(4)),
                pos=tuple(float(v) for v in m.groups()[4:7]), alive=m.group(8) == 'alive',
                alpha=int(m.group(9)), removed=bool(m.group(10)))
        return out

    def by_body(body):
        """the character with this body (Boris's and Natalya's are their own), found as chrs() lists it"""
        return next((c for c in chrs().values() if c['body'] == body), None)

    def warp(x, y, z, ang):
        mark = len(log_text(folder))
        (folder / 'gevr_warp.txt').write_text(f'at {x:.0f} {y:.0f} {z:.0f} {ang:.1f}')
        end = time.time() + 10
        while time.time() < end and game.poll() is None and not re.search(r'warphook: ', log_text(folder)[mark:]):
            time.sleep(0.2)

    def gone(chr, list, label, secs):
        say(f'chrlist{chr}x{list:x}', r'cheathook: chr \d+ runs list ')
        last, end = None, time.time() + secs
        while time.time() < end and game.poll() is None:
            time.sleep(1.0)
            last = by_body(start[chr]['body'])
            if last is None or last['removed']:
                break
        check(f'{label} leaves the level (AI_RemoveMe) with Bodies stay on', last is None or last['removed'],
              'gone' if last is None else 'removed' if last['removed'] else
              f'kept at {last["pos"]}, alpha {last["alpha"]}, {"alive" if last["alive"] else "dead"}, '
              f'list 0x{last["list"]:04x} +{last["offset"]}')

    try:
        end = time.time() + 60
        while time.time() < end and game.poll() is None and 'stage: loading: first frame waited' not in log_text(folder):
            time.sleep(0.5)
        time.sleep(10)   # past the intro (the script's START presses)
        say('invincible', r'cheathook: invincible')
        start = chrs()
        natalya = next((n for n, c in start.items() if c['list'] == 0x0401), None)
        boris = next((n for n, c in start.items() if c['list'] == 0x0411), None)
        check('Control: Natalya (list 0x0401) and Boris (list 0x0411) are there', natalya is not None and boris is not None,
              f'Natalya chr {natalya}, Boris chr {boris}')
        if natalya is not None and boris is not None:
            # Boris as the level plays him (list 0x0411): he sees Bond close by, hands over the
            # key, surrenders, and once off screen sprints to the armory (0x0412) to be removed
            bx, by, bz = start[boris]['pos']
            warp(bx, by + 50, bz - 200, 0)   # 2 m in front of him, facing him
            surrendered, end = None, time.time() + 40
            while time.time() < end and game.poll() is None and surrendered is None:
                time.sleep(1.0)
                b = chrs().get(boris)
                if b and (b['list'] != 0x0411 or b['offset'] > 125):
                    surrendered = b
            check('Boris hands over the key and surrenders to Bond (list 0x0411)', surrendered is not None,
                  f'list 0x{surrendered["list"]:04x} +{surrendered["offset"]}' if surrendered else 'he did not')
            nx, ny, nz = start[natalya]['pos']
            warp(nx - 117, 167, nz + 177, 180)   # far away: Boris is off screen and runs
            last, end = None, time.time() + 60
            while time.time() < end and game.poll() is None:
                time.sleep(1.0)
                last = by_body(start[boris]['body'])
                if last is None or last['removed']:
                    break
            check('Boris, at the armory, leaves the level (AI_RemoveMe) with Bodies stay on',
                  last is None or last['removed'],
                  'gone' if last is None else 'removed' if last['removed'] else
                  f'kept at {last["pos"]}, alpha {last["alpha"]}, {"alive" if last["alive"] else "dead"}, '
                  f'list 0x{last["list"]:04x} +{last["offset"]}')
            gone(natalya, 0x0404, 'Natalya, at her pad,', 20)
    finally:
        if game.poll() is None:
            game.kill()
        game.wait()
    print()
    print('FAIL' if failed else 'PASS', flush=True)
    if failed:
        print(f'logs kept in {folder}')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
