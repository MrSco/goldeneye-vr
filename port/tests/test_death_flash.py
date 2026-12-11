"""A kill landing mid-flash leaves no white over the dying view (#404): two hidden copies.
# gevr_run_tests: hosts on the game's port

GoldenEye's hit flash is white (bondview.c g_DamageTypes). The cartridge stops drawing it at
death but lets its show time run, and online a hit counts 15 ticks after the last
(bondview2.c gevrNetHitCounts; the cartridge waited the flash out), so a kill could land
mid-flash and freeze the last hit's white over the death until the show time ran out, then
it vanished: the reporter's "flashbang".

Copy A hosts a deathmatch (as test_kill_feed_sync.py), B joins, A STARTs. Then a copy is hurt
to low health ("hurt85", the cheat hook bondview2.c gevrCheatProbe), takes a small hit
("hurt5") and, a few ticks into its flash, dies ("fade die": the colour fade logged just
before the death), and the fade is logged twice more over the next half second:

  a. the hit's flash was on screen when the kill landed (white, above 0);
  b. after the death, before the red blood (the death's own fade), the screen has no colour.

The hook is read four times a second, so the gap between the hit and the kill is a quarter
or half second (15 or 30 ticks: inside the low-health flash's 40, past the online immunity). A try whose
kill missed the flash (or didn't count) is played again, on the other copy.
The windows stay hidden and nothing goes online (GEVR_TEST_LOOPBACK=1). Needs a PC build and
the ROM.
"""
import re
import sys
import tempfile
import time
from pathlib import Path

from test_ctf_sync import Copy, wait
from test_split_playtest import find_build, find_rom

INI = ('[VR]\nFrameRate=60\nMpMode=0\nMpScenario=0\nMpMaxPlayers=2\nMpBotMode=0\nMpBotCount=0\nMpBotDifficulty=0\n'
       'MpStage=27\nMpLength=1\nMpLobby=1\nMpWarmup=0\n')
FADE_RX = r'cheathook: fade (\d+),(\d+),(\d+) ([\d.]+), show time (-?\d+), dead (\d), red blood (\d), fading (\d)'


class FlashCopy(Copy):
    def __init__(self, build, rom, folder, name):
        super().__init__(build, rom, folder)
        (folder / 'goldeneye-vr.ini').write_text(INI + f'PlayerName={name}\n')

    def fades(self):
        return [tuple(float(g) for g in m.groups()) for m in re.finditer(FADE_RX, self.log())]


def attempt(copy):
    """one hit then a kill mid-flash on this copy: (the fade at the kill, the fades after it) or None"""
    before = len(copy.fades())
    # down to low health first, its flash over: the flash then lasts 40 ticks, not 17 (the
    # damage types run longer the lower the health), the window a kill lands in
    copy.hook('gevr_cheat.txt', 'hurt85')
    time.sleep(1.5)
    copy.hook('gevr_cheat.txt', 'hurt5')
    time.sleep(0.45)
    copy.hook('gevr_cheat.txt', 'fade die')
    time.sleep(0.2)
    copy.hook('gevr_cheat.txt', 'fade')
    time.sleep(0.3)
    copy.hook('gevr_cheat.txt', 'fade')
    if not wait(lambda: len(copy.fades()) >= before + 3, 10, [copy]):
        return None
    at, *after = copy.fades()[before:before + 3]
    return at, after


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    root = Path(tempfile.mkdtemp(prefix='gevr-death-flash-'))
    host, player = FlashCopy(build, rom, root / 'host', 'Alec'), FlashCopy(build, rom, root / 'player', 'Boris')
    both = [host, player]
    failed = []
    tries = []

    def check(label, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + label + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(label)

    try:
        host.start()
        wait(lambda: host.has('vr: session driven'), 90, [host])
        time.sleep(3)
        host.hook('gevr_net.txt', 'host deathmatch')
        check('the host hosts and opens the lobby', wait(lambda: host.has('net: Multiplayer server hosted on port')
                                                         and host.has('net: config applied: the pre-match lobby'), 90, [host]))
        player.start()
        wait(lambda: player.has('vr: session driven'), 90, both)
        time.sleep(3)
        player.hook('gevr_net.txt', 'join 127.0.0.1')
        joined = wait(lambda: player.has('Connected! Assigned local slot'), 60, both)
        check('the player joins', joined)
        if joined:
            time.sleep(8)   # the player loads the lobby
            player.hook('gevr_net.txt', 'play')
            time.sleep(2)
            host.hook('gevr_net.txt', 'start')
            started = wait(lambda: host.has('round: loaded, into play'), 150, both)
            check('the match starts', started)
            if started:
                time.sleep(8)   # the player's stage too, past the start
                for copy in (host, player, host, player):
                    result = attempt(copy)
                    tries.append(result)
                    if result and result[0][3] > 0 and result[0][5] == 0 and all(f[5] for f in result[1]):
                        break   # the kill landed mid-flash: the case
                    time.sleep(9)   # a missed try's copy respawns (or its hit's flash ends)
        check('both copies still running', host.alive() and player.alive())
    finally:
        for c in both:
            c.stop()

    case = next((t for t in tries if t and t[0][3] > 0 and t[0][5] == 0 and all(f[5] for f in t[1])), None)
    check('a. a kill landed while the hit flash was on screen', case is not None, f'tries {tries}')
    if case:
        at, after = case
        dying = [f for f in after if not f[6] and not f[7]]   # before the red blood and the death fade
        check('a. the flash was white', at[:3] == (255.0, 255.0, 255.0), f'at the kill {at}')
        check('b. no colour over the dying view', dying and all(f[3] == 0 for f in dying),
              f'after the kill {after} (before the fix the flash froze at {at[3]:.3f})')
    print('PASS' if not failed else f'FAIL: {len(failed)} check(s) (logs in {root})')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
