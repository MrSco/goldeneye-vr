"""Every test that hosts on the game's one port (27007) carries tools/gevr_run_tests.py's
mark, so the runner runs them one at a time.

Two hosting at once fail by chance: the second copy's ENet host can't open the port
("Failed to create ENet host"), and the test reads as a game bug. That happened on
2026-12-03 (#397's play test beside test_online_folder and test_coop_playtest).
A test hosts when it plays the PC game hosting: the Online folder's HOST script, the
co-op play driver (tools/gevr_coop_playtest.py), or a check on the host's own log line.
"""
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
from gevr_run_tests import GAME_PORT_MARK  # noqa: E402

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
    for name in ('test_online_folder', 'test_coop_playtest', 'test_bot_character_play'):
        if name not in marked:
            print(f'FAIL {name} lost the mark')
            missing.append(name)
    if missing:
        return 1
    print(f'PASS: hosting tests marked, run one at a time: {", ".join(marked)}')
    return 0


if __name__ == '__main__':
    sys.exit(main())
