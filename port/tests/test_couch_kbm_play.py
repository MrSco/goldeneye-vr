"""Couch co-op as it is played on a PC: the keyboard and mouse one player, a gamepad the other (#443).

The split screen's play tests had two gamepads with the buttons they came with, so none of this
showed until a player reported it on v0.6.6. The hidden, muted PC game plays Dam for two, three
copies at once, by real keys, mouse and pad buttons:

a. controls: each device plays its own player; Fire rebound on the Controls page with the second
   player's pad is that pad's, not the keyboard player's; a player who is down cannot fire or walk
   while the other does both, whichever is down;
b. the fight: a slap lands on the player in front and not on the one behind; a guard shooting at
   player 2, player 1 the length of the level away, is heard; a gun a teammate dropped is taken
   looking down at it;
c. again: Leave party, and the game that starts after it opens on Coop Campaign, on the row for this screen, whose
   first press goes to the join page; the second party has the watch's options as they were saved
   (a folder of the player's own: Dam done, auto-aim, look ahead and the ammo count off, so a
   folder made anew would show), and Dam's time is still in it.

Needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM); gevr_run_tests.py gives both.
"""
import math
import os
import re
import shutil
import signal
import struct
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

from test_boot_straight import logs, prepare
from test_split_playtest import find_build, find_rom

# to Multiplayer and its Coop Campaign with the pointer (a tap of Down goes as far as the frames
# take it: a loaded machine stopped on Select Mission); then the pointer waits over Dam's picture
BOOT = '''0 axis leftx 0 1
4500 wait after menu=1 sched
6000 key Return 100
6500 wait after menu=2 sched
8000 key Return 100
8500 wait after menu=3 sched
10000 key Return 100
10500 wait after menu=4 sched
12000 key Return 100
12500 wait after menu=5 sched
14000 key Return 100
14500 wait after menu=6 sched
15500 mouse 490 780
15800 mouse 491 781
17000 key Q 100
17500 wait multiplayer: folder open
18500 mouse 452 639
18800 mouse 453 640
20000 key Q 100
20500 wait folder: rows on page 8:
21000 mouse 200 250
21300 mouse 201 251
'''
# the Coop Campaign page's On This Screen, the pad joins, the party's Dam
PARTY = '''0 key Return 100
3000 pad a 100
5000 key Return 100
8000 key Q 100
11000 key Q 100
14000 key Q 100
17000 key Return 100
'''
OPTIONS = r'test-options: stage 33 look 1 autoaim 0 toggle 0 sight 1 ahead 0 ammo 0, folder 0'


def folder_crc(data):
    """a save folder's two checksums (src/game/crc.c, src/random.c)"""
    mask, state, shift, sums = (1 << 64) - 1, 0x8F809F473108B3C1, 0, []
    for order, step in ((data, 7), (data[::-1], 3)):
        total = 0
        for byte in order:
            s = (state + (byte << (shift & 15))) & mask
            v = ((s << 63 & mask) >> 31 | (s << 31 & mask) >> 32) ^ (s << 44 & mask) >> 32
            state = v ^ (v >> 20 & 0xfff)
            total ^= state & 0xffffffff
            shift += step
        sums.append(total)
    return struct.pack('<II', *sums)


def played_save():
    """eeprom.bin with folder 1 played: Dam's Agent time a minute, its options OPTIONS' (file.h save_data)"""
    head = bytes([0x42]) + bytes(23)
    save = folder_crc(head) + head
    for slot in range(5):
        folder = bytearray(88)
        folder[0] = (0x00, 0x21, 0x42, 0x63, 0x88)[slot]   # as the game writes them: folder, Bond; the spare
        folder[2] = folder[3] = 0xff
        folder[4] = 0x09 if slot == 0 else 0x3b
        if slot == 0:
            folder[10] = 60 >> 2
        save += folder_crc(bytes(folder)) + folder
    return save + bytes(2048 - len(save))


def later(script, ms):
    return ''.join(f'{int(line.split(" ", 1)[0]) + ms} {line.split(" ", 1)[1]}\n' for line in script.splitlines())


def alive(pid):
    if os.name == 'nt':
        listed = subprocess.run(['tasklist', '/FI', f'PID eq {pid}', '/NH'], capture_output=True, text=True).stdout
        return str(pid) in listed
    try:
        os.kill(pid, 0)
        return True
    except OSError:
        return False


class Game:
    """a copy of the PC game in a folder of its own, played by its input files"""

    def __init__(self, build, rom, script, name, files=None, args=()):
        self.folder = Path(tempfile.mkdtemp(prefix=f'gevr-couch-{name}-'))
        self.name, self.results = name, []
        self.cmd, self.env, self.flags = prepare(build, rom, self.folder, script, files)
        (self.folder / 'goldeneye.ini').write_text('[Video]\nDefaultWidth=1280\nDefaultHeight=720\nDefaultFullscreen=0\n')
        self.env.update(SDL_AUDIODRIVER='dummy', GEVR_TEST_TICKS='1')
        self.restarted = False
        self.out = open(self.folder / 'out.txt', 'ab')
        self.game = subprocess.Popen(self.cmd + ['--no-launcher', *args], cwd=self.folder, env=self.env, stdin=subprocess.DEVNULL,
                                     stdout=self.out, stderr=subprocess.STDOUT, creationflags=self.flags)

    def log(self):
        """gevr.log alone, which only grows until the next start (the output beside it holds the same lines)"""
        path = self.folder / 'gevr.log'
        return path.read_text(errors='replace') if path.exists() else ''

    def check(self, label, ok, detail=''):
        self.results.append((f'{self.name}. {label}', bool(ok), detail))
        return bool(ok)

    def put(self, name, text):
        for _ in range(100):          # the last one is read first
            if not (self.folder / name).exists():
                break
            time.sleep(0.1)
        (self.folder / (name + '.new')).write_text(text)
        (self.folder / (name + '.new')).replace(self.folder / name)

    def taken(self, name, seconds=15):
        """the game has read that file (it deletes it): what is timed starts then, not as it was written. On a
        loaded machine a second went by first, and player 1 fired before the cheat put them down (2026-12-24)"""
        end = time.monotonic() + seconds
        while (self.folder / name).exists() and time.monotonic() < end and self.game.poll() is None:
            time.sleep(0.02)
        if (self.folder / name).exists() and self.game.poll() is None:
            self.check(f'the game reads {name} within {seconds} s', False)

    def wait(self, pattern, seconds, since=0):
        end = time.monotonic() + seconds
        while time.monotonic() < end and (self.restarted or self.game.poll() is None):
            found = re.search(pattern, self.log()[since:])
            if found:
                return found
            time.sleep(0.2)
        return None

    def press(self, command, seconds=1.5):
        self.put('gevr_script.txt', f'0 {command}\n')
        self.taken('gevr_script.txt')
        time.sleep(seconds)

    def click(self, x, y, seconds=0.8):
        """on the panel, in the 1280x720 window"""
        self.put('gevr_script.txt', f'0 point {x} {y}\n150 click 60\n')
        self.taken('gevr_script.txt')
        time.sleep(seconds)

    def cheat(self, words, seconds=1.0):
        self.put('gevr_cheat.txt', words)
        self.taken('gevr_cheat.txt')
        time.sleep(seconds)

    def warp(self, words):
        since = len(self.log())
        self.put('gevr_warp.txt', words)
        done = self.wait(r'warphook: .*tick', 5, since)
        if done:
            self.landed(int(words.split()[1]) if words.startswith('as ') else 0)
        return done

    def landed(self, player, seconds=15):
        """a warp keeps the height they had, and they come down to the floor from it: wait until they stand.
        A second was not enough on a loaded machine (2026-12-24): player 1 pressed B at a Horde station
        332 above it, and a hold begun out of reach buys nothing"""
        end, last = time.monotonic() + seconds, None
        while time.monotonic() < end and self.game.poll() is None:
            at = self.where()
            if len(at) > player:
                if last is not None and abs(at[player][1] - last) < 2:
                    return True
                last = at[player][1]
        return False

    def rounds(self):
        found = re.findall(r'test-rounds: game \d+ p0 (-?\d+) -?\d+ p1 (-?\d+)', self.log())
        return tuple(int(n) for n in found[-1]) if found else (None, None)

    def health(self):
        found = re.findall(r'test-health: game \d+ p0 (-?\d+) p1 (-?\d+)', self.log())
        return tuple(int(n) for n in found[-1]) if found else (None, None)

    def where(self):
        since = len(self.log())
        self.cheat('as0 where as1 where', 0.3)
        self.wait(r'(?s)where: at.*where: at', 5, since)
        return [tuple(float(v) for v in m) for m in
                re.findall(r'where: at (-?\d+) (-?\d+) (-?\d+) (-?[\d.]+)', self.log()[since:])][:2]

    def fires(self, command):
        """who fired: the players whose rounds went down by it (a button may reload as well, at once)"""
        rounds = [self.rounds()]
        since = len(self.log())
        self.press(command)
        rounds += [tuple(int(n) for n in m) for m in
                   re.findall(r'test-rounds: game \d+ p0 (-?\d+) -?\d+ p1 (-?\d+)', self.log()[since:])]
        who = [i for i in (0, 1) if any(b[i] < a[i] for a, b in zip(rounds, rounds[1:]))]
        return who, ' -> '.join(f'{a}/{b}' for a, b in rounds)

    def walks(self, command):
        """who walked by it, more than a step"""
        before = self.where()
        self.press(command, 1.8)
        after = self.where()
        moved = [math.hypot(b[0] - a[0], b[2] - a[2]) for a, b in zip(before, after)]
        return [i for i, d in enumerate(moved) if d > 60], ', '.join(f'{d:.0f}' for d in moved)

    def playing(self, seconds=240, since=0):
        found = self.wait(r'p0 hand 5 body 5 watch 0 p1 hand 5 body 5', seconds, since) and \
            self.wait(r'intro-mode: \d+ -> 4', 120, since)
        self.check('the party is on Dam', found)
        time.sleep(1)
        return found

    def end_restarted(self):
        """the run the game started by itself, no child of ours: its process is in its lock file"""
        pid = int((self.folder / 'gevr_run.lock').read_text().split()[0])
        self.put('gevr_script.txt', '0 quit\n')
        for _ in range(40):
            if not alive(pid):
                return
            time.sleep(0.5)
        os.kill(pid, signal.SIGTERM)
        time.sleep(1)

    def end(self):
        if self.restarted:
            self.end_restarted()
            self.out.close()
            return
        if self.game.poll() is None:
            self.put('gevr_script.txt', '0 quit\n')
            try:
                self.game.wait(15)
            except subprocess.TimeoutExpired:
                self.game.kill()
        self.game.wait()
        self.out.close()


def controls(g):
    if not g.playing():
        return
    g.cheat('invincible as1 invincible')        # the guards, and each other's shots
    who, detail = g.fires('key Space 120')
    g.check('the keyboard fires player 1\'s gun alone', who == [0], detail)
    who, detail = g.fires('axis righttrigger 1 120')
    g.check('the pad fires player 2\'s gun alone', who == [1], detail)
    # the panel: Controls, Gamepad, Fire's button, then the pad's B; Resume
    g.press('key F10 100', 1.2)
    for x, y in ((215, 215), (348, 262), (299, 503)):
        g.click(x, y)
    g.press('pad b 100', 0.8)
    g.click(132, 894)
    g.cheat('maxammo as1 maxammo')
    who, detail = g.fires('pad b 120')
    g.check('Fire rebound with player 2\'s pad fires player 2\'s gun alone', who == [1], detail)
    who, detail = g.fires('key Space 120')
    g.check('and the keyboard still player 1\'s', who == [0], detail)
    for down in (0, 1):
        up = 1 - down
        fire = ('key Space 120', 'pad b 120')
        walk = ('key S 900', 'axis lefty 1 900')
        g.warp(f'as {up} front {down} 500')     # not beside: nobody is revived meanwhile
        since = len(g.log())
        g.cheat(f'as{down} down')
        g.check(f'player {down + 1} goes down', g.wait(rf'coop: local slot {down} is down', 5, since))
        who, detail = g.fires(fire[down])
        g.check(f'player {down + 1} down: their fire does nothing', who == [], detail)
        who, detail = g.walks(walk[down])
        g.check(f'player {down + 1} down: they cannot walk', down not in who, detail)
        who, detail = g.fires(fire[up])
        g.check(f'player {down + 1} down: player {up + 1} fires', who == [up], detail)
        who, detail = g.walks(walk[up])
        g.check(f'player {down + 1} down: player {up + 1} walks', who == [up], detail)
        since = len(g.log())
        g.warp(f'as {up} front {down} 70')
        g.check(f'player {down + 1} is revived', g.wait(rf'coop: local slot {down} is up', 15, since))
        time.sleep(1)


def fight(g):
    if not g.playing():
        return
    g.press('key G 100')                        # their guns away: fists
    g.warp('as 1 slot 0 900')                   # out of reach, or player 1 takes it as it falls
    g.press('pad rightstick 100')
    g.wait(r'drop: drop \d+ (rests|of player 1 .* rests)', 5)
    for place, word, hit in (('slot', 'behind', False), ('front', 'in front', True)):
        g.warp(f'as 1 {place} 0 70')
        before = g.health()
        g.press('key Space 120', 2.2)
        after = g.health()
        g.check(f'player 1 slaps, player 2 {word}: {"hit" if hit else "not hit"}', (after[1] < before[1]) == hit, f'{before} -> {after}')
    g.cheat('invincible as1 invincible')
    # player 2's gun, where it fell; player 1 looks at their feet with the mouse and stands over it
    lies = re.findall(r'drop: drop (\d+) of player 1 .* spawned at (-?[\d.]+) (-?[\d.]+) (-?[\d.]+)', g.log())
    rests = lies and (re.findall(rf'drop: drop {lies[-1][0]} rests at (-?[\d.]+) (-?[\d.]+) (-?[\d.]+)', g.log()) or [lies[-1][1:]])
    if g.check('player 2 dropped their gun', lies):
        g.put('gevr_script.txt', '0 capture\n300 move 0 30 60\n1500 shot feet\n')
        g.wait(r'wrote shots.feet', 15)
        since = len(g.log())
        g.warp('as 0 at {} {} {} 0'.format(*rests[-1]))
        g.check('player 1 takes the gun player 2 dropped, looking down at it',
                g.wait(rf'drop: drop {lies[-1][0]} (?:taken here by|granted to|given to) player 0', 5, since), str(rests[-1]))
    g.warp('as 1 guard 500')
    g.warp('as 0 at 1048 -522 -7330 180')       # the jetty, 300 m off
    since = len(g.log())
    g.press('axis righttrigger 1 300')
    heard = g.wait(r'gunshot: guard \d+ hand \d\'s shot \d+ is heard here, volume (\d+)', 20, since)
    time.sleep(3)
    volumes = [int(v) for v in re.findall(r'is heard here, volume (\d+)', g.log()[since:])]
    g.check('a guard shooting at player 2 is heard, player 1 far off', heard and max(volumes) > 5000, str(volumes[:6]))


def again(g):
    if not g.playing():
        return
    g.check('the watch\'s options are the save\'s', g.wait(OPTIONS, 2))
    # the game starts itself again, with the script it was given: Q on the page it opens on
    (g.folder / 'script.txt').write_text(later('0 axis leftx 0 1\n' + PARTY.replace('Return', 'Q', 1), 6000))
    g.press('key F10 100', 1.5)
    g.click(1056, 894, 1.5)                     # Leave party..., Leave
    g.click(966, 518, 1.0)
    try:
        g.game.wait(20)
    except subprocess.TimeoutExpired:
        g.check('Leave party ends the game for its restart', False)
        return
    g.restarted = True
    g.check('it opens on Coop Campaign, on this screen', g.wait(r'resume: restarted to online, to coop-here', 60))
    if g.playing():                           # by On This Screen, the row it is on
        options = g.wait(r'test-options: stage 33 .*', 5)
        g.check('the second party has the options as saved', g.wait(OPTIONS, 2), options[0] if options else '')
        kept = (g.folder / 'eeprom.bin').read_bytes()
        mine = [kept[a:a + 96] for a in range(32, 512, 96) if kept[a + 8] & 0x87 == 0]
        g.check('and the folder still has Dam\'s time and those options',
                len(mine) == 1 and mine[0][18] == 15 and mine[0][12] & 0x3f == 9, str([m[8:20].hex() for m in mine]))


def play_all(plays):
    """each (play, name, script, files[, the game's arguments]), a game of its own, at once; their checks printed"""
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    games = []

    def run(play, name, script, files, args=()):
        game = Game(build, rom, script, name, files, args)
        games.append(game)
        try:
            play(game)
        except Exception as e:                  # its thread's: said, and failed, here
            game.check(f'{play.__name__} ran to its end', False, repr(e))
        finally:
            game.end()

    threads = [threading.Thread(target=run, args=a) for a in plays]
    for t in threads:
        t.start()
    for t in threads:
        t.join()
    bad = 0
    for game in sorted(games, key=lambda g: g.name):
        failed = [r for r in game.results if not r[1]]
        bad += len(failed)
        for label, ok, detail in game.results:
            print(('PASS ' if ok else 'FAIL ') + label + (f' ({detail})' if detail else ''))
        if failed or not game.results:
            bad += not game.results
            print(f'  its folder: {game.folder}')
        else:
            shutil.rmtree(game.folder, ignore_errors=True)
    print('PASS' if not bad else f'{bad} FAILED')
    return 1 if bad else 0


def main():
    script = BOOT + later(PARTY, 23000)
    plays = [(controls, 'a', script, None), (fight, 'b', script, None), (again, 'c', script, {'eeprom.bin': played_save()})]
    return play_all([p for p in plays if not sys.argv[1:] or p[1] in sys.argv[1:]])     # "b": that one


if __name__ == '__main__':
    sys.exit(main())
