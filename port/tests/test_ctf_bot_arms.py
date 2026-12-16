"""Capture the flag's bots keep their guns, aim on the run and stay off their own blasts (#432).

A player's report: on Surface II in Capture the flag, with every bot a Sniper, bots of both sides
gathered in the middle of the map and some ran empty-handed. Bots fired at any foe in sight however
far: across Surface II's open ground their rifles and pistols emptied into foes 50 m and more off,
and on a Capture the flag run they fired with the walk's level view, over or under a foe up or down
a slope. With fists alone a bot looked for ammo only within 30 m, and Capture the flag's objective
waited for it to be armed, so it fell through to a deathmatch's fistfight. Launchers went off at
their holders' feet too (two bots of one match killed themselves).

Practice on Surface II, Capture the flag, seven Hard Sniper bots, about 95 s, twice: loadouts on
(each bot spawns with a sniper rifle, a KF7, a PP7 and a rocket launcher), then off (each spawns
with fists and fetches a gun; Capture the flag's flag lies at each base as a weapon of item 0, and
an unarmed bot stood on its own all match "fetching" it). Each bot logs its arms every ten seconds
(gevr_bot.c gevrBotArmsLog: ticks alive, ticks with fists alone, trigger presses at a foe, those
pitched over 10 degrees off it). Checked in each: the bots shoot, under one shot in a hundred
pitched over 10 degrees off, no bot with fists alone for a minute running, fists alone under 60%
of the bots' ticks, and no bot kills itself.

Needs a PC build and the ROM, found as test_split_playtest.py finds them. Nothing goes online
(127.0.0.1, GEVR_TEST_LOOPBACK); Practice hosts on a port of its own.
"""
import re
import sys
import tempfile
from pathlib import Path

from test_boot_straight import run
from test_online_folder import TO_PRACTICE, script
from test_split_playtest import find_build, find_rom

PLAY = TO_PRACTICE + ['22500 pad start 100', '120000 quit']
# the report's loadouts: each bot spawns with these four (net_core.c: a bot's loadout is the Custom set)
LOADOUT = ['ITEM_SNIPERRIFLE', 'ITEM_AK47', 'ITEM_WPPK', 'ITEM_ROCKETLAUNCH']
INI = ('[VR]\nFrameRate=60\nMpScenario=13\nMpStage=43\nMpWeaponSet=4\nMpLength=1\nMpBotMode=1\nMpBotCount=7\n'
       'MpBotDifficulty=3\nMpBotPersonality=2\nMpLoadouts=1\n')


def item_ids():
    """bondconstants.h's ITEM_IDS, by name"""
    text = (Path(__file__).resolve().parents[2] / 'src/bondconstants.h').read_text(errors='replace')
    body = text[text.index('typedef enum ITEM_IDS'):]
    body = body[body.index('{') + 1:body.index('}')]
    ids, n = {}, 0
    for name, value in re.findall(r'^\s*(ITEM_\w+)\s*(?:=\s*(-?\d+))?', body, re.M):
        n = int(value) if value else n
        ids[name] = n
        n += 1
    return ids


ARMS = re.compile(r'bots: slot (\d+) arms: (\d+) ticks, (\d+) with fists alone; (\d+) shots, (\d+) pitched over 10')


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    root = Path(tempfile.mkdtemp(prefix='gevr-ctf-bot-arms-'))
    failed = []

    def check(label, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + label + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(label)

    ids = item_ids()
    kit = ''.join(f'MpCustom{i + 1}={ids[item]}\n' for i, item in enumerate(LOADOUT))
    runs = {'loadouts': INI + kit, 'pickups': INI.replace('MpLoadouts=1', 'MpLoadouts=0')}
    logs = {}
    for name, ini in runs.items():   # one after the other: each is seven bots and a game
        code, _ = run(build, rom, root / name, script(PLAY), {'goldeneye-vr.ini': ini})
        gevr = root / name / 'gevr.log'
        logs[name] = (code, gevr.read_text(errors='replace') if gevr.exists() else '')

    for name, (code, own) in logs.items():
        check(f'{name}: Practice, Surface II, Capture the Flag, seven bots', re.search(
            r'practice: Surface II, Capture the Flag, 7 bot\(s\)', own) is not None, f'exit {code}')
        check(f'{name}: loadouts {"on" if name == "loadouts" else "off"}', re.search(
            r'config applied: stage 43 scenario 13 .* loadouts %d' % (name == 'loadouts'), own) is not None)
        rows = [tuple(int(v) for v in m.groups()) for m in ARMS.finditer(own)]
        shots = sum(r[3] for r in rows)
        wild = sum(r[4] for r in rows)
        check(f'{name}: the bots log their arms', len({r[0] for r in rows}) >= 7, f'{len(rows)} lines')
        check(f'{name}: the bots shoot', shots >= 50, f'{shots} shots')
        # the fight pitches at the foe; Capture the flag's runs fired with the walk's level view
        check(f'{name}: under one shot in a hundred pitched over 10 degrees off its foe', shots > 0 and wild * 100 < shots,
              f'{wild} of {shots}')
        # fists alone: a spawn without a loadout starts so and walks to a gun, and Surface II's are
        # far apart (a bot snagged on a slope took 40 s); the old code left one bot unarmed all
        # match (standing on its own flag) and the bots unarmed for four ticks in five
        stuck, ticks, dry = [], 0, 0
        for slot in sorted({r[0] for r in rows}):
            mine = [r for r in rows if r[0] == slot][1:]   # past its first, one-tick line
            ticks += sum(r[1] for r in mine)
            dry += sum(r[2] for r in mine)
            run_len = 0
            for r in mine:
                run_len = run_len + 1 if r[1] >= 300 and r[2] * 100 >= r[1] * 98 else 0
                if run_len >= 6:
                    stuck.append(slot)
                    break
        check(f'{name}: no bot keeps only its fists for a minute running', not stuck, f'slots {stuck}')
        check(f'{name}: the bots have a gun most of the time (fists alone under 60% of their ticks)',
              ticks > 0 and dry * 100 < ticks * 60, f'{dry} of {ticks} ticks')
        if name == 'pickups':
            # every bot spawns with fists alone and no gun to load: its first fetch is a gun, not a
            # crate or armour (gevr_bot.c gevrBotFindPickup; they walked Surface II for a minute)
            first = {}
            for slot, kind in re.findall(r'bots: slot (\d+) fetches (item|object) ', own):
                first.setdefault(slot, kind)
            check(f'{name}: an unarmed bot goes for a gun first', len(first) >= 7 and set(first.values()) == {'item'},
                  f'{first}')
        kills = [(int(a), int(b)) for a, b in re.findall(r'net: kill: player (\d+) killed player (\d+)', own)]
        selves = [a for a, b in kills if a == b]
        check(f'{name}: no bot kills itself (a launcher at its own feet)', not selves,
              f'{len(selves)} of {len(kills)} kills: slots {selves}')
    print()
    print('FAIL' if failed else 'PASS', flush=True)
    if failed:
        print(f'logs kept in {root}')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
