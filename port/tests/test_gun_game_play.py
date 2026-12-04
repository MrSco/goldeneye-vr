"""Gun Game, played on the hidden PC build: Practice against seven bots on Bunker II.

The rung is the points (net_core.c netGunGameRung) and its gun the loadout's
first (netActiveLoadoutItem); mp_weapon.c gevrGunGameTick hands each new gun
over ("gungame: player N holds GUN, gun R of 12"). Checked: the match is Gun
Game with no weapons on the pads, the host starts on the ladder's first gun,
the bots climb (one reaches the fourth gun), and every gun a player is handed
is the ladder's gun for its rung.

Needs a PC build and the ROM, found as test_split_playtest.py finds them.
Nothing goes online (127.0.0.1, GEVR_TEST_LOOPBACK).
"""
import re
import sys
import tempfile
from pathlib import Path

from test_boot_straight import run
from test_bot_projectiles import item_ids
from test_online_folder import FIRST, TO_MULTIPLAYER, script
from test_split_playtest import find_build, find_rom

ROOT = Path(__file__).resolve().parents[2]
PLAY = TO_MULTIPLAYER + [f'18500 mouse 290 {FIRST["practice"]}', f'18800 mouse 291 {FIRST["practice"] + 1}',
                         '19500 pad a 100', '22500 pad start 100', '100000 quit']
INI = '[VR]\nFrameRate=60\nMpScenario=10\nMpBotCount=7\nMpBotDifficulty=3\nMpStage=27\nMpLength=0\n'


def ladder():
    """net_match.c's s_gun_game: its items, and the names netItemName gives them"""
    text = (ROOT / 'port/src/net/net_match.c').read_text(errors='replace')
    names = {item: name for name, item in re.findall(r'\{\s*"([^"]+)",\s*(ITEM_\w+)\s*\}', text)}
    body = text[text.index('s_gun_game[] = {'):]
    body = body[body.index('{') + 1:body.index('}')]
    items = re.findall(r'ITEM_\w+', body)
    return items, [names[i] for i in items]


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    items, guns = ladder()
    folder = Path(tempfile.mkdtemp(prefix='gevr-gun-game-')) / 'host'
    code, log = run(build, rom, folder, script(PLAY), {'goldeneye-vr.ini': INI})
    gevr = (folder / 'gevr.log').read_text(errors='replace') if (folder / 'gevr.log').exists() else ''
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    check('Practice plays Gun Game', re.search(r'practice: Bunker II, Gun Game, 7 bot\(s\)', gevr) is not None,
          f'exit {code}' if 'practice: start' not in log else '')
    check('no weapons on the pads (set 0)', re.search(r'config applied: stage 27 scenario 10 set 0 ', gevr) is not None)
    held = [(int(p), g, int(r), int(n)) for p, g, r, n in
            re.findall(r'gungame: player (\d+) holds (.+?), gun (\d+) of (\d+)', gevr)]
    check(f'the ladder is {len(guns)} guns', bool(held) and all(n == len(guns) for *_, n in held), f'{len(held)} handed')
    # the first gun is the spawn's loadout (no hand-over): the host's pose says what it holds
    weps = [int(w) for w in re.findall(r'net: pose local .* wep (\d+)/', gevr)]
    first = next((w for w in weps if w), None)
    check('the host starts on the first gun', first == item_ids()[items[0]], f'item {first}; the first is {items[0]}')
    wrong = [h for h in held if not 1 <= h[2] <= len(guns) or guns[h[2] - 1] != h[1]]
    check('every gun is its rung\'s', not wrong, f'{wrong[:3]}')
    top = max((r for p, _, r, _ in held if p != 0), default=0)
    check('the bots climb (one reaches the fourth gun)', top >= 4, f'highest {top}')
    print('PASS' if not failed else 'FAIL: ' + ', '.join(failed) + f' (log in {folder})')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
