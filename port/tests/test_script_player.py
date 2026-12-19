"""The test scripts' player (port/pc/pc_testinput.c) keeps a script whole on a busy computer,
played on the hidden PC build:

  a. a shot and quit due together: the shot is written first (quit waits for a frame to
     write it; test_pause_face's options2 was lost when one slow frame ran both);
  b. two shots due together: both written (one is kept at a time: the second waits);
  c. "wait <text>": the script stops until the game logs it (menu 1, the intros' second,
     comes by itself about 4 s in), and the commands after it keep their spacing from it;
  d. no script presses the title's STARTs by time alone: each waits for its screen
     (test_boot_straight.title_starts; test_online_folder n failed so on the full suite,
     2026-12-18: the first intro still up at 6000 ms, every press a screen short).

Needs a PC build and the ROM for a to c, found as test_split_playtest.py finds them.
Nothing goes online (GEVR_TEST_LOOPBACK).
"""
import re
import shutil
import sys
import tempfile
from pathlib import Path

from test_boot_straight import run
from test_split_playtest import find_build, find_rom

ROOT = Path(__file__).resolve().parents[2]


def unwaited_titles():
    """the scripts (port/tests, tools) that press the title's STARTs on the clock: 6000 and 8000
    ms, with no wait for the intros' screens (test_boot_straight.title_starts writes them)"""
    found = []
    for path in sorted(list((ROOT / 'port' / 'tests').glob('*.py')) + list((ROOT / 'tools').glob('*.py'))):
        if path.name == Path(__file__).name:
            continue
        text = path.read_text(encoding='utf-8', errors='replace')
        if re.search(r'\b6000 pad start\b', text) and re.search(r'\b8000 pad start\b', text) \
                and 'wait after menu=1 sched' not in text:
            found.append(path.relative_to(ROOT).as_posix())
    return found


def main():
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    bare = unwaited_titles()
    check('d. the title\'s STARTs wait for their screens', not bare, ', '.join(bare))
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    temp = Path(tempfile.mkdtemp(prefix='gevr-script-player-'))

    code, log = run(build, rom, temp / 'quit', '3000 shot last\n3000 quit\n')
    check('a. a shot and quit together: the shot written', (temp / 'quit' / 'shots' / 'last.bmp').exists()
          and 'input script: quit' in log, f'exit {code}')
    code, log = run(build, rom, temp / 'two', '3000 shot one\n3000 shot two\n3000 quit\n')
    check('b. two shots together: both written', all((temp / 'two' / 'shots' / f'{n}.bmp').exists() for n in ('one', 'two')),
          f'exit {code}')
    code, log = run(build, rom, temp / 'wait', '1000 wait after menu=1 sched\n1100 shot menu1\n1600 quit\n')
    game = (temp / 'wait' / 'gevr.log').read_text(errors='replace') if (temp / 'wait' / 'gevr.log').exists() else ''
    waited = re.search(r"input script: (\d+) ms: waited (\d+) ms for text 1's line 1", game)
    menu1 = game.find('after menu=1 sched')
    shot = re.search(r'input script: (\d+) ms: command 6', game)   # TI_SHOT's number
    check('c. wait: the script stopped until menu 1, then went on with its spacing',
          waited is not None and int(waited.group(2)) >= 1000 and 0 <= menu1 < game.find('input script: wrote shots/menu1.bmp')
          and shot is not None and int(shot.group(1)) - int(waited.group(1)) >= 100
          and 'timed out' not in game and game.count('after menu=1 sched') == 1,   # the game's line alone: the
          f'{waited.group(0) if waited else "no wait logged"}; exit {code}')         # player never echoes a text
    if failed:
        print(f'FAIL: {", ".join(failed)} (logs in {temp})')
        return 1
    shutil.rmtree(temp, ignore_errors=True)
    print('PASS: the script player keeps shots, quits and waits whole')
    return 0


if __name__ == '__main__':
    sys.exit(main())
