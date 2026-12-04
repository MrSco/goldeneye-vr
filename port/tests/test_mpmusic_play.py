"""The match's music (Practice's Music row), played on the hidden PC build.

Practice on Bunker II against one bot, three times: with the Music row on a
track by name (Citadel), on Random, and on the level's own. gevr_mpmusic.c logs
the track the stage plays instead of its own ("mpmusic: stage 27 plays NAME
(track N, chosen|random)") and music.c the sequence track 1 really starts
("music: track 1 plays N"). Checked: a named track is the one that starts; Random
starts the track it names; the level's own changes nothing (no mpmusic line, and
Bunker II's own track starts).

Needs a PC build and the ROM, found as test_split_playtest.py finds them.
Nothing goes online (127.0.0.1, GEVR_TEST_LOOPBACK).
"""
import re
import sys
import tempfile
from pathlib import Path

from test_boot_straight import run
from test_online_folder import FIRST, TO_MULTIPLAYER, script
from test_split_playtest import find_build, find_rom

ROOT = Path(__file__).resolve().parents[2]
PLAY = TO_MULTIPLAYER + [f'18500 mouse 290 {FIRST["practice"]}', f'18800 mouse 291 {FIRST["practice"] + 1}',
                         '19500 pad a 100', '22500 pad start 100', '32000 quit']
INI = '[VR]\nFrameRate=60\nMpScenario=0\nMpBotCount=1\nMpBotDifficulty=0\nMpStage=27\nMpLength=0\nMpMusic={}\n'


def choices():
    """gevr_mpmusic.c's tracks: name -> (Music row choice, the M_ name)"""
    rules = (ROOT / 'port/src/net/net_rules.h').read_text(errors='replace')
    first = int(re.search(r'NET_MUSIC_FIRST_TRACK = (\d+)', rules).group(1))
    picker = (ROOT / 'src/game/gevr_mpmusic.c').read_text(errors='replace')
    table = re.search(r's_tracks\[\] = \{(.*?)\n\};', picker, re.S).group(1)
    return {name: (first + i, track) for i, (track, name) in enumerate(re.findall(r'\{ (M_\w+), "([^"]+)" \}', table))}


def track_number(name):
    """bondconstants.h's M_ enum value"""
    text = (ROOT / 'src/bondconstants.h').read_text(errors='replace')
    body = text[text.index('M_NONE'):]
    body = body[:body.index('}')]
    value, numbers = -1, {}
    for entry in re.findall(r'(M_\w+)\s*(?:=\s*(0x[0-9A-Fa-f]+|\d+))?\s*,', body):
        value = int(entry[1], 0) if entry[1] else value + 1
        numbers[entry[0]] = value
    return numbers[name]


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    tracks = choices()
    citadel, citadel_track = tracks['Citadel']
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    def play(label, music):
        folder = Path(tempfile.mkdtemp(prefix=f'gevr-mpmusic-{label}-')) / 'host'
        code, log = run(build, rom, folder, script(PLAY), {'goldeneye-vr.ini': INI.format(music)})
        gevr = (folder / 'gevr.log').read_text(errors='replace') if (folder / 'gevr.log').exists() else ''
        check(f'{label}: Practice starts on Bunker II', 'practice: Bunker II' in gevr, f'exit {code}; log in {folder}')
        picks = re.findall(r'mpmusic: stage 27 plays (.+?) \(track (\d+), (chosen|random)\)', gevr)
        played = [int(t) for t in re.findall(r'music: track 1 plays (\d+)', gevr)]
        return picks, played, folder

    picks, played, folder = play('chosen', citadel)
    number = track_number(citadel_track)
    check('chosen: the stage plays Citadel', bool(picks) and all(p == ('Citadel', str(number), 'chosen') for p in picks),
          f'{picks[:2]}')
    # the title's and the menus' tracks come first; the match's is the last to start, and Bunker II's never does
    own = track_number('M_BUNKER2')
    check('chosen: Citadel is the sequence that starts', played[-1:] == [number] and own not in played,
          f'{played}; Citadel is {number}')

    picks, played, folder = play('random', 1)
    check('random: the stage plays a pick', bool(picks) and all(k == 'random' for *_, k in picks), f'{picks[:2]}')
    names = {name: track_number(m) for name, (_, m) in tracks.items()}
    check('random: it names one of the tracks', bool(picks) and all(names.get(n) == int(t) for n, t, _ in picks),
          f'{picks[:2]}')
    check('random: the named track is the one that starts', bool(picks) and played[-1:] == [int(picks[0][1])],
          f'{played}; picked {picks[:1]}')

    picks, played, folder = play('own', 0)
    check('own: no track replaces the level\'s', not picks, f'{picks[:2]}')
    check('own: Bunker II\'s own music starts', played[-1:] == [own], f'{played}; Bunker II is {own}')
    print('PASS' if not failed else 'FAIL: ' + ', '.join(failed))
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
