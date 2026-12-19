"""The menus' music loops for as long as the player stays in a menu, in every art set (a Bean
player, 2026-12-19: "Menu music on new bean game menu does not loop properly. Once the track is
done it skips to the music that plays when the console is first turned on").

The folders' theme (M_FOLDERS, sequence 23) is a 31-second loop. The cartridge's file select went
back to the legal screen after 30 seconds with no press or stick (front.c, interface_menu05_
fileselect), and the intros that follow play the title's theme (M_INTRO, sequence 2) at the gun
barrel: the theme seemed to end and give way to the boot music. A headset's look and a pointer are
no press, so a VR player listening at the folder got the intros. The port keeps no attract loop:
the folder plays its theme until the player leaves it, as DAB's GoldenEye folder does.

A hidden, muted PC copy goes title -> file select and is left there 70 s (past the old 30 s
timeout and two of the theme's passes), then A to the mode select for 35 s, then A to the mission
select for 35 s, once with the cartridge's art and once with Bean's. music.c logs each sequence a
music player starts ("music: track 1 plays N") and each pass it loops or its end (cseq.c,
gevrMusicSeqLooped). For each art set:

  a. Bean really is on (Bean's run) or off (the cartridge's);
  b. the file select starts the folders' theme, and track 1 starts nothing else after it;
  c. the menus go 5 -> 6 -> 7 only: never the legal screen or an intro (menus 0-4, 24);
  d. the theme loops in each menu (at least twice at the file select, once at each other) and
     never ends.

Needs a PC build (GEVR_PC_BUILD, tools/build_pc.py's default, or build/pc-*), the retail ROM
(GEVR_GE_ROM) and the extracted XBLA files (GEVR_BEAN_FILES); gevr_run_tests.py gives them.
"""
import re
import shutil
import subprocess
import sys
import tempfile
import threading
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_boot_straight import logs, prepare, title_starts  # noqa: E402
from test_death_texture_memory import link, unlink  # noqa: E402
from test_oddjob_hats_play import bean_files  # noqa: E402
from test_split_playtest import find_build, find_rom  # noqa: E402

M_FOLDERS = 23
FILES, MODES, MISSIONS = 5, 6, 7
SWITCH = 23            # MENU_SWITCH_SCREENS, between any two
# the file select 70 s, the mode select 35 s, the mission select 35 s
SCRIPT = title_starts(4) + ['12500 wait after menu=5 sched', '82500 pad a 100',
                            '84000 wait after menu=6 sched', '119000 pad a 100',
                            '120500 wait after menu=7 sched', '155500 quit']
LEAST_LOOPS = {FILES: 2, MODES: 1, MISSIONS: 1}

MENU = re.compile(r'menu-pump: after menu=(-?\d+)')
PLAYS = re.compile(r'music: track 1 plays (-?\d+)')
LOOPS = re.compile(r"music: track 1's sequence (-?\d+) loops")
ENDS = re.compile(r"music: track 1's sequence (-?\d+) ends")


def play(build, rom, xbla, bean, out):
    folder = Path(tempfile.mkdtemp(prefix='gevr-menu-music-loop-'))
    at = folder / 'texture-packs' / 'ge007-bean' / 'files'
    ini = '[VR]\nFrameRate=60\n' + ('XblaVisualsMode=1\nActiveTexturePack=ge007-bean\n' if bean
                                    else 'XblaVisualsMode=0\n')
    try:
        cmd, env, flags = prepare(build, rom, folder, '\n'.join(SCRIPT) + '\n', {'goldeneye-vr.ini': ini})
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
    out[bean] = (folder, (folder / 'gevr.log').read_text(errors='replace') if (folder / 'gevr.log').is_file()
                 else logs(folder))


def judge(log, bean, check):
    name = "Bean's" if bean else "the cartridge's"
    check(f'a. {name}: Bean is {"on" if bean else "off"}',
          (f'Bean {int(bean)})' in log) and (('gevr bean images:' in log) == bean))
    menu, at_files, seen, wrong, plays_after = None, False, [], [], []
    loops, ends = {FILES: 0, MODES: 0, MISSIONS: 0}, []
    files_theme = False
    for line in log.splitlines():
        m = MENU.search(line)
        if m:
            menu = int(m.group(1))
            if menu == FILES:
                at_files = True
            if at_files and menu != SWITCH:
                if not seen or seen[-1] != menu:
                    seen.append(menu)
                if menu not in (FILES, MODES, MISSIONS):
                    wrong.append(menu)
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
        if m and at_files and menu in loops and int(m.group(1)) == M_FOLDERS:
            loops[menu] += 1
        m = ENDS.search(line)
        if m:
            ends.append(int(m.group(1)))
    check(f'b. {name}: the file select starts the folders\' theme, track 1 nothing after it',
          files_theme and not plays_after, f'after the file select: {plays_after}')
    check(f'c. {name}: the menus go 5 -> 6 -> 7, never back to the intros',
          seen == [FILES, MODES, MISSIONS] and not wrong, f'menus {seen}')
    check(f'd. {name}: the theme loops in each menu and never ends',
          all(loops[k] >= LEAST_LOOPS[k] for k in loops) and not ends, f'passes {loops}, ends {ends}')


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
    runs = [threading.Thread(target=play, args=(build, rom, xbla, bean, out)) for bean in (False, True)]
    for t in runs:
        t.start()
    for t in runs:
        t.join()
    for bean in (False, True):
        judge(out[bean][1], bean, check)
    if failed:
        print('run folders kept:', ', '.join(str(out[b][0]) for b in out))
    else:
        for b in out:
            shutil.rmtree(out[b][0], ignore_errors=True)
    print('FAIL' if failed else "PASS: the menus' theme loops in every art set, and the menus stay")
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
