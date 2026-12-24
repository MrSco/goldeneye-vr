"""The file select keeps the cartridge's attract loop for an idle player only, and the menus' music
loops for as long as a player stays in a menu, in every art set (a Bean player, 2026-12-19: "Menu
music on new bean game menu does not loop properly. Once the track is done it skips to the music
that plays when the console is first turned on").

The folders' theme (M_FOLDERS, sequence 23) is a 31-second loop. The cartridge's file select goes
back to the legal screen after 30 seconds with no press or stick (front.c, interface_menu05_
fileselect), and the intros that follow play the title's theme (M_INTRO) at the gun barrel: the
theme seemed to end and give way to the boot music. The owner keeps the attract loop (2026-12-19),
but a player using the menu by pointer must never get it: the laser, a VR controller's buttons and
movement, the mouse, the keys and touch count as a press (front.c gevrMenuActivity).

Hidden, muted PC copies, each once with the cartridge's art and once with Bean's. music.c logs each
sequence a music player starts ("music: track 1 plays N") and each pass it loops or its end (cseq.c,
gevrMusicSeqLooped); the game logs its menu at least once a second ("menu-pump: after menu=N").

  idle    title -> file select, then nothing for 45 s.
  active  title -> file select, then the free mouse moves every 4 s for 40 s and a finger drags
          every 4 s for 38 s (pc_testinput.c "mouse", "touch"): 78 s at the file select, past the
          30 s timeout twice over, with no press and no stick. Each source alone holds the
          menu past 30 s.
  menus   title -> file select, A at once -> the mode select for 45 s -> A -> the mission select
          for 35 s, no input (the theme's first pass is ~38 s, then ~30 s a pass: one in each).
  options title -> file select, the pointer on its Options and A: the in-game panel open over the
          file select for 45 s, no input.

For each art set:

  a. Bean really is on (Bean's runs) or off (the cartridge's);
  b. idle: the file select starts the folders' theme and goes to the legal screen (menu 0) 27 to
     45 s after it came up, as the cartridge's 30 s;
  c. active: the menu stays the file select (menu 5) to the end; the theme loops at least twice
     and never ends, and track 1 starts nothing after it;
  d. menus: the menus go 5 -> 6 -> 7 only; the theme loops in each of the mode and mission selects
     and never ends, and track 1 starts nothing after the file select's theme;
  e. options: the panel opens, and the file select waits under it: the menu stays 5, its theme
     loops and never ends, and track 1 starts nothing after it.

On the cartridge's timeout alone (the pointer and touch not counted, the panel not waited for) c
and e fail in both art sets: the menus go 5, 0, 1, ... and track 1 plays the intros' music.

Needs a PC build (GEVR_PC_BUILD, tools/build_pc.py's default, or build/pc-*), the retail ROM
(GEVR_GE_ROM) and the extracted XBLA files (GEVR_BEAN_FILES); gevr_run_tests.py gives them.
"""
import re
import shutil
import subprocess
import sys
import tempfile
import threading
from datetime import datetime
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_boot_straight import logs, prepare, title_starts  # noqa: E402
from test_death_texture_memory import link, unlink  # noqa: E402
from test_oddjob_hats_play import bean_files  # noqa: E402
from test_split_playtest import find_build, find_rom  # noqa: E402

M_FOLDERS = 23
LEGAL, FILES, MODES, MISSIONS = 0, 5, 6, 7
SWITCH = 23            # MENU_SWITCH_SCREENS, between any two
AT_FILES = '12500 wait after menu=5 sched'


def active_script():
    """the mouse from 13 s to 53 s, a finger from 57 s to 91 s, all away from the folders' bottom icons"""
    lines = title_starts(4) + [AT_FILES]
    for k, at in enumerate(range(13000, 53001, 4000)):
        lines.append(f'{at} mouse {300 + 40 * (k % 2)} {350 + 20 * (k % 3)}')
    for k, at in enumerate(range(57000, 91001, 4000)):
        x = 250 + 20 * (k % 3)
        lines += [f'{at} touch down {x} 300', f'{at + 150} touch move {x + 60} 320',
                  f'{at + 300} touch move {x + 120} 340', f'{at + 450} touch up']
    return lines + ['91500 quit']


def options_script(bean):
    """the file select's Options (front.c GEVR_OPTIONS_X/Y, its top right) under the free mouse: the
    4:3 screen pillarboxed in the 640x360 window, or Bean's stretched across it"""
    x = 841 if bean else 756
    return title_starts(4) + [AT_FILES, f'13500 mouse {x} 85', f'13800 mouse {x + 1} 86', '14500 pad a 100',
                              '60000 quit']


SCRIPTS = {
    'idle': lambda bean: title_starts(4) + [AT_FILES, '57500 quit'],
    'active': lambda bean: active_script(),
    'menus': lambda bean: title_starts(4) + [AT_FILES, '13500 pad a 100', '15000 wait after menu=6 sched',
                                             '60000 pad a 100', '61500 wait after menu=7 sched', '96500 quit'],
    'options': options_script,
}

STAMP = re.compile(r'^(\d{4}-\d\d-\d\d \d\d:\d\d:\d\d) ')
MENU = re.compile(r'menu-pump: after menu=(-?\d+)')
PLAYS = re.compile(r'music: track 1 plays (-?\d+)')
LOOPS = re.compile(r"music: track 1's sequence (-?\d+) loops")
ENDS = re.compile(r"music: track 1's sequence (-?\d+) ends")


def play(build, rom, xbla, bean, kind, out):
    folder = Path(tempfile.mkdtemp(prefix=f'gevr-menu-music-{kind}-'))
    at = folder / 'texture-packs' / 'ge007-bean' / 'files'
    ini = '[VR]\nFrameRate=60\n' + ('XblaVisualsMode=1\nActiveTexturePack=ge007-bean\n' if bean
                                    else 'XblaVisualsMode=0\n')
    try:
        cmd, env, flags = prepare(build, rom, folder, '\n'.join(SCRIPTS[kind](bean)) + '\n', {'goldeneye-vr.ini': ini})
        env['SDL_AUDIODRIVER'] = 'dummy'
        if bean:
            link(xbla, at)
        with open(folder / 'out.txt', 'wb') as f:
            try:
                subprocess.run(cmd, cwd=folder, env=env, stdout=f, stderr=subprocess.STDOUT, creationflags=flags,
                               timeout=300)
            except subprocess.TimeoutExpired:
                pass
    finally:
        if bean:
            unlink(at)   # first, always: a delete must never reach the XBLA files
    out[(bean, kind)] = (folder, (folder / 'gevr.log').read_text(errors='replace') if (folder / 'gevr.log').is_file()
                         else logs(folder))


def walk(log):
    """from the file select on: the menus in order (with the time each first came), track 1's starts
    after it, its loop passes in each menu, its ends; and whether the file select started the theme"""
    menu, at_files, seen, plays_after = None, False, [], []
    loops, ends, files_theme = {}, [], False
    for line in log.splitlines():
        stamp = STAMP.match(line)
        when = datetime.strptime(stamp.group(1), '%Y-%m-%d %H:%M:%S') if stamp else None
        m = MENU.search(line)
        if m:
            menu = int(m.group(1))
            if menu == FILES:
                at_files = True
            if at_files and menu != SWITCH and (not seen or seen[-1][0] != menu):
                seen.append((menu, when))
            continue
        m = PLAYS.search(line)
        if m:
            track = int(m.group(1))
            if at_files:
                plays_after.append(track)
            elif track == M_FOLDERS:
                files_theme = True   # init_menu05 starts it as the menu comes up, before "after menu=5"
            continue
        m = LOOPS.search(line)
        if m and at_files and int(m.group(1)) == M_FOLDERS:
            loops[menu] = loops.get(menu, 0) + 1
        m = ENDS.search(line)
        if m:
            ends.append(int(m.group(1)))
    return seen, plays_after, loops, ends, files_theme


def judge(out, bean, check):
    name = "Bean's" if bean else "the cartridge's"
    for kind in SCRIPTS:
        log = out[(bean, kind)][1]
        check(f'a. {name} {kind}: Bean is {"on" if bean else "off"}',
              (f'Bean {int(bean)})' in log) and (('gevr bean images:' in log) == bean))

    seen, plays, loops, ends, theme = walk(out[(bean, 'idle')][1])
    menus = [m for m, _ in seen]
    took = None
    if len(seen) >= 2 and menus[:2] == [FILES, LEGAL] and seen[0][1] and seen[1][1]:
        took = (seen[1][1] - seen[0][1]).total_seconds()
    check(f'b. {name} idle: the file select plays the folders\' theme, then the legal screen after ~30 s',
          theme and took is not None and 27 <= took <= 45,
          f'menus {menus[:4]}, after {took} s; track 1 after the file select: {plays}')

    seen, plays, loops, ends, theme = walk(out[(bean, 'active')][1])
    menus = [m for m, _ in seen]
    check(f'c. {name} active: pointer and touch keep the file select past 70 s, its theme looping',
          theme and menus == [FILES] and not plays and loops.get(FILES, 0) >= 2 and not ends,
          f'menus {menus}, track 1 after it {plays}, passes {loops}, ends {ends}')

    seen, plays, loops, ends, theme = walk(out[(bean, 'menus')][1])
    menus = [m for m, _ in seen]
    check(f'd. {name} menus: 5 -> 6 -> 7, the theme looping in each, nothing else on track 1',
          theme and menus == [FILES, MODES, MISSIONS] and not plays and loops.get(MODES, 0) >= 1
          and loops.get(MISSIONS, 0) >= 1 and not ends,
          f'menus {menus}, track 1 after it {plays}, passes {loops}, ends {ends}')

    log = out[(bean, 'options')][1]
    seen, plays, loops, ends, theme = walk(log)
    menus = [m for m, _ in seen]
    check(f'e. {name} options: the file select waits under the open Options panel, its theme looping',
          'panel: open (Options)' in log and theme and menus == [FILES] and not plays
          and loops.get(FILES, 0) >= 1 and not ends,
          f'panel {"open" if "panel: open (Options)" in log else "not opened"}, menus {menus}, '
          f'track 1 after it {plays}, passes {loops}, ends {ends}')


def main():
    build, rom, xbla = find_build(), find_rom(), bean_files()
    if not build or not rom or not xbla:
        print('FAIL: needs a PC build, the ROM and the XBLA files (GEVR_PC_BUILD, GEVR_GE_ROM, GEVR_BEAN_FILES)')
        return 1
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    out = {}
    jobs = [(bean, kind) for kind in SCRIPTS for bean in (False, True)]
    for first in range(0, len(jobs), 4):   # four copies at a time: eight at once slow every frame
        runs = [threading.Thread(target=play, args=(build, rom, xbla, bean, kind, out)) for bean, kind in jobs[first:first + 4]]
        for t in runs:
            t.start()
        for t in runs:
            t.join()
    for bean in (False, True):
        judge(out, bean, check)
    if failed:
        print('run folders kept:', ', '.join(str(out[k][0]) for k in out))
    else:
        for k in out:
            shutil.rmtree(out[k][0], ignore_errors=True)
    print('FAIL' if failed else 'PASS: the attract loop only for an idle player; the menus\' theme loops in every art set')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
