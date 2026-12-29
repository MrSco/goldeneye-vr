"""Mute everyone (Options > Voice, the pause window's players, the lobby's Sound page): two hidden copies of the PC game.
# gevr_run_tests: hosts on the game's port

Copy A hosts a deathmatch (the gevr_net.txt test hook, Couch voice: everyone at
full volume), copy B joins it. Both talk on an open mic: GEVR_TEST_MIC_TONE puts a
tone in the dummy audio driver's silent capture. B has Mute everyone on
(MuteOthers=1). From their logs' ten-second voice counts:

  a. both send their voice;
  b. A hears B: the others' voices are loud in A's mix;
  c. B hears no one: its mix has no other voice at all, and says why;
  d. so Mute everyone silences B's own speakers only (B is still heard, b).

Mutation: drop Mute everyone's gain (net_voice.c netVoiceMix) and c fails.
The windows stay hidden and nothing goes online (GEVR_TEST_LOOPBACK=1).
Needs a PC build and the ROM.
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

INI = '[VR]\nFrameRate=60\nMpMode=0\nMpLobby=1\nMpBotCount=0\nMpVoiceMode=1\n{}'
ENV = {'GEVR_TEST_MIC_TONE': '1'}
HEARD = r'voice: heard the others at peak (\d+)( \(Mute everyone\))?'
SENT = r'voice: mic \d+ frames encoded, (\d+) sent'


class Copy:
    def __init__(self, build, rom, folder, extra):
        self.folder = folder
        self.cmd, self.env, self.flags = prepare(build, rom, folder, '0 axis leftx 0 1\n',
                                                 {'goldeneye-vr.ini': INI.format(extra)}, ENV)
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

    def since(self, mark):
        """the log after its first line with mark"""
        log = self.log()
        i = log.find(mark)
        return log[i:] if i >= 0 else ''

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
    root = Path(tempfile.mkdtemp(prefix='gevr-mute-everyone-'))
    host, player = Copy(build, rom, root / 'host', ''), Copy(build, rom, root / 'player', 'MuteOthers=1\n')
    both = [host, player]
    failed = []

    def check(label, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + label + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(label)

    joined = 'Connected! Assigned local slot'
    try:
        host.start()
        wait(lambda: host.has('vr: session driven'), 90, [host])
        time.sleep(3)
        host.hook('gevr_net.txt', 'host deathmatch')
        check('A hosts', wait(lambda: host.has('net: Multiplayer server hosted on port'), 90, [host]))
        player.start()
        wait(lambda: player.has('vr: session driven'), 90, both)
        time.sleep(3)
        player.hook('gevr_net.txt', 'join 127.0.0.1')
        check('B joins', wait(lambda: player.has(joined), 60, both))
        # two full ten-second counts on each, after the join
        wait(lambda: len(re.findall(HEARD, player.since(joined))) >= 3 and
             len(re.findall(HEARD, host.since('net: Multiplayer server hosted on port'))) >= 3, 60, both)
        check('both copies still running', host.alive() and player.alive())
        # the pre-match lobby, its players' table (src/game/gevr_lobby.inc.h)
        for c in both:
            c.hook('gevr_script.txt', '0 shot lobby')
        check('the lobby shots', wait(lambda: all((c.folder / 'shots' / 'lobby.bmp').exists() for c in both), 15, both))
        # B's You, and Sound, the last on its page: Mute Everyone is there, and on
        player.hook('gevr_script.txt', '0 pad dpdown 100\n800 pad a 100\n2000 pad dpup 100\n2600 pad dpup 100\n3400 pad a 100\n5000 shot audio')
        check('the Sound page has it, on', wait(lambda: re.search(r'sees "Sound" .*Mute Everyone: On', player.log()), 15, both)
              and wait(lambda: (player.folder / 'shots' / 'audio.bmp').exists(), 15, both))
        time.sleep(1)
    finally:
        for c in both:
            c.stop()

    hl = host.since('net: Multiplayer server hosted on port')
    pl = player.since(joined)
    host_heard = [int(n) for n, _ in re.findall(HEARD, hl)][1:]   # the first count began before B came
    player_heard = re.findall(HEARD, pl)[1:]
    check('a. A sends', max([int(n) for n in re.findall(SENT, hl)] or [0]) > 200, f'{re.findall(SENT, hl)}')
    check('a. B sends', max([int(n) for n in re.findall(SENT, pl)] or [0]) > 200, f'{re.findall(SENT, pl)}')
    check('b. A hears B, loud', len(host_heard) >= 2 and min(host_heard) > 1000, f'{host_heard}')
    check('c. B hears no one', len(player_heard) >= 2 and all(int(n) == 0 for n, _ in player_heard), f'{player_heard}')
    check('c. and says it is Mute everyone', bool(player_heard) and all(m for _, m in player_heard), f'{player_heard}')
    print('PASS' if not failed else f'FAIL: {len(failed)} check(s) (logs in {root})')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
