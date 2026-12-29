"""Online deathmatch and capture the flag: other players' and bots' shots draw their
tracers on every screen (owner 2026-12-20: "I forgot to check enemy tracers in
deathmatch online"). Two hidden copies of the PC game and one bot.
# gevr_run_tests: hosts on the game's port

Online each machine fires the other players' copies, and the bots (the host's too), in
their undrawn view pass (lv.c gevrViewPass), whatever the mode: the pass makes the
copy's body beam from its gun to the hit (gunfire.c gevrCopyBeamEnd), which
weaponRenderTracers draws. test_coop_tracers_play.py plays it in co-op; this plays the
competitive modes, where the shots are an opponent's. Copy A hosts with one bot, copy
B joins, both invincible; each mode in turn (Deathmatch, then Capture the flag):

  a. B fires a KF7 (gevr_cheat.txt "hold8") with A a metre beside it facing the same
     way, then A with B beside it;
  b. the bot fires an RCP-90 (gevr_cheat.txt "botsfire14" on A: it stands still holding
     its trigger), B a metre beside it facing the same way and A behind it, out of its way.

A wall, a pillar or a body a metre or two in front of the shooter stops its shots there,
their tracers too short to see from beside it: up to four placements each (the shooter
turned a quarter, the bot held again somewhere else) until one shows the streak.

For each, on the watcher: its copy of the shooter makes the body's beam ("tracer: player
N hand 0's shot (item 8) makes its body's beam"), its view draws it ("tracer: player W's
view draws player N hand 0's beam (item 8), screen ..."), and in one of the frames shown
during the fire (up to three bursts of 96) a thin orange streak lies along that line (12
pixels or more, 12 long, spread across it 1.5 at most), none of it where three shots before
had that colour (tools/gevr_coop_playtest.py tracer_streak). Both copies still running at
the end. All of it passed before the guards' tracer fix: a player's and a bot's tracers
reach the other screens in every mode through the same view pass.

The windows stay hidden and nothing goes online (GEVR_TEST_LOOPBACK=1, the services'
URLs at 127.0.0.1:9). Needs a PC build and the ROM. About three minutes. GEVR_KEEP_SHOTS=DIR
copies each case's first shot before the fire and its first frame with the streak there.
"""
import math
import os
import re
import shutil
import sys
import tempfile
import time
from pathlib import Path

from test_catch_oddjob_sync import Copy, wait
from test_photo_sync import put
from test_split_playtest import find_build, find_rom

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools'))
from gevr_coop_playtest import FIRES, TRACER_DRAWN, TRACER_MADE, burst_shots, tracer_seen  # noqa: E402

KF7 = 8
RCP90 = 14
OPEN = (-3404, 162, 4539, 0)   # MpStage 27: metres clear ahead of a shot
PLACES = 4    # placements tried until one shows the streak (a new heading, the bot held again)
MODES = (('deathmatch', 0), ('capture the flag', 13))
INI = ('[VR]\nFrameRate=60\nMpMode=0\nMpScenario={}\nMpBotMode=2\nMpBotCount=1\nMpBotDifficulty=0\n'
       'MpStage=27\nMpLength=0\nMpLobby=1\nMpWarmup=0\nMpChr=0\n')
VIDEO = '[Video]\nDefaultWidth=1280\nDefaultHeight=720\nDefaultFullscreen=0\n'   # tracer_streak's scale


def spawned(text):
    """the players the copy has spawned (bondview2.c's body load)"""
    return {int(p) for p in re.findall(r'look: player (\d+) \(look \d+\) wears body', text)}


def play(build, rom, root, mode, scenario, check):
    host, player = Copy(build, rom, root / 'host'), Copy(build, rom, root / 'player')
    for c in (host, player):
        (c.folder / 'goldeneye-vr.ini').write_text(INI.format(scenario))
        (c.folder / 'goldeneye.ini').write_text(VIDEO)
    both = [host, player]
    slot = {}

    def cheat(c, words, expect, secs=15):
        mark = len(c.log())
        put(c, 'gevr_cheat.txt', words)
        if not wait(lambda: re.search(expect, c.log()[mark:]), secs, both):
            return None
        return re.search(expect, c.log()[mark:])

    def warp(c, words):
        mark = len(c.log())
        put(c, 'gevr_warp.txt', words)
        wait(lambda: re.search(r'warphook: (pad -?\d+ (->|has no)|no slot)', c.log()[mark:]), 15, both)
        return re.search(r'warphook: pad -?\d+ ->', c.log()[mark:]) is not None

    def script(c, line):
        put(c, 'gevr_script.txt', line)

    def shot(c, name):
        mark = len(c.log())
        script(c, f'0 shot {name}')
        wait(lambda: f'input script: wrote shots/{name}.bmp' in c.log()[mark:], 15, both)
        return c.folder / 'shots' / f'{name}.bmp'

    since = {}   # by label: the watcher's log where its first placement began

    def watch(label, shooter_slot, watcher, item, fire, stop, pulls=True, last=True, place=0):
        """the watcher's checks while fire() has the shooter firing item (three shots before it):
        one pull of a trigger, asked for again for each burst, or (pulls False) a bot's, held.
        Not the last placement and no streak: False, nothing checked (the next placement's turn)"""
        w = slot[watcher.folder.name]
        tag = re.sub(r'\W+', '_', f'{mode[:3]} {label} {place}')   # one word: the script's file names
        base = [shot(watcher, f'{tag}_base{n}') for n in range(3)]
        mark = len(watcher.log())
        since.setdefault(label, mark)
        if not pulls:
            fire()
            time.sleep(2.5)   # the bot's gun drawn
        # up to three bursts (each 1.6 s at 60 frames a second) until one shows the streak: a
        # tracer is shown a few frames and has the cartridge's chance to show at all. A pull
        # empties the KF7's magazine in two seconds and no shot follows it, so each burst has a
        # pull of its own and begins at that pull's first shot on the watcher (one pull for all
        # three missed them on a loaded machine: test_coop_tracers_play, 2026-12-29); one that
        # held fewer than five shots is not one of the three
        shots = FIRES.format(s=shooter_slot, i=item)
        frames, seen, best, lines, drawn, held = [], [], [], [], [], []
        for attempt in range(8 if pulls else 3):
            name = f'{tag}_fire{attempt}'
            at = len(watcher.log())
            if pulls:
                fire()
                end = time.time() + 8
                while time.time() < end and not re.search(shots, watcher.log()[at:]):
                    time.sleep(0.1)
                at = len(watcher.log())
            script(watcher, f'0 burst {name} 96')
            wait(lambda: re.search(rf'input script: wrote the burst {name}, \d+ frames', watcher.log()[at:]), 30, both)
            held.append(burst_shots(watcher.log()[at:], name, shots))
            if pulls:
                stop()
                time.sleep(3.0)   # the next magazine goes in
            else:
                time.sleep(1.0)
            frames += sorted((watcher.folder / 'shots').glob(f'{name}_*.bmp'))
            drawn = [m.groups() for m in re.finditer(TRACER_DRAWN.format(w=w, s=shooter_slot, i=item),
                                                     watcher.log()[mark:])]
            lines = list(dict.fromkeys(tuple(float(v) for v in g) for g in drawn))[-8:]
            seen, best = tracer_seen(frames, lines, base)
            if seen or pulls and sum(n >= 5 for n in held) == 3:
                break
        if not pulls:
            stop()
        if not seen and not last:
            for p in frames + base:
                p.unlink()
            return False
        # over all its placements: the game logs one shot in thirty, so the one that shows the
        # streak may log none
        made = re.findall(TRACER_MADE.format(s=shooter_slot, i=item), watcher.log()[since[label]:])
        check(f'{mode}: {label}: the watcher\'s copy of the shooter makes its body\'s tracer', bool(made),
              f'{len(made)} beam lines')
        check(f'{mode}: {label}: the watcher\'s view draws it', bool(drawn), f'{len(drawn)} drawn lines')
        check(f'{mode}: {label}: a tracer\'s streak along the shot on the watcher\'s screen', bool(seen),
              f'{len(seen)} of {len(frames)} frames: {", ".join(seen[:4]) or "none"}; best (pixels/length/spread) '
              + ', '.join(f'{n}/{a:.0f}/{s:.1f}' for n, a, s in best) + f'; shots in each burst {held}')
        if os.environ.get('GEVR_KEEP_SHOTS'):   # the runner deletes a passing test's temp
            out = Path(os.environ['GEVR_KEEP_SHOTS'])
            out.mkdir(parents=True, exist_ok=True)
            for p in [base[0]] + [f for f in frames if f.name in seen[:1]]:
                shutil.copy2(p, out / p.name)
        if seen and made and drawn:
            for p in frames:   # 2.7 MB each: the first frame with the streak is kept, for whoever looks
                if p.name != seen[0]:
                    p.unlink()
        return True

    try:
        host.start()
        wait(lambda: host.has('vr: session driven'), 90, [host])
        time.sleep(3)
        host.net('host deathmatch')
        check(f'{mode}: the host hosts and opens the lobby',
              wait(lambda: host.has('net: Multiplayer server hosted on port')
                   and host.has('net: config applied: the pre-match lobby'), 90, [host]))
        player.start()
        wait(lambda: player.has('vr: session driven'), 90, both)
        time.sleep(3)
        player.net('join 127.0.0.1')
        joined = wait(lambda: player.has('Connected! Assigned local slot'), 60, both)
        check(f'{mode}: the player joins', joined)
        if not joined:
            return
        slot['host'] = 0
        slot['player'] = int(re.search(r'Assigned local slot: (\d+)', player.log()).group(1))
        time.sleep(8)   # the player loads the lobby
        player.net('play')
        time.sleep(2)
        host.net('start')
        ok = wait(lambda: spawned(host.log()) >= {0, 1} and spawned(player.log()) >= {0, 1}, 120, both)
        check(f'{mode}: both copies spawn both players', ok)
        if not ok:
            return
        time.sleep(3)
        for c in both:
            cheat(c, 'invincible', r'cheathook: invincible \(\d+\) on')
            cheat(c, f'hold{KF7} ammo3_400', r'cheathook: ammo type 3 -> \d+')
        time.sleep(1.5)

        def beside(c, x, y, z, ang, sides):
            ax, az = -math.sin(math.radians(ang)), math.cos(math.radians(ang))   # ahead (warp's)
            return any(warp(c, f'at {x + az * side:.0f} {y:.0f} {z - ax * side:.0f} {ang:.1f}') for side in sides)

        # a. each player fires with the other a metre beside it, both facing the shooter's way:
        # an open spot (some spawns have a wall on every side), turned a quarter at a time while a wall or a pillar a metre or two
        # off hides the shots (beams 50 long, off the watcher's screen beside it)
        for shooter, watcher in ((player, host), (host, player)):
            label = f'{shooter.folder.name} fires, {watcher.folder.name} watches'
            sx, sy, sz, sang = OPEN
            placed = 0
            for turn in range(PLACES):
                ang = (sang + 90 * turn) % 360
                if not (warp(shooter, f'at {sx:.0f} {sy:.0f} {sz:.0f} {ang:.1f}')
                        and beside(watcher, sx, sy, sz, ang, (110, -110, 160, -160))):
                    continue
                placed += 1
                time.sleep(2.0)
                if watch(label, slot[shooter.folder.name], watcher, KF7,
                         lambda: script(shooter, '0 axis righttrigger 1 5000'),
                         lambda: script(shooter, '0 axis righttrigger 0 10'), last=turn == PLACES - 1, place=turn):
                    break
            check(f'{mode}: {label}: the watcher stands beside the shooter', placed > 0, f'{placed} placements')

        # b. the bot fires (an RCP-90: 80 rounds a magazine, the whole burst), the player a metre
        # beside it looking the same way; held still while the player is placed and the shots
        # before taken (where it stands and faces: the warp behind it says), the host out of its
        # line of fire behind it (a bot held facing the host it came to: its shots hit him a metre
        # off). Held again after a while thinking while its shots stay hidden
        m = re.search(r'bots: slot (\d+) ', host.log())
        bot = int(m.group(1)) if m else -1
        check(f'{mode}: the host runs a bot', bot >= 0)
        label = f'bot {bot} fires, player watches'
        placed, m = 0, None
        for attempt in range(PLACES if bot >= 0 else 0):
            if attempt:
                time.sleep(3.0)
            if not cheat(host, 'botsstill', r'cheathook: bots stand still'):
                break
            time.sleep(1.0)
            any(warp(host, f'slot {bot} {reach}') for reach in (400, 250))
            mark = len(player.log())
            warp(player, f'slot {bot} 150')
            m = re.search(r'warphook: slot \d+ at (\S+) (\S+) (\S+) facing (\S+)', player.log()[mark:])
            # the bot on the player's left first: its shot low from its hip, clear of the
            # player's own gun in the bottom right of the screen
            if not m or not beside(player, *(float(v) for v in m.groups()), (-110, 110, -160, 160)):
                cheat(host, 'botsgo', r'cheathook: bots think again')
                continue
            placed += 1
            time.sleep(1.5)
            if watch(label, bot, player, RCP90,
                     lambda: check(f'{mode}: the bot draws an RCP-90 and fires', cheat(
                         host, f'botsfire{RCP90}', r'cheathook: bots fire item \d+: [1-9]\d* bots') is not None),
                     lambda: cheat(host, 'botsgo', r'cheathook: bots think again'), pulls=False,
                     last=attempt == PLACES - 1, place=attempt):
                break
        if bot >= 0:
            check(f'{mode}: {label}: the player stands beside the bot', placed > 0,
                  f'{placed} placements, the last {m.group(0) if m else "not found"}')
        check(f'{mode}: both copies still running', host.alive() and player.alive())
    finally:
        for c in both:
            c.stop()
            if os.environ.get('GEVR_KEEP_SHOTS') and (c.folder / 'gevr.log').exists():   # with the shots
                shutil.copy2(c.folder / 'gevr.log', Path(os.environ['GEVR_KEEP_SHOTS']) / f'{mode[:3]}_{c.folder.name}.log')


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    root = Path(tempfile.mkdtemp(prefix='gevr-online-tracers-'))
    failed = []
    for mode, scenario in MODES:
        def check(label, ok, detail=''):
            print(('PASS ' if ok else 'FAIL ') + label + (f' ({detail})' if detail else ''), flush=True)
            if not ok:
                failed.append(label)
        play(build, rom, root / mode.replace(' ', '-'), mode, scenario, check)
    if failed:
        print(f'FAIL: {len(failed)} check(s) (logs and shots in {root})')
        return 1
    shutil.rmtree(root, ignore_errors=True)
    print('PASS')
    return 0


if __name__ == '__main__':
    sys.exit(main())
