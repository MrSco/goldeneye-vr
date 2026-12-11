"""Horde: a player watches at once, mid-wave too; one that went to watch in a wave, up or down,
plays again only at the wave's end (docs/spectator.md, net_core.c netHordeMaySwitch,
netHordeHeldOut): two hidden copies of the PC game.
# gevr_run_tests: hosts on the game's port

Owner 2026-12-08: "Make sure that if the player goes down. They don't have to wait to get
brought back up or for the round to end, to become a spectator, they should be able to quit and
become a spectator, at any time, and be able to join at any time. back in." Until then both
switches waited for the wave's end. Then: "We gotta be careful that you can't exploit it by
leaving as a spectator and then rejoining. If you're down".

Copy A hosts Horde (wave 1, invincible: the run goes on, and with no guard killed the wave does
too); copy B joins and plays. Once the wave's guards are in, B's Player tab rows (the gevr_net.txt
hook: "watch", then "play"), first while up, then after fatal hits (the gevr_cheat.txt hook
"hurt400") have it down. Checked:

  a. at the setup break, B's WATCH NOW (the Player tab's row) makes it a spectator at once;
  b. its PLAY NOW (the Player tab's row) brings it back at once, beside A;
  b2. the same two by the pause window's button beside Resume (owner 2026-12-09: a spectator saw
      no way to join in from the Match tab);
  i. A's own seat watches at the break, starts the wave as it watches, and plays again at once
     (owner 2026-12-09: the Quest host could not watch);
  g. mid-wave, up, its WATCH NOW makes it a spectator at once, but its PLAY waits for the wave's
     end (owner 2026-12-09: a player still up came back at once, beside a teammate);
  h. A clears the wave (gevr_cheat.txt "kill999999"): B plays again at the break;
  c. the next wave, down, its WATCH NOW makes it a spectator at once too;
  d. it is down no more, on both copies, and nobody is told it is BACK UP (no revive);
  e. its PLAY then waits for the wave's end (no free revive), the READY kept;
  f. the run goes on (not every player down) and both copies ran to the end;
  j. then A, the last one fighting, watches too: nobody is left fighting the wave, so the run is
     lost and the defeat's window opens (owner 2026-12-09: the Quest host watched alone mid-wave
     and the wave ran on with nobody in it; the owner's pick, "Nobody fighting = run lost"); a top
     line from play up as it goes to watch is cleared then, not left frozen over its Diorama by the
     defeat's stopped clock (owner 2026-12-10: "ghost left over ammo collected message").

The release at the wave's end is test_multiplayer's test_horde_switches_at_once.

The windows stay hidden and silent, and nothing goes online (GEVR_TEST_LOOPBACK=1). Needs a PC
build and the ROM.
"""
import re
import shutil
import sys
import tempfile
import time
from pathlib import Path

from PIL import Image

from test_catch_oddjob_sync import Copy, wait
from test_split_playtest import find_build, find_rom

INI = '[VR]\nFrameRate=60\nMpMode=2\nHordeStage=34\nHordeHouse=0\nHordeStartWave=1\nMpLobby=1\nMpWarmup=0\n'
SENT = r'coop: spawn tx: slot (\d+) chrnum \d+ body \d+ head \d+'
SLOT = r'Connected! Assigned local slot: (\d+)'



def script(copy, steps):
    """gevr_script.txt (pc_testinput.c: keys, the pointer, clicks in window thousandths, shots)"""
    (copy.folder / 'gevr_script.txt').write_text(steps)


def window_open(shot):
    """the pause window is up: its panel (the left two thirds) is the window's dark grey, not the level"""
    img = Image.open(shot).convert('L')
    w, h = img.size
    px = list(img.crop((int(w * 0.05), int(h * 0.3), int(w * 0.65), int(h * 0.8))).getdata())
    return sum(px) / max(1, len(px)) < 40


def window_open_now(copy, name):
    """a shot now: is the pause window up?"""
    shot = copy.folder / 'shots' / f'{name}.bmp'
    script(copy, f'0 shot {name}\n')
    end = time.time() + 10
    while not shot.exists() and time.time() < end:
        time.sleep(0.2)
    time.sleep(0.3)
    return shot.exists() and window_open(shot)


def open_pause(copy, name):
    """START (the pad's) until the window is up, a shot after each: the attempts, 0 if it never opened"""
    for attempt in range(1, 5):
        shot = copy.folder / 'shots' / f'{name}{attempt}.bmp'
        script(copy, f'0 pad start 100\n1200 shot {name}{attempt}\n')
        end = time.time() + 10
        while not shot.exists() and time.time() < end:
            time.sleep(0.2)
        time.sleep(0.3)
        if shot.exists() and window_open(shot):
            return attempt
    return 0


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    root = Path(tempfile.mkdtemp(prefix='gevr-horde-watch-'))
    host, player = Copy(build, rom, root / 'host'), Copy(build, rom, root / 'player')
    for c in (host, player):
        (c.folder / 'goldeneye-vr.ini').write_text(INI)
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
        host.net('host horde')
        check('the host hosts', wait(lambda: host.has('net: Multiplayer server hosted on port'), 90, [host]))
        player.start()
        wait(lambda: player.has('vr: session driven'), 90, both)
        time.sleep(3)
        player.net('join 127.0.0.1')
        joined = wait(lambda: re.search(SLOT, player.log()), 60, both)
        check('the player joins', bool(joined))
        slot = int(re.search(SLOT, player.log()).group(1)) if joined else -1
        time.sleep(3)
        player.net('play')
        time.sleep(2)
        host.net('start')
        loaded = wait(lambda: re.search(r'horde: \d+ reachable station pads', host.log()), 120, both)
        check('the run loads', bool(loaded))
        if loaded and slot >= 0:
            time.sleep(8)
            (host.folder / 'gevr_cheat.txt').write_bytes(b'invincible\n')
            time.sleep(1)
            watch_break = f'watches the run from now (slot {slot}, at a break)'
            play_break = f'stops watching and plays the run from now (slot {slot}, at a break)'
            watch = f'watches the run from now (slot {slot}, mid-wave)'
            play = f'stops watching and plays the run from now (slot {slot}, mid-wave)'
            # 1. at the setup break: WATCH NOW and PLAY NOW, each at once
            asked = time.time()
            player.net('watch')
            watched = wait(lambda: host.has(watch_break), 20, both)
            check("a. WATCH NOW makes a player a spectator at once, at the break", bool(watched),
                  f'{time.time() - asked:.1f} s')
            check("a. by the Player tab's row", "nethook: watch next round (the Player tab's row)" in player.hooks())
            time.sleep(4)
            player.net('play')
            back = wait(lambda: host.has(play_break), 20, both)
            check('b. its PLAY NOW brings it back at once, at the break', bool(back))
            # its first READY was the lobby's, before the run
            # its watch made it unhurt and empty-handed: given back (net_player_sync.c netSpectatorFrame)
            check('b. hurt again, its guns back', bool(wait(lambda: player.has(f'spectator: slot {slot} plays again: hurt again'), 10, both)))
            check("b. by the Player tab's row",
                  player.hooks().count("nethook: ready (play next round) (the Player tab's row)") >= 2 and
                  'no Player tab row' not in player.hooks())
            check('b. beside the host', bool(wait(lambda: player.has('coop: placed beside slot'), 15, both)))
            # 1b. the same two by the pause window's own button, beside Resume (owner 2026-12-09: "I
            # also didn't see a way to join in as a player on the team in the match as a spectator"):
            # START opens the window, the footer's Watch now, then its Play now
            time.sleep(3)
            hooked, mark = player.hooks().count('nethook: '), len(host.log())
            presses = open_pause(player, 'footer_open')
            check('b2. START opens the pause window', presses > 0, f'{presses} presses')
            # the button beside Resume (the window's canvas units, gevr_pause_widgets.h: 282..582, 886..938)
            button = '0 point 428 908\n500 point 432 912\n1000 click 80\n'
            script(player, button)
            check("b2. the footer's Watch now makes it a spectator at once",
                  bool(wait(lambda: watch_break in host.log()[mark:], 20, both)))
            time.sleep(3)
            mark = len(host.log())
            if not window_open_now(player, 'footer_watching'):
                open_pause(player, 'footer_reopen')
            script(player, button)
            check("b2. the footer's Play now brings it back at once",
                  bool(wait(lambda: play_break in host.log()[mark:], 20, both)))
            check('b2. by the button, not a hook', player.hooks().count('nethook: ') == hooked)
            time.sleep(2)
            if window_open_now(player, 'footer_played'):
                script(player, '0 pad start 100\n')
            time.sleep(3)
            # 1c. the host's seat too (owner 2026-12-09: the Quest host "couldn't switch to being a
            # spectator to watch the PC client play in my house"): it watches at the break, starts
            # the wave as it watches, and plays again at once mid-wave (its watch began at a break)
            host_watch = 'watches the run from now (slot 0, at a break)'
            host.net('watch')
            check("i. the host's WATCH NOW makes it a spectator at once", bool(wait(lambda: host.has(host_watch), 20, both)))
            time.sleep(3)
            host.net('wave')
            check('i. a watching host starts the wave', bool(wait(lambda: len(re.findall(SENT, host.log())) >= 3, 90, both)))
            time.sleep(4)
            host.net('play')
            check("i. its PLAY brings it back at once, mid-wave",
                  bool(wait(lambda: host.has('stops watching and plays the run from now (slot 0, mid-wave)'), 20, both)))
            # (its own invincibility, the test's: kept)
            check('i. its guns back', bool(wait(lambda: host.has('spectator: slot 0 plays again: its own invincibility'), 10, both)))
            time.sleep(4)
            # 2. mid-wave, up: WATCH NOW at once, but back only at the wave's end (owner 2026-12-09:
            # a player still up came back at once, beside a teammate: a way out of a tight spot)
            player.net('watch')
            check("g. an up player's WATCH NOW makes it a spectator at once, mid-wave",
                  bool(wait(lambda: host.has(watch), 20, both)))
            held = f"coop: slot {slot} watches mid-wave: it plays again at the wave's end"
            check('g. held to the wave\'s end, on the joiner', bool(wait(lambda: player.has(held), 10, both)))
            check('g. and on the host', bool(wait(lambda: host.has(held), 10, both)))
            time.sleep(3)
            player.net('play')
            time.sleep(12)
            check("g. its PLAY waits for the wave's end (no way out of a tight spot)", not host.has(play))
            # 3. the host clears the wave: the held player plays again at the break
            end = time.time() + 150
            while time.time() < end and host.log().count(play_break) < 3:
                (host.folder / 'gevr_cheat.txt').write_bytes(b'kill999999\n')
                time.sleep(3)
            check("h. it plays again once the wave is over", host.log().count(play_break) >= 3)
            # 4. the next wave, down: WATCH NOW at once, down no more, back only at the wave's end
            sent = len(re.findall(SENT, host.log()))
            host.net('wave')
            check('the next wave sends guards', bool(wait(lambda: len(re.findall(SENT, host.log())) >= sent + 3, 120, both)))
            time.sleep(4)
            down = f'coop: local slot {slot} is down'
            end = time.time() + 40
            while time.time() < end and not player.has(down):
                # a hit lands only out of the last one's flash (record_damage_kills): again until down
                (player.folder / 'gevr_cheat.txt').write_bytes(b'hurt400\n')
                time.sleep(2)
            check('c. the joiner is down mid-wave', player.has(down))
            player.net('watch')
            check("c. a downed player's WATCH NOW makes it a spectator at once, mid-wave",
                  bool(wait(lambda: host.log().count(watch) >= 2, 20, both)))
            no_more = f"coop: slot {slot} watches: down no more (it plays again at the wave's end)"
            check('d. down no more, on the joiner', bool(wait(lambda: player.has(no_more), 10, both)))
            check('d. and on the host', host.has(no_more))
            time.sleep(3)
            player.net('play')
            time.sleep(12)
            check("e. its PLAY waits for the wave's end (no free revive)", not host.has(play),
                  f'{host.log().count(play)} mid-wave returns')
            check('e. its READY is kept', player.hooks().count("nethook: ready (play next round) (the Player tab's row)") >= 4)
            hlog, plog = host.log(), player.log()
            check('d. nobody told it is BACK UP (no revive)',
                  f'coop: slot {slot} up' not in hlog and f'coop: slot {slot} up' not in plog)
            check('f. the run goes on', 'every player is down' not in hlog)
            # 5. the last one fighting watches too: nobody fights the wave, the run is lost
            check('j. nobody lost the run before', 'nobody is left fighting the wave' not in hlog)
            # a top line from play up as it goes to watch (the owner's 2026-12-10 Diorama: "ghost
            # left over ammo collected message", frozen there by the defeat's stopped clock): the
            # watch's start clears it (bondview2.c gevrHudMessagesClear)
            cleared = host.log().count('hud: the watch begins')
            cheat = host.folder / 'gevr_cheat.txt'
            cheat.write_bytes(b'toptext2\n')
            wait(lambda: host.has('cheathook: top text'), 10, both)

            def fed():   # a top line is up about a second: another each time the last one is read
                if not cheat.exists():
                    cheat.write_bytes(b'toptext2\n')
                return host.log().count('hud: the watch begins') > cleared
            host.net('watch')
            wait(fed, 20, both)
            check("j. the last player fighting watches, mid-wave", bool(wait(lambda: host.log().count(
                'watches the run from now (slot 0, mid-wave)') >= 1, 20, both)))
            check('j. nobody is left fighting: the run is lost',
                  bool(wait(lambda: host.has('coop: nobody is left fighting the wave: the run is lost'), 10, both)))
            check("j. the defeat's window opens", bool(wait(lambda: "horde: defeat: slot 0's pause window opens" in host.hooks(), 15, both)))
            gone = re.findall(r'hud: the watch begins: the messages from play cleared \(top "([^"]*)"\)', host.log())
            check("j. the top line from play is cleared as the watch begins, not left over the Diorama",
                  len(gone) > cleared and gone[-1] != '', gone[-1] if gone else 'no clear logged')
        check('f. both copies ran to the end', host.alive() and player.alive())
    finally:
        for c in both:
            c.stop()
    if failed:
        print(f'run folder kept: {root}')
    else:
        shutil.rmtree(root, ignore_errors=True)
    print('FAIL' if failed else "PASS: Horde's WATCH at once; a PLAY from a mid-wave watch waits for the wave's end, up or down")
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
