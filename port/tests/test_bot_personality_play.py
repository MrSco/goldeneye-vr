"""Bot personalities and the bot editor (docs/in-game-launcher.md step 6e), played on the hidden PC build.

Practice, the host watching (PracticeCheats 0x200), four Hard bots on Bunker II. Bot 1's personality is
set on the folder's pages as a player sets it: A on Practice's Bots row, the BOTS page's Bot 1, EDIT BOT's
Personality: A opens its list (As all, Normal, Camper, ..., gevr_online.c onlineListOpenRow), down twice
and A choose Camper; back twice, START. Bots 2 to 4 have theirs in the ini
(MpBot2Personality and on: Sniper, Rusher, Vengeful). Each bot's log line every five seconds (gevr_bot.c
gevrBotPersonalityLog) says how it played; checked:

  - the editor's choice reaches the match: bot 1 comes in a Camper;
  - Camper (TurtleSim's pace, PD's distance mode OK held): it holds a spot and stays near it;
  - Rusher (PD's KazeSim, distances 150 to 250): with a target in sight 300 to 1000 off, its own steps
    close in (toward over twice away);
  - Sniper (PD's FarSight distances, 1000 to 2000): there it backs off (away over toward), its own steps,
    not the target's (the distance alone swings with Bunker II's long rooms: a first sight across one);
  - Vengeful (PD's VengeSim): killed, it goes after its killer (the test has the camper kill it, twice,
    through the cheat hook's "kill V K": the game's own damage, so its killer is known);
  - the bots' names are our own list's (net_core.c s_bot_names), whole, none twice, no "(Bot)".

Each fails without its part: no camped lines, no steps apart, no chase, the character names.
Needs a PC build and the ROM. Nothing goes online (127.0.0.1, GEVR_TEST_LOOPBACK).
"""
import re
import statistics
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from test_boot_straight import logs, prepare
from test_online_folder import ROW, TO_PRACTICE, script
from test_split_playtest import find_build, find_rom

ROOT = Path(__file__).resolve().parents[2]
# Practice's Bots row (window thousandths, test_online_folder.py's ROW); the BOTS page's first row (Bot 1)
# and EDIT BOT's second (Personality)
EDIT_BOTS, FIRST_ROW, SECOND_ROW = ROW['bots'], 387, 448
PLAY = TO_PRACTICE + ['20500 shot practice_page', f'21000 mouse 300 {EDIT_BOTS}', f'21300 mouse 301 {EDIT_BOTS + 1}', '22000 pad a 100',
    '23200 shot bots_page', f'23500 mouse 300 {FIRST_ROW}', f'23800 mouse 301 {FIRST_ROW + 1}', '24500 pad a 100',
    # the pointer leaves Personality before A (over the list it opens, it would move the list's cursor)
    f'26000 mouse 300 {SECOND_ROW}', f'26300 mouse 301 {SECOND_ROW + 1}', '26600 mouse 30 960', '27000 pad a 100',
    '27600 pad dpdown 100', '28000 pad dpdown 100', '28400 pad a 100', '28800 shot editbot_page',
    '29500 pad b 100', '30500 pad b 100', '32000 pad start 100', '200000 quit']
INI = ('[VR]\nFrameRate=60\nMpScenario=0\nPracticeCheats=512\nMpBotCount=4\nMpBotDifficulty=3\n'
       'MpStage=27\nMpLength=0\nMpBot2Personality=3\nMpBot3Personality=4\nMpBot4Personality=5\n')
LINE = re.compile(r'bots: slot (\d) (\w+): camped (\d), farthest (\d+); target (-?\d+), in sight (\d+) ticks '
                  r'at (\d+) to (\d+), mean (\d+); toward (\d+), away (\d+); killed by (-?\d+), after them (\d+) ticks')


def names_listed():
    source = (ROOT / 'port/src/net/net_core.c').read_text(encoding='utf-8')
    block = source[source.index('s_bot_names[] = {'):]
    return re.findall(r'"([^"]+)"', block[:block.index('};')])


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    folder = Path(tempfile.mkdtemp(prefix='gevr-bot-personality-')) / 'host'
    # test_boot_straight.run, for the match's three minutes (its run stops at two)
    cmd, env, flags = prepare(build, rom, folder, script(PLAY), {'goldeneye-vr.ini': INI})
    kills = []
    with open(folder / 'out.txt', 'wb') as out:
        game = subprocess.Popen(cmd, cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags)
        start = time.time()
        # the bots playing (four log lines each 5 s): the camper kills the vengeful bot 15 s in and 60 s in
        while game.poll() is None and time.time() - start < 260:
            time.sleep(2)
            text = (folder / 'gevr.log').read_text(errors='replace') if (folder / 'gevr.log').exists() else ''
            pers = {p: int(s) for s, _, _, p in re.findall(r'net: bot (\d): bot (\d), ([^,]+), [^,]+, (\w+)', text)}
            played = len(LINE.findall(text))
            if ('Camper' in pers and 'Vengeful' in pers and len(kills) < 2 and played >= (12, 48)[len(kills)]
                    and not (folder / 'gevr_cheat.txt').exists()):
                kills.append((pers['Vengeful'], pers['Camper']))
                (folder / 'gevr_cheat.txt').write_text(f'kill {pers["Vengeful"]} {pers["Camper"]}\n')
        if game.poll() is None:
            game.kill()
            code = 'timeout'
        else:
            code = game.returncode
    log = logs(folder)
    gevr = (folder / 'gevr.log').read_text(errors='replace') if (folder / 'gevr.log').exists() else ''
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    check('the editor: A on Bots, Bot 1, its personality to Camper',
          'bots: editor open' in log and 'folder: Personality list' in log and 'folder: Personality is Camper' in log
          and 'bots: bot 1 personality Camper' in log, f'exit {code}')
    came = {int(s): (int(k), name, pers) for s, k, name, pers in
            re.findall(r'net: bot (\d): bot (\d), ([^,]+), [^,]+, (\w+)', gevr)}
    by = {pers: slot for slot, (k, name, pers) in came.items()}
    check('bot 1 comes in a Camper (the editor\'s pick in the match), 2 to 4 as the ini says',
          {k: p for k, _, p in came.values()} == {1: 'Camper', 2: 'Sniper', 3: 'Rusher', 4: 'Vengeful'}, f'{came}')

    listed = set(names_listed())
    names = [name for _, name, _ in came.values()]
    check('the bots\' names are our list\'s, none twice, no "(Bot)"',
          len(listed) >= 25 and names and all(n in listed for n in names) and len(set(names)) == len(names)
          and not any('(Bot)' in n for n in names), f'{names}')

    lines = {}
    for m in LINE.finditer(gevr):
        lines.setdefault(int(m.group(1)), []).append(m.groups())

    camper = lines.get(by.get('Camper'), [])
    camped = [int(g[3]) for g in camper if g[2] == '1']
    check('the camper holds a spot: camped, and its farthest from it small',
          len(camped) >= 6 and statistics.median(camped) < 150 and 'camper: holds' in gevr, f'{camped}')

    def steps(pers):
        '''its own steps toward and away from a target in sight 300 to 1000 off, the match's'''
        rows = lines.get(by.get(pers), [])
        return sum(int(g[9]) for g in rows), sum(int(g[10]) for g in rows)

    (rt, ra), (st, sa) = steps('Rusher'), steps('Sniper')
    check('the rusher closes in (KazeSim\'s 150 to 250): toward over twice away', rt >= 150 and rt > 2 * ra,
          f'toward {rt}, away {ra}')
    check('the sniper backs off (FarSight\'s 1000 to 2000): away over toward', sa >= 150 and sa > st,
          f'toward {st}, away {sa}')

    venge = lines.get(by.get('Vengeful'), [])
    killer = by.get('Camper')
    check('the cheat hook killed the vengeful bot, the camper its killer',
          len(kills) == 2 and f'killed player {by.get("Vengeful")}:' in gevr
          and f'cheathook: kill {by.get("Vengeful")} by {killer}: dead 1' in gevr, f'{kills}')
    chased = [(int(g[11]), int(g[12])) for g in venge if int(g[11]) >= 0]
    check('the vengeful bot, killed, goes after its killer (ticks with the camper its target)',
          any(by_ == killer and after > 0 for by_, after in chased),
          f'{chased[:6]}' if chased else 'never killed')

    print('PASS' if not failed else 'FAIL: ' + ', '.join(failed) + f' (log in {folder})')
    if not failed:
        import shutil
        shutil.rmtree(folder.parent, ignore_errors=True)
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
