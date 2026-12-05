"""A player who comes into a running match is told where it stands (docs/in-game-launcher.md
step 9, J3; net_core.c netTakeJoinedInProgress, net_match.c netLateJoinText, shown by
net_player_sync.c): "JOINED IN PROGRESS, 3:20 LEFT" when they play at once (a bot's place),
"3:20 LEFT - YOU PLAY NEXT ROUND" when they watch until the next round. Two hidden copies of
the PC game, as test_photo_sync.py.
# gevr_run_tests: hosts on the game's port

Copy A hosts a 5-minute deathmatch (MpLength=1) with one bot and starts it alone; copy B joins
some seconds into the match. Checked:

  a. the joiner is told once, with the time left, the line its screen's top message shows
     ("net: late join: ..."), and a shot of its screen then;
  b. the time it was told is the match's: under 5 minutes, less the seconds played;
  c. the host is never told (it started the match), nor the joiner a second time after
     more seconds in the match;
  d. both copies ran to the end.
Then the words for every mode (co-op, Horde's wave, a match that is over) from
netLateJoinText, compiled as written.

The windows stay hidden and silent, and nothing goes online. Needs a PC build and the ROM.
"""
import re
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from test_catch_oddjob_sync import Copy, wait
from test_split_playtest import find_build, find_rom

ROOT = Path(__file__).resolve().parents[2]
INI = ('[VR]\nFrameRate=60\nMpMode=0\nMpScenario=0\nMpBotMode=2\nMpBotCount=1\nMpStage=27\nMpLength={}\n'
       'MpLobby=1\nMpWarmup=0\nMpChr=0\nMpOutfit=0\nMpHead=0\nMpMaxPlayers=4\n')
LINE = re.compile(r'net: late join: (.*)')


def keep_shots(folder, tag):
    """GEVR_KEEP_SHOTS=<dir>: the run's shots copied there (the runner deletes a passing test's temp)"""
    import os
    import shutil as _sh
    out = os.environ.get('GEVR_KEEP_SHOTS')
    if out and Path(folder).exists():
        for p in Path(folder).glob('**/shots/*.bmp'):
            Path(out).mkdir(parents=True, exist_ok=True)
            _sh.copyfile(p, Path(out) / f'{tag}_{p.parent.parent.name}_{p.name}')


def words():
    """netLateJoinText for each mode, built from net_match.c with a small C driver"""
    gcc = shutil.which('gcc')
    if not gcc:
        return None, 'needs gcc'
    tmp = Path(tempfile.mkdtemp(prefix='gevr-latejoin-'))
    try:
        src = tmp / 'drive.c'
        src.write_text(r'''
#include <stdio.h>
#include "net_match.h"
int main(void) {
    char out[64];
    netLateJoinText(out, sizeof(out), NET_MODE_DEATHMATCH, 0, 0, "3:20 left", 0); puts(out);
    netLateJoinText(out, sizeof(out), NET_MODE_DEATHMATCH, 1, 0, "3:20 left", 0); puts(out);
    netLateJoinText(out, sizeof(out), NET_MODE_DEATHMATCH, 1, 0, "", 0); puts(out);
    netLateJoinText(out, sizeof(out), NET_MODE_DEATHMATCH, 0, 0, "", 0); puts(out);
    netLateJoinText(out, sizeof(out), NET_MODE_COOP, 0, 0, "", 0); puts(out);
    netLateJoinText(out, sizeof(out), NET_MODE_HORDE, 0, 0, "", 4); puts(out);
    netLateJoinText(out, sizeof(out), NET_MODE_HORDE, 1, 0, "", 4); puts(out);
    netLateJoinText(out, sizeof(out), NET_MODE_DEATHMATCH, 1, 1, "0:00 left", 0); puts(out);
    netLateJoinText(out, 12, NET_MODE_DEATHMATCH, 0, 0, "12:34 left", 0); puts(out);
    return 0;
}
''')
        exe = tmp / 'drive.exe'
        args = [gcc, '-std=c11', '-O1', '-fms-extensions', '-Wno-builtin-declaration-mismatch']
        args += ['-D' + v for v in ('GEVR=1', 'PLATFORM_64BIT=1', '_LANGUAGE_C=1', 'VERSION=2', 'VERSION_US=1', 'LANG_US=1')]
        args += ['-I' + str(ROOT / path) for path in ('.', 'port/include', 'include', 'src', 'src/game', 'port/src', 'port/src/net')]
        built = subprocess.run(args + [str(src), str(ROOT / 'port/src/net/net_match.c'), '-o', str(exe)],
                               capture_output=True, text=True)
        if built.returncode:
            return None, built.stderr[-1500:]
        ran = subprocess.run([str(exe)], capture_output=True, text=True, timeout=30)
        return ran.stdout.splitlines(), ''
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


def main():
    failed = []

    def check(label, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + label + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(label)

    said, why = words()
    want = ['JOINED IN PROGRESS, 3:20 LEFT', '3:20 LEFT - YOU PLAY NEXT ROUND', 'MATCH UNDER WAY - YOU PLAY NEXT ROUND',
            'JOINED IN PROGRESS', 'JOINED THE MISSION IN PROGRESS', 'JOINED IN PROGRESS - WAVE 4',
            'WAVE 4 UNDER WAY - YOU PLAY AFTER IT', 'MATCH OVER - YOU PLAY THE NEXT ONE', 'JOINED IN P']
    check('the words for every mode', said == want, why or f'{said}')

    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    root = Path(tempfile.mkdtemp(prefix='gevr-late-join-'))
    host, player = Copy(build, rom, root / 'host'), Copy(build, rom, root / 'player')
    (root / 'host' / 'goldeneye-vr.ini').write_text(INI.format(1))
    (root / 'player' / 'goldeneye-vr.ini').write_text(INI.format(1))
    both = [host, player]
    told_at = played = None
    try:
        host.start()
        wait(lambda: host.has('vr: session driven'), 90, [host])
        time.sleep(3)
        host.net('host deathmatch')
        check('the host hosts and opens the lobby', wait(lambda: host.has('net: Multiplayer server hosted on port')
                                                         and host.has('net: config applied: the pre-match lobby'), 90, [host]))
        host.net('start')
        check('the host starts the match with its bot', wait(lambda: 'look: player 0' in host.log(), 120, [host]))
        started = time.time()
        player.start()
        wait(lambda: player.has('vr: session driven'), 90, both)
        time.sleep(3)
        player.net('join 127.0.0.1')
        joined = wait(lambda: player.has('Connected! Assigned local slot'), 60, both)
        check('the player joins the running match', joined)
        if joined:
            told = wait(lambda: LINE.search(player.log()), 120, both)
            if told:
                told_at = LINE.search(player.log()).group(1).strip()
                played = time.time() - started
                shot = player.folder / 'shots' / 'late_join.bmp'
                (player.folder / 'gevr_script.txt').write_text('0 shot late_join\n')
                wait(lambda: shot.exists(), 20, both)
                print('   told:', told_at, f'({played:.0f} s after the start); shot {shot}')
            time.sleep(8)
        check('d. both copies ran to the end', host.alive() and player.alive())
    finally:
        for c in both:
            c.stop()

    keep_shots(root, 'late_join')
    pl, hl = player.log(), host.log()
    check('a. the joiner is told, with the time left', told_at is not None and re.fullmatch(
        r'(JOINED IN PROGRESS, \d+:\d\d LEFT|\d+:\d\d LEFT - YOU PLAY NEXT ROUND)', told_at or '') is not None,
        f'{told_at!r}, log in {root}')
    check('a. a shot of the joiner\'s screen', (player.folder / 'shots' / 'late_join.bmp').exists())
    m = re.search(r'(\d+):(\d\d) LEFT', told_at or '')
    if m:
        left = int(m.group(1)) * 60 + int(m.group(2))
        check('b. the time left is the match\'s (under its 5 minutes, the seconds played gone)',
              0 < left < 300 and (played is None or left <= 300 - played + 5), f'{left} s left, {played:.0f} s played')
    check('c. the host is never told', not LINE.search(hl))
    check('c. the joiner is told once', len(LINE.findall(pl)) == 1, f'{len(LINE.findall(pl))} times')
    print('PASS' if not failed else f'FAIL: {len(failed)} check(s) (logs in {root})')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
