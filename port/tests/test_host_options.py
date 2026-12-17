"""Host Options (docs/in-game-launcher.md step 9, J1 and J5; src/game/gevr_online.c ONLINE_HOST):
GE32's HOST OPTIONS page on the Online folder's paper, played on the hidden PC build with a
pad, then hosted, and the match that starts is the one set up there.
# gevr_run_tests: hosts on the game's port

From Online Multiplayer's Host a Game: the page's rows from Mode down (the pad's d-pad):
Level two maps on, Game Length one on, Weapons to Custom, which brings the Custom Weapons
row; its WEAPONS page's first gun one on; Music to Random; Cheats' DK Mode on; Players 5;
Bots to a fixed 2; Bot Skill one up; A on Bot Looks opens the bot editor (BOTS), B back;
Faces Off; then START hosts. Checked:

  a. the page is drawn (a shot), with the Custom Weapons row once Weapons is Custom, the
     WEAPONS, Cheats and BOTS pages too; Bot Looks opened the bot editor;
  b. hosting logs the match as set ("online: hosting Normal on <map>, Custom (...), ...,
     players 5, bots Fixed count 2 Hard, music 1, rules 0x01, faces off");
  c. the stage that loads plays exactly that ("config applied: ..." the same line, the
     stage the second map after the ini's, weapon set 14);
  d. the choices are saved (goldeneye-vr.ini: MpStage, MpWeaponSet=14, MpCustom1 the next
     gun, MpMusic=1, MpFunFlags=1, MpMaxPlayers=5, MpBotMode=2, MpBotCount=2,
     MpBotDifficulty=3, MpFaces=0).

Needs a PC build and the ROM. Nothing goes online (GEVR_TEST_LOOPBACK).
"""
import re
import sys
import tempfile
from pathlib import Path

from test_boot_straight import run
from test_online_folder import ROW, TO_FOLDER
from test_split_playtest import find_build, find_rom

INI = ('[VR]\nFrameRate=60\nMpMode=0\nMpScenario=0\nMpStage=27\nMpWeaponSet=13\nMpLength=1\nMpLobby=0\nMpWarmup=0\n'
       'MpMaxPlayers=4\nMpBotMode=0\nMpBotCount=3\nMpBotDifficulty=2\nMpMusic=0\nMpFunFlags=0\nMpFaces=1\n'
       'MpCustom1=6\nMpCustom2=7\nMpCustom3=8\nMpCustom4=25\n')


def keep_shots(folder, tag):
    """GEVR_KEEP_SHOTS=<dir>: the run's shots copied there (the runner deletes a passing test's temp)"""
    import os
    import shutil as _sh
    out = os.environ.get('GEVR_KEEP_SHOTS')
    if out and Path(folder).exists():
        for p in Path(folder).glob('**/shots/*.bmp'):
            Path(out).mkdir(parents=True, exist_ok=True)
            _sh.copyfile(p, Path(out) / f'{tag}_{p.parent.parent.name}_{p.name}')


def steps(start):
    """the pad's presses down the page, 600 ms apart, from start (ms); the script's lines"""
    t = start
    out = []

    def press(button, n=1):
        nonlocal t
        for _ in range(n):
            out.append(f'{t} pad {button} 100')
            t += 600

    def shot(name):
        nonlocal t
        out.append(f'{t} shot {name}')
        t += 700

    shot('host_options')
    press('dpdown')             # Level (the cursor starts on Scenario: the mouse that chose Host
                                # was over the page's second row, and is moved off it first)
    press('dpright', 2)
    press('dpdown')             # Game Length
    press('dpright')
    press('dpdown')             # Weapons: Golden Gun (13) to Custom (14)
    press('dpright')
    shot('host_custom_row')
    press('dpdown')             # Custom Weapons
    press('a')
    shot('host_weapons')
    press('dpright')            # Weapon 1: the next gun
    press('b')
    press('dpdown')             # Music: Random
    press('dpright')
    press('dpdown')             # Cheats
    press('a')
    shot('host_cheats')
    press('a')                  # DK Mode on
    press('b')
    press('dpdown')             # Players: 5
    press('dpright')
    press('dpdown')             # Bots: Off, Fill, 1, 2
    press('dpright', 3)
    press('dpdown')             # Bot Skill: Hard
    press('dpright')
    press('dpdown')             # Bot Looks: A opens the bot editor (BOTS), B back here
    press('a')
    shot('host_bots')
    press('b')
    press('dpdown')             # Faces: Off
    press('dpright')
    shot('host_options_set')
    press('start')              # HOST
    out.append(f'{t + 30000} shot host_match')
    out.append(f'{t + 34000} quit')
    return out


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    root = Path(tempfile.mkdtemp(prefix='gevr-host-options-'))
    failed = []

    def check(label, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + label + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(label)

    script = TO_FOLDER + [f'21000 mouse 300 {ROW["host"]}', f'21300 mouse 301 {ROW["host"] + 1}', '22000 pad a 100',
                          '22800 mouse 30 960']
    script += steps(23500)
    code, log = run(build, rom, root, '\n'.join(script) + '\n', {'goldeneye-vr.ini': INI})
    shots = root / 'shots'
    keep_shots(root, 'host_options')
    for name in ('host_options', 'host_custom_row', 'host_weapons', 'host_cheats', 'host_bots', 'host_options_set',
                 'host_match'):
        check(f'a. shot {name}', (shots / f'{name}.bmp').exists())
    editor = re.search(r'bots: editor open, (\d+) bots', log)
    check('a. Bot Looks opens the bot editor (gevrOnlineOpenBotEditor)', editor is not None)
    # #431: before hosting it listed the unhosted lobby's bots (Bot 1 alone), not the page's
    check('a. the bot editor has a row for each of the page\'s 2 bots', editor is not None and editor.group(1) == '2',
          f'{editor.group(1)} bots' if editor else 'not opened')
    hosted = re.search(r'online: hosting (.*)', log)
    check('b. hosting logs the match', hosted is not None, f'log in {root}')
    want = ['Normal on ', 'Custom (', 'players 5', 'bots Fixed count 2 Hard', 'music 1', 'rules 0x01', 'faces off']
    if hosted:
        line = hosted.group(1).strip()
        print('   hosting:', line)
        for w in want:
            check(f'b. ... {w.strip()}', w in line, line)
        applied = re.findall(r'config applied: (Normal on .*)', log)
        check('c. the stage loaded plays the same match', any(a.strip() == line for a in applied), f'{applied[-1:]}')
    stage = re.findall(r'config applied: stage (\d+) scenario (\d+) set (\d+)', log)
    check('c. weapon set 14 (Custom), Normal, another stage', any(s[1] == '0' and s[2] == '14' and s[0] != '27' for s in stage),
          f'{stage[-1:]}')
    ini = (root / 'goldeneye-vr.ini').read_text(errors='replace')
    vals = dict(re.findall(r'^(\w+)=(.*?)\s*$', ini, re.M))
    for key, want_v in (('MpWeaponSet', '14'), ('MpMusic', '1'), ('MpFunFlags', '1'), ('MpMaxPlayers', '5'), ('MpBotMode', '2'),
                        ('MpBotCount', '2'), ('MpBotDifficulty', '3'), ('MpFaces', '0'), ('MpLength', '2')):
        check(f'd. saved {key}={want_v}', vals.get(key) == want_v, f'{vals.get(key)}')
    check('d. saved MpStage moved', vals.get('MpStage') not in (None, '27'), f'{vals.get("MpStage")}')
    check('d. saved MpCustom1 the next gun', vals.get('MpCustom1') not in (None, '6'), f'{vals.get("MpCustom1")}')
    check('the game ran to its quit', code == 0, f'exit {code}')
    print('PASS' if not failed else f'FAIL: {len(failed)} check(s) (logs in {root})')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
