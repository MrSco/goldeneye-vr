"""Practice's and Host Options' rows follow the scenario (docs/in-game-launcher.md: Practice,
Capture the flag, Search and destroy; src/game/gevr_online.c ONLINE_PRACTICE, ONLINE_HOST),
played on the hidden PC build with a pad and the pointer, every scenario stepped through:

  a. Practice: the Scenario row stepped right through all of them and round again (Watch
     Bots and Watch Gun Game too). Bots says "(the teams' size)" only on 2v2 .. 4v4, whose
     size caps them; Capture the flag and Search and destroy split the bots and the player
     (net_rules.h netTeamCapacity), so there it is the bots' count alone. Weapons is dimmed
     where the scenario has its own (The Man With The Golden Gun, Gun Game, Oddjob Hats) and
     Length on You Only Live Twice, as Host Options has them (finding 17: Practice's took A
     and opened a WEAPONS list whose every choice beeped). Back on Gun Game, A on Weapons
     opens no list;
  b. Host Options: on Capture the flag the Players row steps (4 to 5, saved MpMaxPlayers=5):
     its sides split the host's count, 2 to 8 (outside review of v0.6.0, finding 11: the row
     was dimmed as "the teams' size" and refused); then the Scenario row through all of them:
     Players dimmed, "(the teams' size)", on 2v2 .. 4v4 only; Weapons and Game Length as in a.

The page's rows are read from the log (gevr_online.c: "folder: rows on page N: ...", once a
change, a dimmed row marked "(dim)").

Needs a PC build and the ROM, found as test_split_playtest.py finds them. Nothing goes online
(127.0.0.1, GEVR_TEST_LOOPBACK).
"""
import re
import sys
import tempfile
from pathlib import Path

from test_boot_straight import run
from test_online_folder import ROW, TO_FOLDER, TO_PRACTICE, script
from test_split_playtest import find_build, find_rom

ROOT = Path(__file__).resolve().parents[2]
ROWS = [387 + 61 * k for k in range(8)]   # a sub-page's rows by the pointer (test_folder_lists.py)
INI = ('[VR]\nFrameRate=60\nPracticeMode=0\nPracticeCheats=0\nMpMode=0\nMpScenario={scenario}\nMpStage=34\nMpWeaponSet=4\n'
       'MpLength=2\nMpMaxPlayers=4\nMpBotMode=0\nMpBotCount=5\nMpBotDifficulty=2\nMpLobby=0\nMpWarmup=0\n')
CTF, GUN_GAME = 13, 10
OWN_WEAPONS = (3, 10, 11)   # net_rules.h netScenarioWeaponSet >= 0: MWTGG, Gun Game, Oddjob Hats
YOLT = 1


def scenario_names():
    """net_match.c s_scenarios, in order (the Scenario row's names)"""
    src = (ROOT / 'port/src/net/net_match.c').read_text(encoding='utf-8')
    body = src[src.index('s_scenarios[] = {'):]
    body = body[:body.index('};')]
    return re.findall(r'"([^"]+)"', re.sub(r'/\*.*?\*/', '', body, flags=re.S))


def fixed_teams(i):
    return 5 <= i <= 9   # net_rules.h netScenarioFixedTeams: 2v2, 3v1, 2v1, 3v3, 4v4


def pages(text):
    """each logged page: {label: (value, dim)}, in order"""
    out = []
    for line in re.findall(r'folder: rows on page \d+: ([^\r\n]*)', text):
        rows = {}
        for item in line.split('; '):
            dim = item.endswith(' (dim)')
            item = item[:-6] if dim else item
            label, _, value = item.partition(': ')
            rows[label.rstrip(':') if not value else label] = (value, dim)
        out.append(rows)
    return out


def point(at, y):
    """the pointer puts the band on the row, then leaves it (the pad presses after are the row's)"""
    return [f'{at} mouse 300 {y}', f'{at + 300} mouse 301 {y + 1}', f'{at + 600} mouse 30 960']


def presses(at, button, n, gap=500):
    return [f'{at + k * gap} pad {button} 100' for k in range(n)]


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    names = scenario_names()
    assert len(names) == 15 and names[CTF] == 'Capture the Flag', names
    index = {n: i for i, n in enumerate(names)}
    index.update({'Watch Bots': 0, 'Watch Gun Game': GUN_GAME})
    root = Path(tempfile.mkdtemp(prefix='gevr-scenario-rows-'))
    failed = []

    def check(label, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + label + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(label)

    def text_of(folder, log):
        vr = folder / 'vr_debug.txt'
        return log + (vr.read_text(errors='replace') if vr.exists() else '')

    def own_rules(name, rows, s, length):
        """Weapons dimmed on a scenario's own, the length on YOLT's"""
        out = []
        if rows['Weapons'][1] != (s in OWN_WEAPONS):
            out.append(f'{name}: Weapons "{rows["Weapons"][0]}"{" dimmed" if rows["Weapons"][1] else ""}')
        if rows[length][1] != (s == YOLT):
            out.append(f'{name}: {length} "{rows[length][0]}"{" dimmed" if rows[length][1] else ""}')
        return out

    # a. Practice, from Gun Game: the Scenario row (the second), right through every position
    # (17: both Watches) back to Gun Game; then A on Weapons (the sixth row)
    folder = root / 'practice'
    lines = (TO_PRACTICE + point(21000, ROWS[1]) + presses(22000, 'dpright', 17) + point(31000, ROWS[5])
             + ['31800 pad a 100', '33500 quit'])
    code, log = run(build, rom, folder, script(lines), {'goldeneye-vr.ini': INI.format(scenario=GUN_GAME)})
    text = text_of(folder, log)
    seen, bad, own_bad = set(), [], []
    for rows in pages(text):
        if 'Bots' not in rows or 'Scenario' not in rows or 'Players' in rows:
            continue
        s = index.get(rows['Scenario'][0])
        if s is None:
            bad.append(f'unknown scenario {rows["Scenario"][0]}')
            continue
        seen.add(s)
        bots = rows['Bots'][0]
        if bots.endswith("(the teams' size)") != fixed_teams(s):
            bad.append(f'{names[s]}: Bots "{bots}"')
        own_bad += own_rules(names[s], rows, s, 'Length')
    check('a. Practice: every scenario shown', seen == set(range(len(names))), f'exit {code}; missing {sorted(set(range(15)) - seen)}')
    check("a. Practice: Bots says the teams' size on 2v2 .. 4v4 only (not CTF, S&D)", not bad, '; '.join(bad[:6]))
    check("a. Practice: Weapons dimmed on a scenario's own, Length on YOLT", not own_bad, '; '.join(sorted(set(own_bad))[:6]))
    check('a. Practice: A on Gun Game\'s Weapons opens no list', 'folder: Weapons list' not in text
          and "Scenario: Gun Game;" in text, ' | '.join(l for l in text.splitlines() if 'list,' in l)[:200])

    # b. Host Options, on Capture the flag: Players (the eighth row: down six from Scenario) right;
    # then up to Scenario, right through every scenario
    folder = root / 'host'
    lines = (TO_FOLDER + [f'21000 mouse 300 {ROW["host"]}', f'21300 mouse 301 {ROW["host"] + 1}', '22000 pad a 100',
                          '22800 mouse 30 960']
             + presses(23500, 'dpdown', 6) + ['26800 pad dpright 100'] + presses(27800, 'dpup', 6)
             + presses(31000, 'dpright', 16) + ['40000 quit'])
    code, log = run(build, rom, folder, script(lines), {'goldeneye-vr.ini': INI.format(scenario=CTF)})
    text = text_of(folder, log)
    seen, bad, ctf_players, own_bad = set(), [], [], []
    for rows in pages(text):
        if 'Players' not in rows or 'Scenario' not in rows:
            continue
        s = index.get(rows['Scenario'][0])
        if s is None:
            bad.append(f'unknown scenario {rows["Scenario"][0]}')
            continue
        seen.add(s)
        value, dim = rows['Players']
        if s == CTF:
            ctf_players.append(value)
        if dim != fixed_teams(s) or value.endswith("(the teams' size)") != fixed_teams(s):
            bad.append(f'{names[s]}: Players "{value}"{" dimmed" if dim else ""}')
        own_bad += own_rules(names[s], rows, s, 'Game Length')
    check('b. Host Options: Players steps on Capture the flag (4 to 5)', '5' in ctf_players, f'exit {code}; {ctf_players}')
    ini = (folder / 'goldeneye-vr.ini').read_text(errors='replace') if (folder / 'goldeneye-vr.ini').exists() else ''
    check('b. saved MpMaxPlayers=5', re.search(r'^MpMaxPlayers=5\s*$', ini, re.M) is not None,
          ' '.join(re.findall(r'^MpMaxPlayers=\d+', ini, re.M)))
    check('b. Host Options: every scenario shown', seen == set(range(len(names))), f'missing {sorted(set(range(15)) - seen)}')
    check("b. Host Options: Players dimmed as the teams' size on 2v2 .. 4v4 only", not bad, '; '.join(bad[:6]))
    check("b. Host Options: Weapons dimmed on a scenario's own, Game Length on YOLT", not own_bad,
          '; '.join(sorted(set(own_bad))[:6]))
    print('PASS' if not failed else f'FAIL: {", ".join(failed)} (logs in {root})')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
