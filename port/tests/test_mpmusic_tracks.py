"""The match's music list (src/game/gevr_mpmusic.c) is GoldenEye's own multiplayer pool.

The Music row's tracks must be exactly the tracks GoldenEye draws a theme-less
stage's music from (src/game/music_0D2720.c random_tracks, before the GEVR
padding): each once, as many as net_rules.h NET_MUSIC_TRACKS says, each with a
name of its own, so the host's choice (an index on the wire) names the same
track on every machine.
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def main():
    failed = []

    def check(label, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + label + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(label)

    music = (ROOT / 'src/game/music_0D2720.c').read_text(encoding='utf-8')
    pool_text = re.search(r's16 random_tracks\[\] = \{(.*?)M_NONE', music, re.S).group(1)
    pool = re.findall(r'\b(M_\w+)', pool_text)
    picker = (ROOT / 'src/game/gevr_mpmusic.c').read_text(encoding='utf-8')
    table = re.search(r's_tracks\[\] = \{(.*?)\n\};', picker, re.S).group(1)
    entries = re.findall(r'\{ (M_\w+), "([^"]+)" \}', table)
    tracks = [t for t, _ in entries]
    names = [n for _, n in entries]
    rules = (ROOT / 'port/src/net/net_rules.h').read_text(encoding='utf-8')
    count = int(re.search(r'#define NET_MUSIC_TRACKS (\d+)', rules).group(1))

    check('GoldenEye\'s pool read', len(pool) > 30, str(len(pool)))
    check('the list has every track of the pool', sorted(tracks) == sorted(pool),
          f'missing {sorted(set(pool) - set(tracks))}, extra {sorted(set(tracks) - set(pool))}')
    check('each track once', len(set(tracks)) == len(tracks))
    check('as many as NET_MUSIC_TRACKS', len(tracks) == count, f'{len(tracks)} vs {count}')
    check('each name its own', len(set(names)) == len(names) and all(names))
    check('no name is a choice\'s', not {"Level's own", 'Random'} & set(names))
    print('PASS' if not failed else f'FAIL: {len(failed)} check(s)')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
