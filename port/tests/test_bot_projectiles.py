"""Bots' thrown and launched weapons, played on the hidden PC build.

A thrown or launched item leaves the hand in gunfire.c gunUpdateAndFire, which
runs for a drawn view only; the host's bots have none. They fired the grenade
launcher, rocket launcher, grenades and throwing knives without a round coming
out: a Gun Game bot emptied the launcher and reloaded it for four minutes
(2026-12-03). gevrUnseenHandFire (lv.c gevrViewPass) launches theirs.

For each such item, Practice against seven bots on Bunker II with only it on the pads:
the bots launch that item ("bots: slot N launches item I"), one of them a third
time, and a bot kills. The third launch guards the hand coming back ready: the
throwing knife leaves the hand when the trigger is let go, and bots holding it
stood with the knife drawn back after their first (Oddjob Hats, 2026-12-04;
the first alone passed, a knife picked up resetting the hand now and then).

A bot with a launcher holds its fire near its foe (gevr_bot.c BOT_BLAST_CLEAR). It was
content to stand there too: two in sight of each other stood still, a third to two thirds
of the match (2026-12-24; seen as a match without a kill). gevrBotArmsLog counts it, and
over the launchers' matches it may be a tenth at the most.
The copies run side by side (Practice hosts on a port of its own).

Needs a PC build and the ROM, found as test_split_playtest.py finds them.
Nothing goes online (127.0.0.1, GEVR_TEST_LOOPBACK).
"""
import re
import sys
import tempfile
import threading
from pathlib import Path

from test_boot_straight import run
from test_online_folder import TO_PRACTICE, script
from test_split_playtest import find_build, find_rom

# the item the bots carry: the custom weapon set (MpWeaponSet=14, mp_weapon.c
# mpBuildCustomWeaponSet) with it in all four places; the presets mix in guns, which a bot prefers
ITEMS = ['ITEM_THROWKNIFE', 'ITEM_GRENADE', 'ITEM_GRENADELAUNCH', 'ITEM_ROCKETLAUNCH']
PLAY = TO_PRACTICE + ['22500 pad start 100', '100000 quit']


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


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    ids = item_ids()
    root = Path(tempfile.mkdtemp(prefix='gevr-bot-projectiles-'))
    results = {}

    def play(item):
        custom = ''.join(f'MpCustom{i}={ids[item]}\n' for i in range(1, 5))
        ini = ('[VR]\nFrameRate=60\nMpScenario=0\nMpWeaponSet=14\nMpBotCount=7\n'
               'MpBotDifficulty=3\nMpStage=27\nMpLength=0\n' + custom)
        results[item] = run(build, rom, root / item, script(PLAY), {'goldeneye-vr.ini': ini})

    threads = [threading.Thread(target=play, args=(item,)) for item in ITEMS]
    for t in threads:
        t.start()
    for t in threads:
        t.join()

    failed = []
    for item in ITEMS:
        code, log = results[item]
        gevr = root / item / 'gevr.log'
        own = gevr.read_text(errors='replace') if gevr.exists() else ''
        launchers = sorted({int(s) for s, i in re.findall(r'bots: slot (\d+) launches item (\d+)', own)
                            if int(i) == ids[item]})
        thirds = sorted({int(s) for s, i in re.findall(r'bots: slot (\d+) launched item (\d+) a third time', own)
                         if int(i) == ids[item]})
        kills = [(int(a), int(b)) for a, b in re.findall(r'net: kill: player (\d+) killed player (\d+)', own)]
        bot_kills = [k for k in kills if k[0] != 0 and k[0] != k[1]]
        # (ticks, stood too near, stood with the round's way blocked), a line per bot every ten seconds
        arms = [[int(n) for n in a] for a in re.findall(
            r'arms: (\d+) ticks, .*?stood with a launcher held: (\d+) too near, (\d+) blocked', own)]
        ticks, held = sum(a[0] for a in arms), sum(a[1] + a[2] for a in arms)
        ok = 'practice: start' in log and len(launchers) >= 2 and thirds and bot_kills and ticks and held * 10 <= ticks
        print(('PASS ' if ok else 'FAIL ') + f'{item}: bots {launchers} launched {item}, bots {thirds} a third time, '
              f'{len(bot_kills)} bot kill(s), {held} of {ticks} ticks stood with a launcher held'
              + ('' if 'practice: start' in log else f' (Practice not started, exit {code})'), flush=True)
        if not ok:
            failed.append(item)
    print('PASS' if not failed else 'FAIL: ' + ', '.join(failed) + f' (logs in {root})')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
