"""Capture the flag online: two hidden copies of the PC game, every screen the same flags.
# gevr_run_tests: hosts on the game's port

Copy A hosts a deathmatch of Capture the flag on Bunker II with two Meat bots
(the Host button, through the gevr_net.txt test hook); copy B joins it as a
player; the game places them on even sides (A red, B blue) and refuses B's
ask for red (two humans against none), B READYs, and A STARTs from the
pre-match lobby. B's player is then
warped (gevr_warp.txt) onto the other side's flag, and home to its own base.
From their logs:

  a. both copies have the same bases and stand the flags at the same places
     (the host's bases: NET_MSG_CTF_STATE);
  b. the host, whose rules alone count, sees B's player take the flag and
     capture it (B's position as the host has it);
  c. B has every event the host logged, in order, with the same score
     (each event is sent as it happens);
  d. both copies still running.

The windows stay hidden and nothing goes online (GEVR_TEST_LOOPBACK=1, the
services' URLs at 127.0.0.1:9). Needs a PC build and the ROM.
"""
import os
import re
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from test_boot_straight import prepare
from test_split_playtest import find_build, find_rom

INI = ('[VR]\nFrameRate=60\nMpMode=0\nMpScenario=13\nMpMaxPlayers=4\nMpBotMode=2\nMpBotCount=2\nMpBotDifficulty=0\n'
       'MpStage=27\nMpLength=1\nMpLobby=1\nMpWarmup=0\n')
EVENT_RX = r'net: ctf%s: event (\d+): slot (-?\d+) (took|dropped|returned|CAPTURED|went home:) the (red|blue) flag \(score (\d+)-(\d+)\)'
BASES_RX = r'net: ctf: bases at (\S+) (\S+) (\S+) and (\S+) (\S+) (\S+)'


class Copy:
    def __init__(self, build, rom, folder):
        self.folder = folder
        self.cmd, self.env, self.flags = prepare(build, rom, folder, '0 axis leftx 0 1\n', {'goldeneye-vr.ini': INI})
        self.proc = None

    def start(self):
        out = open(self.folder / 'out.txt', 'wb')
        self.proc = subprocess.Popen(self.cmd, cwd=self.folder, env=self.env, stdout=out, stderr=subprocess.STDOUT,
                                     creationflags=self.flags)

    def alive(self):
        return self.proc is not None and self.proc.poll() is None

    def log(self):
        p = self.folder / 'gevr.log'
        return p.read_text(encoding='utf-8', errors='replace') if p.exists() else ''

    def has(self, text):
        return text in self.log()

    def hook(self, name, words):
        """a test hook file once the last is taken (the game deletes it when read), written aside and renamed in"""
        end = time.time() + 10
        while (self.folder / name).exists() and time.time() < end:
            time.sleep(0.1)
        tmp = self.folder / (name + '.tmp')
        tmp.write_text(words + '\n')
        os.replace(tmp, self.folder / name)

    def stop(self):
        if self.alive():
            self.proc.kill()
            self.proc.wait(10)


def wait(cond, secs, copies):
    end = time.time() + secs
    while time.time() < end:
        if cond():
            return True
        if not all(c.alive() for c in copies):
            return False
        time.sleep(0.25)
    return False


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    root = Path(tempfile.mkdtemp(prefix='gevr-ctf-sync-'))
    host, player = Copy(build, rom, root / 'host'), Copy(build, rom, root / 'player')
    both = [host, player]
    failed = []
    slot = side = None

    def check(label, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + label + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(label)

    try:
        host.start()
        wait(lambda: host.has('vr: session driven'), 90, [host])
        time.sleep(3)
        host.hook('gevr_net.txt', 'host deathmatch')
        check('the host hosts and opens the lobby', wait(lambda: host.has('net: Multiplayer server hosted on port') and host.has('net: config applied: the pre-match lobby'), 90, [host]))
        player.start()
        wait(lambda: player.has('vr: session driven'), 90, both)
        time.sleep(3)
        player.hook('gevr_net.txt', 'join 127.0.0.1')
        joined = wait(lambda: player.has('Connected! Assigned local slot'), 60, both)
        check('the player joins', joined)
        if joined:
            slot = int(re.search(r'Connected! Assigned local slot: (\d+)', player.log()).group(1))
            time.sleep(8)   # the player loads the lobby
            # the game places each human (the host first: red); asking for red would make it 2 v 0
            player.hook('gevr_net.txt', 'team 0')
            time.sleep(1)
            player.hook('gevr_net.txt', 'play')
            time.sleep(2)
            host.hook('gevr_net.txt', 'start')
            rx = rf'ctf: slot {slot} \(side (\d)\) starts at pad'
            placed = wait(lambda: re.search(rx, player.log()) and re.search(BASES_RX, host.log())
                          and re.search(r'ctf: the blue flag stands at', player.log()), 150, both)
            check('the match starts with flags on the player', placed)
            if placed:
                side = int(re.search(rx, player.log()).group(1))
                bases = [float(v) for v in re.search(BASES_RX, host.log()).groups()]
                theirs, mine = bases[3 * (1 - side):3 * (2 - side)], bases[3 * side:3 * side + 3]
                time.sleep(10)   # the bots leave their bases
                took = rf'net: ctf: event \d+: slot {slot} took'
                for _ in range(6):   # onto the other flag: a bot may be standing on it yet
                    player.hook('gevr_warp.txt', f'at {theirs[0]:.0f} {theirs[1]:.0f} {theirs[2]:.0f} 0')
                    if wait(lambda: re.search(took, host.log()), 3, both):
                        break
                time.sleep(1.0)
                player.hook('gevr_warp.txt', f'at {mine[0]:.0f} {mine[1]:.0f} {mine[2]:.0f} 0')
                wait(lambda: re.search(rf'net: ctf: event \d+: slot {slot} CAPTURED', host.log()), 6, both)
                time.sleep(3)   # the last message reaches the player
        check('d. both copies still running', host.alive() and player.alive())
    finally:
        for c in both:
            c.stop()

    hl, pl = host.log(), player.log()
    placed = re.findall(r'teams: .+? \(slot (\d)\) placed on (red|blue)', hl)
    check('the game places the humans on even sides', ('0', 'red') in placed and (str(slot), 'blue') in placed, str(placed))
    check("B's ask for red is refused: the sides would be uneven", re.search(
        rf'teams: .+? \(slot {slot}\) may not join red: the sides would be uneven', hl) and side == 1, f'side {side}')
    hb, pb = re.search(BASES_RX, hl), re.search(BASES_RX, pl)
    check('a. the same bases on both', hb and pb and hb.groups() == pb.groups(),
          f'host {hb.groups() if hb else None}, player {pb.groups() if pb else None}')
    stands = [re.findall(r'ctf: the (red|blue) flag stands at (\S+ \S+ \S+)', t) for t in (hl, pl)]
    check('a. and the flags at the same places', len(stands[0]) == 2 and sorted(stands[0]) == sorted(stands[1]), str(stands))
    host_events = re.findall(EVENT_RX % '', hl)
    player_events = re.findall(EVENT_RX % ' rx', pl)
    flag = ('red', 'blue')[1 - side] if side is not None else None
    check("b. the host has the player take the other side's flag",
          any(e[1] == str(slot) and e[2] == 'took' and e[3] == flag for e in host_events), str(host_events))
    caps = [e for e in host_events if e[1] == str(slot) and e[2] == 'CAPTURED']
    check('b. and capture it, a point for its side', caps and caps[0][4 + (side or 0)] == '1', str(caps))
    check('c. the player has every event of the host\'s, in order, the same score',
          host_events and player_events == host_events, f'host {host_events}, player {player_events}')
    print('PASS' if not failed else f'FAIL: {len(failed)} check(s) (logs in {root})')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
