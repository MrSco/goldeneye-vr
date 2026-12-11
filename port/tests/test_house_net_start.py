"""Horde in the host's house: every player starts where the host starts, and a watcher plays and
a player watches from the run's break (docs/house-mixed-reality.md step 8, docs/spectator.md):
three hidden copies of the PC game.
# gevr_run_tests: hosts on the game's port

Owner 2026-12-07: his Quest hosted Horde in his house and a PC joined. The host starts where its
headset stands; the PC, with none, took the most open floor, a basement room no walk joins to
his. The guards went for the PC there, the host saw none of them, and the two never met. And
"someone in a match can switch to spectating or join as spectator and then join as teammate".

Copy A hosts Horde with YOUR HOUSE on in the test house (port/tests/house_fixture.txt, three rooms
on two floors), its start put in another room than a copy's own pick (GEVR_HOUSE_START_ROOM, as a
headset standing there picks it). The run stays in its setup break. Checked:

  a. the host starts in that room, not on a copy's own pick;
  b. a player in the lobby (loading with the round, before the host's start is out) takes the
     host's start pad once it comes, and its Bond goes there;
  c. a spectator joining the run under way loads with the host's start, and its Diorama table
     frames the house in the level with the level's pads round it that guards come out of;
  d. its READY in the break makes it a player at once, and its WATCH a watcher again, its READY
     a player again, each by the pause window's Player tab rows (owner 2026-12-08: in Horde the
     tab had no WATCH NEXT ROUND or READY, and the hooks, which set the slot directly, passed);
  e. on the host, both joiners stand in the host's start room as players;
  f. all three ran to the end.

The windows stay hidden and silent, and nothing goes online (GEVR_TEST_LOOPBACK=1). Needs a PC
build and the ROM.
"""
import re
import shutil
import sys
import tempfile
import time
from pathlib import Path

from test_catch_oddjob_sync import Copy, wait
from test_split_playtest import find_build, find_rom

ROOT = Path(__file__).resolve().parents[2]
HOUSE = str(ROOT / 'port/tests/house_fixture.txt')
INI = '[VR]\nFrameRate=60\nMpMode=2\nHordeStage=34\nHordeHouse={}\nHordeStartWave=1\nHouseWarned=1\nMpLobby=1\nMpWarmup=0\n'
STARTS = r'horde: in the house, \d+ floor pads, \d+ spawn pads \(\d+ inside them\), Bond starts on pad (\d+)'
ROOMS = r'house: \d+ tiles on \d+ floors added to the stan at .*?rooms (\d+)\.\.(\d+)'


def own_pick(build, rom, folder):
    """the pad and house room a copy with no headset starts Horde on, on its own"""
    probe = Copy(build, rom, folder)
    (folder / 'goldeneye-vr.ini').write_text(INI.format(1))
    probe.cmd += ['--house', HOUSE]
    try:
        probe.start()
        wait(lambda: probe.has('vr: session driven'), 90, [probe])
        time.sleep(3)
        probe.net('host horde')
        wait(lambda: probe.has('net: Multiplayer server hosted on port'), 90, [probe])
        time.sleep(2)
        probe.net('start')
        wait(lambda: re.search(STARTS, probe.log()), 120, [probe])
        log = probe.log()
        pad = re.findall(STARTS, log)
        room = re.findall(r"house: Horde's start, pad \d+, is in house room (\d+)", log)
        return (int(pad[-1]) if pad else -1), (int(room[-1]) if room else -1)
    finally:
        probe.stop()


def remote_rooms(log, slot, since=0):
    """the level rooms the host saw slot standing in, in order (net: remote N at x,y,z tile room R)"""
    return [int(r) for r in re.findall(r'net: remote %d at [-\d]+,[-\d]+,[-\d]+ tile room (\d+)' % slot, log[since:])]


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    root = Path(tempfile.mkdtemp(prefix='gevr-house-start-'))
    failed = []

    def check(label, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + label + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(label)

    own, own_room = own_pick(build, rom, root / 'probe')
    # the fixture's ground floor is rooms 0 and 1 (a door between): the host starts in the other
    check('a. a copy on its own picks a start', own >= 0 and own_room in (0, 1, 2), f'pad {own}, room {own_room}')
    host, player, late = (Copy(build, rom, root / n) for n in ('host', 'player', 'late'))
    (root / 'host' / 'goldeneye-vr.ini').write_text(INI.format(1))
    (root / 'player' / 'goldeneye-vr.ini').write_text(INI.format(0))
    (root / 'late' / 'goldeneye-vr.ini').write_text(INI.format(0) + 'MpAllowSpectators=1\n')
    (root / 'host' / 'goldeneye-vr.ini').write_text(INI.format(1) + 'MpAllowSpectators=1\n')
    host.cmd += ['--house', HOUSE]
    host.env['GEVR_HOUSE_START_ROOM'] = '0' if own_room == 1 else '1'
    all3 = [host, player, late]
    try:
        host.start()
        wait(lambda: host.has('vr: session driven'), 90, [host])
        time.sleep(3)
        host.net('host horde')
        check('the host hosts', wait(lambda: host.has('net: Multiplayer server hosted on port'), 90, [host]))
        player.start()
        wait(lambda: player.has('vr: session driven'), 90, [host, player])
        time.sleep(3)
        player.net('join 127.0.0.1')
        check('the player joins in the lobby', wait(lambda: player.has('Connected! Assigned local slot'), 60, [host, player]))
        time.sleep(3)
        player.net('play')
        time.sleep(2)
        host.net('start')
        wait(lambda: re.search(STARTS, host.log()) and re.search(STARTS, player.log()), 120, [host, player])
        hlog = host.log()
        hs = re.findall(STARTS, hlog)
        host_pad = int(hs[-1]) if hs else -1
        told = re.search(r'house: GEVR_HOUSE_START_ROOM: the start is in house room (\d+)', hlog)
        rooms = re.search(ROOMS, hlog)
        check("a. the host starts in the room it was told, not on a copy's own pick",
              told is not None and host_pad >= 0 and host_pad != own, f'host pad {host_pad}, own pick {own} in room {own_room}')
        want = int(rooms.group(1)) + int(told.group(1)) if told and rooms else -1
        # b. the lobby's player: the host's start, at its load or a second after
        wait(lambda: f"horde: the host's start, pad {host_pad}" in player.log()
             or "house: the host's start is in house room" in player.log(), 30, [host, player])
        plog = player.log()
        ps = re.findall(STARTS, plog)
        moved = re.search(r"horde: the host's start, pad (\d+) \(was (-?\d+)\)(; Bond goes there)?", plog)
        check("b. the lobby's player takes the host's start",
              (moved is not None and int(moved.group(1)) == host_pad and moved.group(3) is not None)
              or (bool(ps) and int(ps[-1]) == host_pad and "house: the host's start is in house room" in plog),
              f'player start {ps[-1:]}, moved {moved.group(0) if moved else None}')
        # c. a spectator, in while the run is under way
        late.start()
        wait(lambda: late.has('vr: session driven'), 90, all3)
        time.sleep(2)
        late.net('spectate 127.0.0.1')
        check('c. the spectator gets in', wait(lambda: late.has('spectator: watching'), 90, all3))
        wait(lambda: re.search(STARTS, late.log()), 60, all3)
        llog = late.log()
        ls = re.findall(STARTS, llog)
        check("c. the spectator loads with the host's start",
              bool(ls) and int(ls[-1]) == host_pad and "house: the host's start is in house room" in llog,
              f'its start {ls[-1:]}, host {host_pad}')
        # c. its table (the Diorama's whole arena) frames the house where it stands in the level
        # (step 10) and the level's pads round it that guards come out of, not the house alone
        # (owner 2026-12-09: "should it frame it like it actual sits... in the map level
        # geometry?") nor the whole of Facility (owner 2026-12-08: "it shows the facility map next
        # to the model of my house"); the fixture house is 8 x 4 m, Facility over 100 m
        wait(lambda: 'diorama: the stage' in late.log(), 30, all3)
        llog = late.log()
        stage = re.findall(r'diorama: the stage, x (-?\d+)\.\.(-?\d+) z (-?\d+)\.\.(-?\d+)', llog)
        placed = re.search(r'house: \d+ tiles on \d+ floors added to the stan at (-?\d+) (-?\d+) (-?\d+) cm', llog)
        ways = re.findall(r"house: in the level: (\d+) of the level's pads round it are ways in", llog)
        staged = re.findall(r"house: the Diorama's stage, the house and (\d+) of the level's pads round it", llog)
        framed = False
        if stage and placed:
            x0, x1, z0, z1 = map(int, stage[-1])
            ox, oz = int(placed.group(1)), int(placed.group(3))
            framed = (max(x1 - x0, z1 - z0) > 1500 and x1 - x0 <= 5000 and z1 - z0 <= 5000
                      and x0 - 100 <= ox <= x1 + 100 and z0 - 100 <= oz <= z1 + 100)
        check("c. the spectator's table frames the house and the level's ways in round it",
              framed and bool(ways) and bool(staged) and int(ways[-1]) > 0 and staged[-1] == ways[-1],
              f'stage {stage[-1:]}, house at {placed.group(1, 3) if placed else None}, '
              f'{ways[-1:]} level ways in, {staged[-1:]} framed')
        # d. READY plays, WATCH watches, READY plays again (the setup break: at once)
        time.sleep(3)
        late.net('play')
        plays = 'stops watching and plays the run from now (slot 2, at a break)'
        check('d. its READY in the break: a player at once', wait(lambda: host.has(plays), 20, all3))
        time.sleep(4)
        late.net('watch')
        check('d. its WATCH: a watcher again', wait(lambda: host.has('watches the run from now (slot 2, at a break)'), 20, all3))
        time.sleep(4)
        mark = len(host.log())
        late.net('play')
        check('d. its READY again: a player again', wait(lambda: plays in host.log()[mark:], 20, all3))
        llog = late.hooks()   # vr_log's lines: vr_debug.txt
        check("d. its WATCH and READY by the Player tab's rows",
              "nethook: watch next round (the Player tab's row)" in llog
              and llog.count("nethook: ready (play next round) (the Player tab's row)") >= 2
              and 'no Player tab row' not in llog,
              '; '.join(re.findall(r'nethook: (?:watch|ready)[^\n]*', llog)))
        # e. where the host sees them (its log every 5 s)
        mark = len(host.log())
        time.sleep(12)
        hlog = host.log()
        r1, r2 = remote_rooms(hlog, 1, mark), remote_rooms(hlog, 2, mark)
        check("e. the lobby's player stands in the host's start room", bool(r1) and r1[-1] == want, f'{r1[-3:]} vs {want}')
        check("e. the one that watched stands in the host's start room, playing", bool(r2) and r2[-1] == want,
              f'{r2[-3:]} vs {want}')
        check('f. all three ran to the end', all(c.alive() for c in all3))
    finally:
        for c in all3:
            c.stop()
    if failed:
        print(f'run folder kept: {root}')
    else:
        shutil.rmtree(root, ignore_errors=True)
    print('FAIL' if failed else "PASS: every player starts Horde where the host does; watchers play and players watch from a break")
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
