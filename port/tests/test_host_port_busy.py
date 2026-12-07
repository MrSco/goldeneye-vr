"""Hosting while another program holds the game's port (UDP 27007): two hidden copies.
# gevr_run_tests: hosts on the game's port

2026-12-07, the owner hosting on Linux: "ERROR: net: Failed to create ENet host on port
27007!", and no game. Our dedicated server's service on the same computer (or another copy
of the game) held 27007, and the log never said why. A player's host now names the reason
and takes the first free fallback port (net_core.c netCreateHost); its LAN beacon names
the port it holds (net_discovery.c, netGetHostPort).

This test holds UDP 27007 on 127.0.0.1 itself, then:

  a. copy A hosts a deathmatch: the log names the reason (the port in use) and the port it
     took instead, 27050, and says the match is hosted there;
  b. A's LAN beacons name 27050, not 27007;
  c. copy B joins by Direct IP at 127.0.0.1:27050 and gets a slot;
  d. the holder is let go: B leaving and A hosting again (a new match) takes 27007 back.

The windows stay hidden and nothing goes online (GEVR_TEST_LOOPBACK=1). Needs a PC build
and the ROM.
"""
import socket
import sys
import tempfile
import time
from pathlib import Path

from test_ctf_sync import Copy, wait
from test_split_playtest import find_build, find_rom

INI = ('[VR]\nFrameRate=60\nMpMode=0\nMpScenario=0\nMpMaxPlayers=2\nMpBotMode=0\nMpBotCount=0\nMpBotDifficulty=0\n'
       'MpStage=27\nMpLength=1\nMpLobby=1\nMpWarmup=0\n')
GAME_PORT, FALLBACK = 27007, 27050


class PortCopy(Copy):
    def __init__(self, build, rom, folder, name):
        super().__init__(build, rom, folder)
        (folder / 'goldeneye-vr.ini').write_text(INI + f'PlayerName={name}\n')


def hold_port():
    """UDP 27007 on 127.0.0.1, as another program would hold it (exclusive on Windows: a
    plain bind there lets another socket share the port)"""
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    if hasattr(socket, 'SO_EXCLUSIVEADDRUSE'):
        s.setsockopt(socket.SOL_SOCKET, socket.SO_EXCLUSIVEADDRUSE, 1)
    s.bind(('127.0.0.1', GAME_PORT))
    return s


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    root = Path(tempfile.mkdtemp(prefix='gevr-hostport-'))
    host, player = PortCopy(build, rom, root / 'host', 'Alec'), PortCopy(build, rom, root / 'player', 'Boris')
    both = [host, player]
    failed = []

    def check(label, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + label + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(label)

    holder = hold_port()
    try:
        host.start()
        wait(lambda: host.has('vr: session driven'), 90, [host])
        time.sleep(3)
        host.hook('gevr_net.txt', 'host deathmatch')
        hosted = wait(lambda: host.has('net: Multiplayer server hosted on port'), 60, [host])
        log = host.log()
        check('a. the host names why 27007 failed', f'port {GAME_PORT}: UDP port {GAME_PORT} is in use by another program' in log)
        check(f'a. ...and hosts on {FALLBACK} instead', hosted and f'net: Multiplayer server hosted on port {FALLBACK}' in log
              and f'Hosting on UDP port {FALLBACK} instead of {GAME_PORT}' in log)
        check(f'b. its LAN beacons name {FALLBACK}', wait(lambda: host.has(f'lan: beacons name port {FALLBACK}'), 10, [host])
              and not host.has(f'lan: beacons name port {GAME_PORT}'))
        if hosted:
            player.start()
            wait(lambda: player.has('vr: session driven'), 90, both)
            time.sleep(3)
            player.hook('gevr_net.txt', f'join 127.0.0.1:{FALLBACK}')
            check(f'c. a player joins by Direct IP at :{FALLBACK}', wait(lambda: player.has('Connected! Assigned local slot'), 60, both))
        player.stop()
        holder.close()
        holder = None
        # d. the port free again: the host's next game is on 27007 (quit to the launcher, host again)
        host.stop()
        host.start()
        wait(lambda: host.has('vr: session driven'), 90, [host])
        time.sleep(3)
        host.hook('gevr_net.txt', 'host deathmatch')
        check(f'd. with the port free, a new host takes {GAME_PORT}',
              wait(lambda: host.has(f'net: Multiplayer server hosted on port {GAME_PORT}'), 60, [host]))
        check('the host still running', host.alive())
    finally:
        if holder:
            holder.close()
        for c in both:
            c.stop()

    print('PASS' if not failed else f'FAIL: {len(failed)} check(s) (logs in {root})')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
