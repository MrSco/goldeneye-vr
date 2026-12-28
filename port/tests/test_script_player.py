"""The test scripts' player (port/pc/pc_testinput.c) keeps a script whole on a busy computer,
played on the hidden PC build:

  a. a shot and quit due together: the shot is written first (quit waits for a frame to
     write it; test_pause_face's options2 was lost when one slow frame ran both);
  b. two shots due together: both written (one is kept at a time: the second waits);
  c. "wait <text>": the script stops until the game logs it (menu 1, the intros' second,
     comes by itself about 4 s in), and the commands after it keep their spacing from it;
  d. no script presses the title's STARTs by time alone: each waits for its screen
     (test_boot_straight.title_starts; test_online_folder n failed so on the full suite,
     2026-12-18: the first intro still up at 6000 ms, every press a screen short);
  e. "packready": the script stops until the texture pack has the pictures drawn in place (at
     once with no pack; with the HD+AI pack not before it is switched on), as
     test_gadget_watch_play and test_watch_bezel_play wait before their shots of pack art;
  f. a press shorter than the frame it falls in still reaches the game: a key, a click and a pad's
     button, each with the game standing still ("stall") as soon as it has that frame's input
     (test_dam_boat_play's E was lost so in a 0.6 s frame on the full suite, 2026-12-27);
  g. commands after a stop of seconds keep their spacing: three clicks and three trigger pulls on
     Dam, each three after a 4 s stop, are six shots (the clock went on through a stop: the clicks
     then ran a frame apart, one long click; six tests failed so that day);
  h. a pad's press that begins and ends between two of the game's polls ("padtap"), as a quick tap in
     a stutter does on a real pad, is a press once: a button reaches the game, three pulls of the
     trigger on Dam are three shots, Back opens the panel and B, which the panel reads, closes it
     (input.c inputPadTap; only the keyboard's and the mouse's were kept until 2026-12-27).

Needs a PC build and the ROM for a to c and e to h, found as test_split_playtest.py finds them, and
the HD+AI pack (GEVR_HD_PACK) for e.
Nothing goes online (GEVR_TEST_LOOPBACK).
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

from test_boot_straight import prepare, run
from test_death_texture_memory import link, unlink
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

    # f. each press is over by the time the game asks for its pad
    presses = {'a key': 'key E 100', 'a click': 'click 100', "a pad's button": 'pad b 100'}
    code, log = run(build, rom, temp / 'stall', '1000 wait after menu=1 sched\n' + ''.join(
        f'{at} {press}\n{at} stall 600\n' for at, press in zip((2000, 4000, 6000), presses.values())) + '8000 quit\n')
    game = (temp / 'stall' / 'gevr.log').read_text(errors='replace') if (temp / 'stall' / 'gevr.log').exists() else ''
    parts = re.split(r'input script: \d+ ms: command 24\n', game)   # TI_STALL's number
    for name, part in zip(presses, parts[1:] + [''] * 3):
        check(f'f. {name} pressed for less than its frame reaches the game', 'input: pad0 buttons' in part, f'exit {code}')

    # g. (the flat game's own first weapon, a silenced PP7: a round a pull, seven in it)
    cmd, env, flags = prepare(build, rom, temp / 'stop', '0 axis leftx 0 1\n3000 wait intro-mode\n5000 pad start 100\n'
                              '8000 pad start 100\n8100 wait intro-mode: 0 -> 4\n9000 capture\n'
                              '12000 stall 4000\n12200 click 80\n12900 click 80\n13600 click 80\n16000 stall 4000\n'
                              '16200 axis righttrigger 1 80\n16900 axis righttrigger 1 80\n17600 axis righttrigger 1 80\n'
                              '19000 shot fired\n'
                              '19500 pad b 100\n'      # a full magazine again
                              '23000 padtap righttrigger\n24000 padtap righttrigger\n25000 padtap righttrigger\n'
                              '26000 padtap back\n28000 shot panel\n28500 padtap b\n30500 quit\n')
    with open(temp / 'stop' / 'out.txt', 'wb') as out:
        code = subprocess.run(cmd + ['--no-launcher', '--boot-stage', '33'], cwd=temp / 'stop', env=env, stdout=out,
                              stderr=subprocess.STDOUT, creationflags=flags, timeout=180).returncode
    game = (temp / 'stop' / 'gevr.log').read_text(errors='replace')
    parts = re.split(r'input script: \d+ ms: command 24\n', game)
    fires = 'trigger: hand 0 fires item'
    parts[-1], _, tapped = parts[-1].partition('wrote shots/fired.bmp')
    shots = [part.count(fires) for part in parts[1:]]
    check('g. three clicks after a 4 s stop are three shots, and three trigger pulls', shots == [3, 3],
          f'shots after each stop: {shots}; exit {code}')
    check('h. three pulls of the trigger between two polls are three shots', tapped.count(fires) == 3,
          f'{tapped.count(fires)} shots; exit {code}')
    # the mouse, taken for looking at 9 s, is the panel's while it is up
    mouse = re.findall(r'input: mouse (.*)', tapped)
    check('h. a tap of Back opens the panel, and one of B closes it', mouse == ["free: the panel's pointer", 'held for looking'],
          f'the mouse since: {mouse}')
    check('h. a button tapped between two polls reaches the game', 'input: pad0 buttons' in tapped)

    # e. packready: no pack, at once; the HD+AI pack chosen, not before it is switched on (its
    # index built) and its pictures are in, and the commands after it keep their spacing
    script = '1000 wait after menu=1 sched\n1100 packready\n1200 shot ready\n1700 quit\n'
    code, log = run(build, rom, temp / 'nopack', script)
    game = (temp / 'nopack' / 'gevr.log').read_text(errors='replace') if (temp / 'nopack' / 'gevr.log').exists() else ''
    ready = re.search(r"input script: (\d+) ms: waited (\d+) ms for the texture pack's pictures \(held (\d+) ms\)", game)
    check('e. packready, no pack: at once (no frame held)', ready is not None and int(ready.group(3)) == 0
          and (temp / 'nopack' / 'shots' / 'ready.bmp').exists(), f'{ready.group(0) if ready else "no packready logged"}; exit {code}')
    hd = os.environ.get('GEVR_HD_PACK')
    if not hd or not (Path(hd) / 'GOLDENEYE').is_dir():
        check('e. packready with the HD+AI pack', False, 'needs GEVR_HD_PACK (gevr_run_tests.py gives it)')
    else:
        at = temp / 'pack' / 'texture-packs' / 'ge007-hd-ai'
        link(hd, at)
        try:
            code, log = run(build, rom, temp / 'pack', script,
                            {'goldeneye-vr.ini': '[VR]\nFrameRate=60\nActiveTexturePack=ge007-hd-ai\n'})
        finally:
            unlink(at)   # first: a delete must never reach the pack
        game = (temp / 'pack' / 'gevr.log').read_text(errors='replace') if (temp / 'pack' / 'gevr.log').exists() else ''
        ready = re.search(r"input script: (\d+) ms: waited (\d+) ms for the texture pack's pictures \(held (\d+) ms\)", game)
        shot = re.search(r'input script: (\d+) ms: command 6', game)   # TI_SHOT's number
        on = game.find('texpack: switched on')
        check('e. packready with the HD+AI pack: after the pack is on, then the shot 100 ms on',
              ready is not None and 0 <= on < ready.start() and 'timed out' not in game
              and shot is not None and int(shot.group(1)) - int(ready.group(1)) >= 100
              and (temp / 'pack' / 'shots' / 'ready.bmp').exists(),
              f'{ready.group(0) if ready else "no packready logged"}; switched on {"before" if 0 <= on < (ready.start() if ready else -1) else "not before"}; exit {code}')
    if failed:
        print(f'FAIL: {", ".join(failed)} (logs in {temp})')
        return 1
    shutil.rmtree(temp, ignore_errors=True)
    print('PASS: the script player keeps shots, quits and waits whole')
    return 0


if __name__ == '__main__':
    sys.exit(main())
