"""Catch Oddjob online: two hidden copies of the PC game, every screen the same round.
# gevr_run_tests: hosts on the game's port

Copy A hosts a deathmatch of Catch Oddjob with two Hard bots (the Host button,
through the gevr_net.txt test hook); copy B joins it as a player, READYs, and A
STARTs from the pre-match lobby. Then, from their logs:

  a. A runs rounds, and B has each of them as A said it: the same round numbers
     with the same Oddjob, in the same order (NET_MSG_CATCH_STATE);
  b. on B, each round's Oddjob wears Oddjob's body (front.c's row 10), the
     body following the host's round (net_core.c gevrNetSlotChr);
  c. on both, every kill is of the Oddjob of its round, by a hunter (on the
     player a copy's death can land just after the host's next round began);
  d. the player kills its copy of a caught Oddjob, once: the host's next
     round starts at the catch, and the copy's death (its owner's report) was
     refused by the new round's damage rule and retried every frame
     (2026-12-04; bondview2.c g_gevrNetOwnerDeath);
  e. both copies still running.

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

ODDJOB_ROW = 10   # front.c mp_chr_setup's Oddjob
INI = ('[VR]\nFrameRate=60\nMpMode=0\nMpScenario=12\nMpBotMode=2\nMpBotCount=2\nMpBotDifficulty=3\n'
       'MpStage=27\nMpLength=1\nMpLobby=1\nMpWarmup=0\n')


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

    def hooks(self):
        """the hook lines (vr_menus.cpp vr_log: vr_debug.txt, not gevr.log)"""
        p = self.folder / 'vr_debug.txt'
        return p.read_text(encoding='utf-8', errors='replace') if p.exists() else ''

    def net(self, words):
        """gevr_net.txt once the last is taken (the game deletes it when read), written aside and renamed in"""
        end = time.time() + 10
        while (self.folder / 'gevr_net.txt').exists() and time.time() < end:
            time.sleep(0.1)
        tmp = self.folder / 'gevr_net.txt.tmp'
        tmp.write_text(words + '\n')
        os.replace(tmp, self.folder / 'gevr_net.txt')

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
        time.sleep(0.5)
    return False


def kills_by_round(text):
    """the kills, each with the Oddjobs of its round and the one before (the round lines in log order)"""
    events = [(m.start(), 'round', int(m.group(1)))
              for m in re.finditer(r'catch: round \d+, slot (-?\d+) is Oddjob', text)]
    events += [(m.start(), 'kill', (int(m.group(1)), int(m.group(2))))
               for m in re.finditer(r'net: kill: player (\d+) killed player (\d+)', text)]
    oddjob, last, out = None, None, []
    for _, kind, value in sorted(events):
        if kind == 'round':
            oddjob, last = value, oddjob
        else:
            out.append((value, (oddjob, last)))
    return out


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    root = Path(tempfile.mkdtemp(prefix='gevr-catch-sync-'))
    host, player = Copy(build, rom, root / 'host'), Copy(build, rom, root / 'player')
    both = [host, player]
    failed = []

    def check(label, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + label + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(label)

    try:
        host.start()
        wait(lambda: host.has('vr: session driven'), 90, [host])
        time.sleep(3)
        host.net('host deathmatch')
        check('the host hosts and opens the lobby', wait(lambda: host.has('net: Multiplayer server hosted on port') and host.has('net: config applied: the pre-match lobby'), 90, [host]))
        player.start()
        wait(lambda: player.has('vr: session driven'), 90, both)
        time.sleep(3)
        player.net('join 127.0.0.1')
        joined = wait(lambda: player.has('Connected! Assigned local slot'), 60, both)
        check('the player joins', joined)
        if joined:
            time.sleep(8)   # the player loads the lobby
            player.net('play')
            time.sleep(2)
            host.net('start')
            # two Hard bots let about one Oddjob in three escape its 60 s: play on (five rounds at
            # most) until two were caught, for d.'s copy kills
            started = wait(lambda: re.search(r'catch: round 3, ', host.log()) is not None
                           and host.log().count(') caught after') >= 2, 330, both)
            check('the host runs three rounds, two Oddjobs caught', started,
                  f'{host.log().count(") caught after")} caught, {host.log().count(") escaped")} escaped')
            time.sleep(4)
        check('e. both copies still running', host.alive() and player.alive())
    finally:
        for c in both:
            c.stop()

    hl, pl = host.log(), player.log()
    host_rounds = [(int(r), int(s)) for r, s in re.findall(r'catch: round (\d+), slot (-?\d+) is Oddjob \(last', hl)]
    player_rounds = [(int(r), int(s)) for r, s in re.findall(r'catch: round (\d+), slot (-?\d+) is Oddjob \(\d+ ms\)', pl)]
    check('a. the player has the host\'s rounds, in order', len(host_rounds) >= 3 and player_rounds[:len(host_rounds)]
          == host_rounds[:len(player_rounds)] and len(player_rounds) >= len(host_rounds) - 1,
          f'host {host_rounds}, player {player_rounds}')
    dressed = {int(s) for s, c in re.findall(r'mp body: slot (\d) is now character (\d+)', pl) if int(c) == ODDJOB_ROW}
    check("b. on the player, each round's Oddjob wears Oddjob's body",
          {s for _, s in player_rounds[:-1]} <= dressed, f'dressed {sorted(dressed)}')
    for name, text in (('host', hl), ('player', pl)):
        kills = kills_by_round(text)
        wrong = [k for k in kills if k[0][1] not in k[1] or k[0][0] == k[0][1]]
        check(f'c. {name}: every kill is of its round\'s Oddjob', not wrong, f'{len(kills)} kills, wrong {wrong}')
    host_kills = len(re.findall(r'net: kill: player \d+ killed player \d+', hl))
    player_kills = len(re.findall(r'net: kill: player \d+ killed player \d+', pl))
    retries = len(re.findall(r'net: copy \d+: owner dead, copy alive', pl))
    check('d. the player kills each copy once', host_kills >= 2 and retries <= host_kills and player_kills >= host_kills - 1,
          f'host {host_kills} kills, player {player_kills}, {retries} copy kills')
    print('PASS' if not failed else f'FAIL: {len(failed)} check(s) (logs in {root})')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
