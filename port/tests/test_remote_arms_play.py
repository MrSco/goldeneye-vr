"""Floating VR arms (#423) online: two hidden copies of the PC game, the host
drawing the joiner's floating first-person hands.
# gevr_run_tests: hosts on the game's port

Copy A hosts a deathmatch with VR player arms: Floating (RemoteVrArms=1); copy B
joins it flat, but sends a tracked VR pose (GEVR_TEST_FAKE_AVATAR=1,
gevr_remote_arms.c gevrRemoteArmsTestPose): head and both hands, its grips and
triggers cycling every 2 s through relaxed, grip only, trigger only and both.
A stands in front of B (gevr_warp.txt "front 1"), and from A's log:

  a. A draws B's floating arms, both hands, each in the one whole sleeve,
     closed by its mirrored half (test_remote_hands_data.py), with B's rig
     arms capped into the shoulders (no hole: test_remote_arms_caps.py)
     ("remote arms: player 1 drawn, hands 3, sleeves 3, rig arms capped 1,
     sleeves closed 3"),
     the hands at B's character's own hand size, near first person's (the
     rig's hand against the PP7's: not the watch arm's eleven times);
  b. B's networked gestures pick every hand (gevrRemoteArmsSelectHandModel):
     the gun hand relaxed, pointing and gripping (2, 4, 3), the off hand the
     watch arm, gripping and pointing (1, 3, 4), so each model loaded;
  c. in the viewer's style: 0 Original N64, 1 Project Bean;
  d. B, flat, gets no floating arms of A's (A sends no VR pose);
  f. B armed (gevr_cheat.txt "hold4", a PP7): A draws the gun in B's floating
     hand where first person holds it, and turns B's chest, which the armed
     animations turn side-on, back to B's heading (gevr_avatar.c);
  g. both copies still running.

Twice: the cartridge's models (the joints' palette capped, objecthandler.c), and with
Bean's files (the skinned body posed with the capped palette, gevr_bean_gpu.inc.h).
The windows stay hidden and nothing goes online (GEVR_TEST_LOOPBACK=1, the
services' URLs at 127.0.0.1:9). Needs a PC build, the ROM and Bean's files.
"""
import re
import sys
import tempfile
import time
from pathlib import Path

from gevr_testcc import link_dir, unlink_dir
from test_catch_oddjob_sync import Copy, wait
from test_oddjob_hats_play import bean_files
from test_photo_sync import put
from test_split_playtest import find_build, find_rom

INI = ('[VR]\nFrameRate=60\nMpMode=0\nMpScenario=0\nMpBotMode=0\nMpBotCount=0\nMpStage=27\nMpLength=1\n'
       'MpLobby=1\nMpWarmup=0\nMpChr=0\nRemoteVrArms={}\n')
FLOATING = re.compile(r'remote arms: player (\d+) floating, style (\d+), right hand (\d+), left hand (\d+)')
DRAWN = 'remote arms: player 1 drawn, hands 3, sleeves 3, rig arms capped 1, sleeves closed 3'
SIZE = re.compile(r"remote arms: player 1 floating, .* hands ([\d.]+) of first person's size \((.*?)\)")
GUN = 'remote arms: player 1 holds a gun in the floating hand 0, as first person holds it'
CHEST = re.compile(r'avatar: player 1 chest turned (-?\d+) degrees back to its heading')
# gevr_remote_arms.h GevrRemoteHandModel
WATCH_ARM, FIST, GRIP, POINT = 1, 2, 3, 4


def spawned(text):
    """the players the copy has spawned (bondview2.c's body load)"""
    return {int(p) for p in re.findall(r'look: player (\d+) \(look \d+\) wears body', text)}


def play(build, rom, root, bean, check):
    host, player = Copy(build, rom, root / 'host'), Copy(build, rom, root / 'player')
    (root / 'host' / 'goldeneye-vr.ini').write_text(INI.format(1))
    (root / 'player' / 'goldeneye-vr.ini').write_text(INI.format(0))
    player.env['GEVR_TEST_FAKE_AVATAR'] = '1'
    links = []
    if bean:
        for c in (host, player):
            link = c.folder / 'texture-packs' / 'ge007-bean' / 'files'
            link.parent.mkdir(parents=True, exist_ok=True)
            link_dir(bean, link)
            links.append(link)
    both = [host, player]
    style = 1 if bean else 0
    try:
        host.start()
        wait(lambda: host.has('vr: session driven'), 90, [host])
        time.sleep(3)
        host.net('host deathmatch')
        check('the host hosts and opens the lobby', wait(lambda: host.has('net: Multiplayer server hosted on port')
                                                         and host.has('net: config applied: the pre-match lobby'), 90, [host]))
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
            check('both copies spawn both players', wait(lambda: spawned(host.log()) >= {0, 1}
                                                         and spawned(player.log()) >= {0, 1}, 120, both))
            time.sleep(3)
            put(host, 'gevr_warp.txt', 'front 1 120')
            check('the host stands in front of the player', wait(lambda: host.has('warphook: front of slot 1 at'), 20, both))
            check('a. the host draws both floating hands, the rig arms capped', wait(lambda: host.has(DRAWN), 30, both))
            # every gesture phase at least once (2 s each, four of them), a shot of each for
            # whoever reads the logs (shots/, kept with them when a check fails): not checked
            for n in range(6):
                put(host, 'gevr_script.txt', f'0 shot arms{n}')
                time.sleep(2)
            put(player, 'gevr_cheat.txt', 'hold4')
            check('f. the gun in the floating hand, as first person holds it', wait(lambda: host.has(GUN), 30, both))
            check('f. the armed chest turned back to the heading',
                  wait(lambda: CHEST.search(host.log()) is not None, 30, both))
            put(host, 'gevr_script.txt', '0 shot armed')
            time.sleep(2)
        check('g. both copies still running', host.alive() and player.alive())
    finally:
        for c in both:
            c.stop()
        for link in links:
            unlink_dir(link)   # the junction only, never the player's files behind it

    seen = [tuple(map(int, m)) for m in FLOATING.findall(host.log())]
    right = {r for p, s, r, l in seen if p == 1}
    left = {l for p, s, r, l in seen if p == 1}
    styles = {s for p, s, r, l in seen if p == 1}
    check('b. the gun hand relaxed, pointing and gripping', right >= {FIST, POINT, GRIP}, f'right hands {sorted(right)}')
    check('b. the off hand the watch arm, gripping and pointing', left >= {WATCH_ARM, GRIP, POINT}, f'left hands {sorted(left)}')
    check(f'c. in the viewer\'s style ({style})', styles == {style}, f'styles {sorted(styles)}')
    check('d. the flat host gets no floating arms on the player', not FLOATING.search(player.log()))
    found = SIZE.findall(host.log())
    sizes = sorted({float(x) for x, _ in found})
    # measured from B's rig hand, never first person's fallback size
    check("a. the hands at the character's hand size, near first person's",
          bool(found) and all(how == "the rig's hand" for _, how in found)
          and all(0.5 <= x <= 1.5 for x in sizes), f'sizes {sorted(set(found))}')


def main():
    build, rom, bean = find_build(), find_rom(), bean_files()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    if not bean:
        print("FAIL: needs Bean's files (GEVR_BEAN_FILES, or the main checkout's build/xbla-files)")
        return 1
    root = Path(tempfile.mkdtemp(prefix='gevr-remote-arms-play-'))
    failed = []
    for name, files in (('cartridge', None), ('bean', bean)):
        def check(label, ok, detail='', name=name):
            print(('PASS ' if ok else 'FAIL ') + f'{name}: ' + label + (f' ({detail})' if detail else ''), flush=True)
            if not ok:
                failed.append(f'{name}: {label}')
        play(build, rom, root / name, files, check)
    print('PASS' if not failed else f'FAIL: {len(failed)} check(s) (logs in {root})')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
