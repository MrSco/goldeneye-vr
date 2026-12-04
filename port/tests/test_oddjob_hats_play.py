"""Oddjob Hats (Practice scenario 11), played on the hidden PC build.

Everyone starts with throwing knives drawn as Oddjob's hat, from one of three
sources (gevr_oddjobhat.c hatSource; owner, 2026-12-04):
  a. the cartridge's own: the hat out of Oddjob's head (CoddjobZ, texture 0x784)
  b. Bean's Oddjob's hat, with Bean's models on (the player's own XBLA files)
  c. the Nightfire pack (Mods > Oddjob's hat, the pack present) over either
  d. the pack present but switched off: the cartridge's again

Each copy plays Practice on Bunker II against seven bots: the config applied
is scenario 11 on the knives (set 2), the player's hand holds the knife from the
start, the hat draws in the hand (kind 0) and thrown (kind 1) as its source's,
and the bots throw theirs again and again and kill (a bot holding the trigger
stood with its knife drawn back after the first, 2026-12-04). The copies run
side by side (Practice hosts on a port of its own).

The pack is a small made-up GEVRHAT2 file written here (four triangles, one
2x2 picture), not the Nightfire pack. Bean's files are GEVR_BEAN_FILES
(tools/gevr_run_tests.py finds the main checkout's build/xbla-files), linked
into the copy's texture-packs/ge007-bean/files; without them the test fails.

Needs a PC build and the ROM, found as test_split_playtest.py finds them.
Nothing goes online (127.0.0.1, GEVR_TEST_LOOPBACK).
"""
import os
import re
import struct
import subprocess
import sys
import tempfile
import threading
from pathlib import Path

from test_boot_straight import run
from test_online_folder import FIRST, TO_MULTIPLAYER, script
from test_split_playtest import find_build, find_rom

ITEM_THROWKNIFE = 3
# Bean's models load in the intro; the round starts later with them
PLAY = TO_MULTIPLAYER + [f'18500 mouse 290 {FIRST["practice"]}', f'18800 mouse 291 {FIRST["practice"] + 1}',
                         '19500 pad a 100', '22500 pad start 100',
                         '36000 axis righttrigger 1 250', '40000 axis righttrigger 1 250',
                         '44000 axis righttrigger 1 250', '100000 quit']
INI = ('[VR]\nFrameRate=60\nMpScenario=11\nMpBotCount=7\nMpBotDifficulty=3\nMpStage=27\nMpLength=0\n')


def pack_file():
    """a GEVRHAT2 hat (gevr_oddjobhat.c hatLoad): a small pyramid, one 2x2 picture"""
    b = bytearray(b'GEVRHAT2')
    b += struct.pack('<f', 100.0)                                         # brim radius
    b += struct.pack('<9f', 0.88, -0.3, -0.22, -0.11, -0.05, -0.99, 0.16, 0.98, -0.07)   # fist, forearm, up
    b += struct.pack('<I', 1) + struct.pack('<HH', 2, 2) + bytes([200, 30, 30, 255] * 4)
    apex, base = (0, 120, 0), [(-100, 0, -100), (100, 0, -100), (100, 0, 100), (-100, 0, 100)]
    tris = [(base[i], base[(i + 1) % 4], apex) for i in range(4)]
    b += struct.pack('<I', len(tris))
    for tri in tris:
        for p in tri:
            b += struct.pack('<5f', *p, 0.5, 0.5) + bytes([255, 255, 255, 255, 0, 0, 0, 0])
    return bytes(b)


def bean_files():
    path = os.environ.get('GEVR_BEAN_FILES')
    if not path:
        here = Path(__file__).resolve().parents[2]
        main = Path(subprocess.run(['git', 'rev-parse', '--path-format=absolute', '--git-common-dir'], cwd=here,
                                   capture_output=True, text=True).stdout.strip()).parent
        path = str(main / 'build' / 'xbla-files')
    return str(Path(path).resolve()) if (Path(path) / 'new').is_dir() else None


CASES = {
    'cartridge': {'ini': '', 'pack': False, 'bean': False, 'hat': "the cartridge Oddjob's"},
    'bean': {'ini': '', 'pack': False, 'bean': True, 'hat': "Bean's Oddjob's"},
    'pack': {'ini': 'OddjobHat=1\n', 'pack': True, 'bean': True, 'hat': "the pack's"},
    'pack_off': {'ini': 'OddjobHat=0\n', 'pack': True, 'bean': False, 'hat': "the cartridge Oddjob's"},
}


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    xbla = bean_files()
    if not xbla:
        print("FAIL: needs Bean's files (GEVR_BEAN_FILES, or the main checkout's build/xbla-files)")
        return 1
    root = Path(tempfile.mkdtemp(prefix='gevr-oddjob-hats-'))
    results, links = {}, []

    def play(name):
        results[name] = run(build, rom, root / name, script(PLAY), {'goldeneye-vr.ini': INI + CASES[name]['ini']})

    try:
        for name, case in CASES.items():
            folder = root / name
            if case['pack']:
                (folder / 'mods').mkdir(parents=True)
                (folder / 'mods' / 'oddjob_hat.bin').write_bytes(pack_file())
            if case['bean']:
                link = folder / 'texture-packs' / 'ge007-bean' / 'files'
                link.parent.mkdir(parents=True)
                subprocess.run(['cmd', '/c', 'mklink', '/J', str(link), xbla], check=True, capture_output=True)
                links.append(link)
        threads = [threading.Thread(target=play, args=(name,)) for name in CASES]
        for t in threads:
            t.start()
        for t in threads:
            t.join()
    finally:
        for link in links:   # the junction only, never the player's files behind it
            subprocess.run(['cmd', '/c', 'rmdir', str(link)], capture_output=True)

    failed = []

    def check(label, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + label + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(label)

    for name, case in CASES.items():
        code, log = results[name]
        gevr = root / name / 'gevr.log'
        own = gevr.read_text(errors='replace') if gevr.exists() else ''
        hat = case['hat']
        check(f'{name}: Practice starts', 'practice: start' in log, f'exit {code}')
        check(f'{name}: scenario 11 on the knives', re.search(r'config applied: stage 27 scenario 11 set 2\b', own))
        check(f'{name}: the knife in hand from the start', re.search(r'net: pose local .* wep 3/', own))
        if hat == "the cartridge Oddjob's":
            check(f'{name}: the hat out of CoddjobZ',
                  re.search(r"Oddjob's own from CoddjobZ: 56 faces on 71 vertices", own))
        elif hat == "Bean's Oddjob's":
            check(f"{name}: Bean's hat", re.search(r"Bean's Oddjob's: 1218 triangles", own))
        else:
            check(f'{name}: the pack loaded', re.search(r'oddjob hat: \S*oddjob_hat\.bin: 4 triangles, 1 pictures', own))
        drawn = re.findall(r'oddjob hat: drawn for model \S+ \(header \S+, kind (\d)[^)]*\), (.+?) hat,', own)
        kinds = {int(k) for k, src in drawn if src == hat}
        others = sorted({src for k, src in drawn if src != hat})
        check(f'{name}: {hat} hat held and thrown', {0, 1} <= kinds and not others,
              f'kinds {sorted(kinds)}' + (f', also {others}' if others else ''))
        check(f'{name}: no unread lists or unfitted models',
              'could not be read' not in own and 'is not a model the hat was fitted to' not in own)
        thirds = sorted({int(s) for s, i in re.findall(r'bots: slot (\d+) launched item (\d+) a third time', own)
                         if int(i) == ITEM_THROWKNIFE})
        kills = [(int(a), int(b)) for a, b in re.findall(r'net: kill: player (\d+) killed player (\d+)', own)]
        bot_kills = [k for k in kills if k[0] != 0 and k[0] != k[1]]
        check(f'{name}: bots throw again and again and kill', len(thirds) >= 2 and len(bot_kills) >= 3,
              f'bots {thirds} threw three, {len(bot_kills)} bot kill(s)')
    print('PASS' if not failed else f'FAIL: {len(failed)} check(s) (logs in {root})')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
