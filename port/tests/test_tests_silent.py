"""The tests make no sound (owner, 2026-12-04: "update all the tests to run muted also
in addition to hidden... I'm trying to use my computer and get blasted with multiple
game sounds"):

  a. a scripted run (--input-script, as every test's copy is) plays on SDL's dummy
     audio driver by itself (port/src/main.c): the hidden PC build, started with no
     SDL_AUDIODRIVER at all, logs "audio: dummy at ..." (port/src/audio.c);
  b. every game copy a test or test tool starts ('--portable' on its command line)
     is a scripted run: the same statement has --input-script;
  c. every browser a test tool starts (puppeteer's launch) has --mute-audio;
  d. the test runner (tools/gevr_run_tests.py) gives every test SDL_AUDIODRIVER=dummy,
     for anything started some other way.

Needs a PC build and the ROM, found as test_split_playtest.py finds them.
"""
import re
import subprocess
import sys
import tempfile
from pathlib import Path

from test_boot_straight import logs, prepare
from test_split_playtest import find_build, find_rom

ROOT = Path(__file__).resolve().parents[2]


def statements(text, needle):
    """each statement holding needle: from its line to where its brackets close"""
    out = []
    for m in re.finditer(re.escape(needle), text):
        start = text.rfind('\n', 0, m.start()) + 1
        depth, i = 0, start
        while i < len(text):
            c = text[i]
            depth += c in '([{'
            depth -= c in ')]}'
            if c == '\n' and depth <= 0 and i > m.end():
                break
            i += 1
        out.append(text[start:i])
    return out


def main():
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    sources = [p for d in ('port/tests', 'tools') for p in (ROOT / d).rglob('*.py')
               if 'node_modules' not in p.parts and p.name != Path(__file__).name]
    loud = []
    for p in sources:
        text = p.read_text(errors='replace')
        for needle in ("'--portable'", '"--portable"'):
            loud += [f'{p.relative_to(ROOT)}' for s in statements(text, needle) if 'input-script' not in s]
    check('b. every game copy a test starts is a scripted run', not loud, f'{loud}')

    scripts = [p for p in (ROOT / 'tools').rglob('*') if p.suffix in ('.js', '.mjs', '.cjs')
               and 'node_modules' not in p.parts]
    launches, unmuted = 0, []
    for p in scripts:
        for s in statements(p.read_text(errors='replace'), '.launch('):
            launches += 1
            if '--mute-audio' not in s:
                unmuted.append(str(p.relative_to(ROOT)))
    check('c. every browser a test starts is muted', launches > 0 and not unmuted, f'{launches} launches, {unmuted}')

    runner = (ROOT / 'tools' / 'gevr_run_tests.py').read_text()
    check('d. the runner gives every test the dummy audio driver', 'SDL_AUDIODRIVER' in runner)

    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    folder = Path(tempfile.mkdtemp(prefix='gevr-silent-')) / 'copy'
    cmd, env, flags = prepare(build, rom, folder, '6000 quit\n')
    env.pop('SDL_AUDIODRIVER', None)   # the game's own default, not the runner's
    with open(folder / 'out.txt', 'wb') as out:
        try:
            subprocess.run(cmd, cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags,
                           timeout=120)
        except subprocess.TimeoutExpired:
            pass
    drivers = re.findall(r'audio: (\S+) at \d+ Hz', logs(folder))
    check('a. a scripted run plays on the dummy audio driver by itself', drivers and set(drivers) == {'dummy'},
          f'{drivers}; log in {folder}')
    print('PASS' if not failed else f'FAIL: {", ".join(failed)}')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
