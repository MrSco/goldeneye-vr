"""What player 1 can do, the second player at the same screen can too (#443's class).

Several of the port's per-player states were the machine's one player's: with two at one screen
the second had none. Found by going through every such check after #443; each here played on the
hidden, muted PC game with a real pad's buttons, player 1 on the keyboard:

d. Runway: the second player's pad skips the intro; they climb onto the tank, get in and drive
   it, get out, and then player 1 gets in and drives (player 2 stopped at its side as at a wall).
   A player who drops out in the tank leaves it: whoever joins in their place is on foot, and
   player 1 gets in;
e. Horde: a pad's START joins in the wave; the second player holds B at the shotgun and buys it
   (the hold read player 1's B: the prompt said HOLD B and nothing came), and player 1 after.

Needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM); gevr_run_tests.py gives both.
"""
# gevr_run_tests: hosts on the game's port
import math
import re
import sys
import time

from test_couch_kbm_play import BOOT, PARTY, later, play_all


TANKSHELLS = 32   # ITEM_TANKSHELLS (bondconstants.h)


def chooses(g, how, button, since):
    """player 2's Select Character, open as they come in, takes the one press"""
    if not g.check('their Select Character opens', g.wait(r'select character: slot 1 opens', 15, since)):
        return False
    g.press(button, 0)
    return g.check(f'{how} chooses their character', g.wait(r'select character: slot 1 chose', 8, since))


def tank(g):
    if not g.check('the party\'s missions', g.wait(r'couch co-op: 2 player', 120)):
        return
    time.sleep(3)
    g.put('gevr_level.txt', 'runway 0\n')
    g.wait(r'levelhook: runway', 5)
    time.sleep(1.5)
    g.press('key Return 100', 1)                # its briefing's START
    if not g.check('Runway\'s intro', g.wait(r'intro-mode: 0 -> 1 ', 120)):
        return
    since = len(g.log())
    for _ in range(4):                          # a caption of the intro each
        g.press('pad a 100', 1.0)
        if g.wait(r'intro-skip', 0.5, since):
            break
    g.check('player 2\'s pad skips the intro', g.wait(r'intro-skip', 1, since))
    if not g.check('they play', g.wait(r'intro-mode: \d+ -> 4', 120, since)):
        return
    g.cheat('invincible as1 invincible')
    for player, ahead, back, button in ((1, 'axis lefty -1', 'axis lefty 1', 'pad b 150'), (0, 'key W', 'key S', 'key E 150')):
        who = f'player {player + 1}'
        tank_at = re.findall(r'coop: tank tx: parked at (-?\d+),(-?\d+),(-?\d+)', g.log())
        x, z = (int(tank_at[-1][0]), int(tank_at[-1][2])) if tank_at else (14190, -4466)
        g.warp(f'as {player} at {x - 590} -614 {z} 270')
        ground = g.where()[player]
        up = ground
        for _ in range(8):                      # to its hatch, by where they are: a loaded machine walks another length
            left = x - up[0]
            if abs(left) < 60:
                break
            ms = max(80, min(1500, int(abs(left) * 1.8)))
            g.press(f'{ahead if left > 0 else back} {ms}', ms / 1000 + 0.6)
            up = g.where()[player]
        g.check(f'{who} climbs onto the tank', up[1] - ground[1] > 80, f'{ground[1]:.0f} -> {up[1]:.0f}')
        g.press(button, 3.0)                    # in, and settled in the seat
        before = g.where()
        g.press(f'{ahead} 2000', 3.0)
        after = g.where()
        gone = [abs(b[0] - a[0]) for a, b in zip(before, after)]
        since = len(g.log())
        g.press(button, 1.0)
        # its place as it is left, sent by whoever drove: in it, not walking on its deck
        parked = g.wait(r'coop: tank tx: parked at (-?\d+),', 3, since)
        g.check(f'{who} gets in, drives and gets out', gone[player] > 150 and parked and abs(int(parked[1]) - x) > 150,
                f'{gone[player]:.0f} on, {parked[0] if parked else "never drove"}')
        g.warp(f'as {player} at {x - 1500} -614 {z} 270')   # out of the other's way
    # player 2 gets in once more, and drops out there
    def board(player, ahead, back, button):
        parked = re.findall(r'coop: tank tx: parked at (-?\d+),(-?\d+),(-?\d+)', g.log())[-1]
        x, z = int(parked[0]), int(parked[2])
        g.warp(f'as {player} at {x - 590} -614 {z} 270')
        at = g.where()[player]
        for _ in range(8):
            left = x - at[0]
            if abs(left) < 60:
                break
            ms = max(80, min(1500, int(abs(left) * 1.8)))
            g.press(f'{ahead if left > 0 else back} {ms}', ms / 1000 + 0.6)
            at = g.where()[player]
        g.press(button, 3.0)
    board(1, 'axis lefty -1', 'axis lefty 1', 'pad b 150')
    since = len(g.log())
    g.put('gevr_net.txt', 'dropout 1\n')
    g.check('player 2 drops out in the tank and leaves it', g.wait(r'coop: player 1 left the tank with the game, [1-9]\d* shells', 8, since))
    time.sleep(2)
    since = len(g.log())
    g.press('pad start 2500', 3)                # held as they come in: no pause of theirs
    if g.check('a pad\'s START joins in their place', g.wait(r'asks to join as player 2', 5, since)):
        chooses(g, 'START', 'pad start 100', since)     # no pause either
        time.sleep(2)
        g.check('the START that joins, and the one that chooses, open no watch', 'watch: open' not in g.log()[since:])
        since = len(g.log())
        g.warp(f'as 1 at {x - 1500} -614 {z} 270')
        before = g.where()
        g.press('axis lefty -1 900', 1.8)
        after = g.where()
        gone = [math.hypot(b[0] - a[0], b[2] - a[2]) for a, b in zip(before, after)]
        g.cheat('as1 rounds28 candrop')
        held = g.wait(r'cheathook: candrop: player 1 may drop \d+ \(item (\d+)\)', 5, since)
        g.check('they hold a gun of their own, not the tank\'s', held and held[1] != str(TANKSHELLS), held and held[0])
        g.check('they are on foot, the tank where it was', len(gone) == 2 and gone[1] > 60 and not g.wait(r'coop: tank tx', 1, since),
                ', '.join(f'{d:.0f}' for d in gone))
        since = len(g.log())
        board(0, 'key W', 'key S', 'key E 150')
        g.cheat('as0 rounds28')                 # the shells the one before took are the tank's again
        rounds = g.wait(r'cheathook: rounds type 28: (\d+)', 5, since)
        g.check('with the tank\'s shells', rounds and int(rounds[1]) >= 25, rounds and rounds[0])
        g.press('key W 1500', 2.5)
        g.press('key E 150', 1.0)
        g.check('and player 1 gets in, drives and gets out', g.wait(r'coop: tank tx: parked at', 3, since))
    # joined quickly, the first press on their screen counts: joy.c saw a new pad only at its next
    # 120th poll, up to 2 s on, and an A before then was lost (two joins: other moments of the 120)
    for n in ('third', 'fourth'):
        since = len(g.log())
        g.put('gevr_net.txt', 'dropout 1\n')
        if not g.check('player 2 leaves again', g.wait(r'online seats cleared', 8, since)):
            return
        time.sleep(1.2 if n == 'third' else 2.1)
        since = len(g.log())
        g.press('pad start 100', 0)
        chooses(g, f'the {n} join: A, pressed at once,', 'pad a 100', since)


def horde(g):
    if not g.check('Horde on Facility', g.wait(r'horde: \d+ reachable station pads', 240)):
        return
    time.sleep(2)
    g.put('gevr_net.txt', 'wave\n')
    time.sleep(2)
    g.cheat('invincible')
    g.click(132, 894, 1)                        # Resume: the window is up through the setup
    g.press('key W 200', 1)                     # player 1 is on the keyboard
    since = len(g.log())
    g.press('pad start 2500', 3)                # held as they come in: not their folder too
    if not g.check('a pad\'s START joins', g.wait(r'p1 hand [1-9]', 15, since)):
        return
    if not chooses(g, 'A', 'pad a 100', since):
        return
    g.cheat('as1 invincible')
    pad = re.search(r'horde: station \d+, SHOTGUN: pad (\d+)', g.log())[1]
    away = re.search(r'horde: station \d+, (?!SHOTGUN)[^:]+: pad (\d+)', g.log())[1]
    for player, button in ((1, 'pad b'), (0, 'key E')):
        since = len(g.log())
        g.warp(f'as {player} {pad}')
        g.wait(rf'(?s).*horde: slot {player} at SHOTGUN(?!.*slot {player} leaves)', 5, since)   # in reach, and still
        g.press(f'{button} 30000', 0)           # until it is bought: 1.5 s of the game's time, however slow
        done = g.wait(r'horde: hold done.*', 28, since)
        g.press(f'{button} 1', 0.5)             # let go
        g.check(f'player {player + 1} holds B at the shotgun and has it',
                done and g.wait(rf'p{player} hand 15 ', 15, since), done[0] if done else 'no hold done')
        g.warp(f'as {player} {away}')           # the next one stands there, not on them


def main():
    return play_all([
        (tank, 'd', BOOT + ''.join(later(PARTY, 23000).splitlines(True)[:3]), None),
        (horde, 'e', '0 axis leftx 0 1\n', {
            'gevr_net.txt': 'host horde\n',
            'goldeneye-vr.ini': '[VR]\nFrameRate=60\nHordeStage=34\nHordeHouse=0\nHordeStartWave=10\n'}),
    ])


if __name__ == '__main__':
    sys.exit(main())
