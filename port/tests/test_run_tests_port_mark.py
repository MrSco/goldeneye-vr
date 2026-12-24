"""Every test that hosts on the game's one port (27007) carries tools/gevr_run_tests.py's
mark, so the runner runs them one at a time.

Two hosting at once fail by chance: the second copy's ENet host can't open the port
("Failed to create ENet host"), and the test reads as a game bug. That happened on
2026-12-03 (#397's play test beside test_online_folder and test_coop_playtest).
A test hosts when it plays the PC game hosting: the Online folder's HOST script, the
co-op play driver (tools/gevr_coop_playtest.py), or a check on the host's own log line.

The source patterns miss a test that reaches the port some other way, so the game says so
itself: net_core.c netGamePortUsed appends a line to the runner's GEVR_TEST_PORT_FILE when
it hosts on the port or joins a host on it, and the runner fails a test without the mark
whose copies wrote one (game_port_lines). On
2026-12-18 an unmarked test's copy was seen reaching another checkout's drop-sync host ("ROM
pack differs"). This checks that both halves are in place, and that the runner's scan finds
the line.
"""
import re
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
from gevr_run_tests import GAME_PORT_MARK, game_port_lines  # noqa: E402

HOSTING = [
    re.compile(r'from test_online_folder import [^\n]*\bHOST\b'),
    re.compile(r'gevr_coop_playtest\.py'),
    re.compile(r"'online: host' in"),
]


def main():
    missing, marked = [], []
    for test in sorted(HERE.glob('test_*.py')):
        if test.name == Path(__file__).name:
            continue
        text = test.read_text(encoding='utf-8', errors='replace')
        if GAME_PORT_MARK in text:
            marked.append(test.stem)
        elif any(p.search(text) for p in HOSTING):
            missing.append(test.stem)
    for name in missing:
        print(f'FAIL {name} hosts on the game\'s port without the line "{GAME_PORT_MARK}"')
    # the hosting tests known today: a pattern that stopped matching would let one slip
    for name in ('test_online_folder', 'test_coop_playtest', 'test_bot_character_play',
                 'test_music_hack_play', 'test_pickup_shade_play'):
        if name not in marked:
            print(f'FAIL {name} lost the mark')
            missing.append(name)
    # the runtime half: the game's own line, and the runner's scan of a test's game logs
    net = (ROOT / 'port/src/net/net_core.c').read_text(encoding='utf-8', errors='replace')
    for what in ('getenv("GEVR_TEST_PORT_FILE")', 'netGamePortUsed("hosting on"', 'netGamePortUsed("joining"'):
        if what not in net:
            print(f'FAIL net_core.c no longer has {what}')
            missing.append(what)
    runner = (ROOT / 'tools/gevr_run_tests.py').read_text(encoding='utf-8', errors='replace')
    if 'GEVR_TEST_PORT_FILE=str(port_file)' not in runner or 'used = game_port_lines(' not in runner:
        print('FAIL tools/gevr_run_tests.py no longer gives each test a port file and reads it')
        missing.append('runner')
    with tempfile.TemporaryDirectory(prefix='gevr-port-mark-') as tmp:
        port = Path(tmp) / 'test_x.port'
        port.write_text('hosting on 127.0.0.1:27007\njoining 127.0.0.1:27007\n')
        found = game_port_lines(port)
        if found != ['hosting on 127.0.0.1:27007', 'joining 127.0.0.1:27007'] or game_port_lines(Path(tmp) / 'none'):
            print(f'FAIL the runner\'s read found {found}')
            missing.append('read')
    if missing:
        return 1
    print(f'PASS: hosting tests marked, run one at a time: {", ".join(marked)}')
    return 0


if __name__ == '__main__':
    sys.exit(main())
