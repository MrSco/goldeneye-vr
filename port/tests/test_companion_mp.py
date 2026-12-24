"""The Apple Watch in a multiplayer match (owner 2026-12-07: "does our watch
app support multiplayer modes and information? we've only tested in
single-player"). The watch's multiplayer pages are the Radar and the Match
(time left, points, kills, deaths); the game gathers them in
gevr_companion_game.c gevrCompanionGather (mode GEVR_COMP_MODE_MP, the pause
page's numbers and radar.c gevrPauseLocalRadar's blips).

The hidden, muted PC game in Practice (a match against bots on this machine,
hosted on 127.0.0.1 at an ephemeral port, not the game's 27007) with the
watch companion on and its relay on loopback (GEVR_WATCH_RELAY); this test
plays the iPhone and the watch:

1. The match says so: mode multiplayer, the map's name, no difficulty, no
   objectives, no briefing.
2. The radar: flagged, this player first at the centre, every bot after it
   (up to the eight the state carries), each inside the radar's edge.
3. The match clock: 5 minutes, flagged as time left, counting down at the
   game's rate.
4. The weapons: the hand's item, the inventory, and the hand's gun's model
   (the KF7's while unarmed) asked for and back.
5. The Action Button: a press pauses (GoldenEye's pause page), the next
   unpauses. (The round's first START is its "press START", the script's.)
6. A death (the bots hunt a player who stands still): the DEAD flag, deaths
   and the death event count up, the radar gone while dead; points, kills and
   deaths never negative.
7. The scoreboard (GevrCompanionScores, 2026-12-08): every player of the match,
   this one flagged once with the state's own points, kills and deaths, best
   first, each with a character (its portrait's ask) and a name; the arena's
   photo and this player's portrait asked for as the Match page asks, and back
   under their kinds (a picture, a portrait).

Needs a PC build and the ROM, found as test_split_playtest.py finds them.
"""
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

from test_boot_straight import logs, prepare
from test_online_folder import TO_PRACTICE, script
from test_split_playtest import find_build, find_rom

MAGIC = 0x43574547
MODE_MP = 3
DEAD, RADAR, CLOCK_LEFT, PAUSED = 1 << 0, 1 << 1, 1 << 2, 1 << 5
CMD_WATCH, CMD_MODEL = 1, 5
KIND_STATE, KIND_OBJECTIVES, KIND_INVENTORY, KIND_BRIEFING, KIND_MODEL, KIND_SCORES = 1, 2, 4, 5, 6, 7
ASK_PICTURE, ASK_PORTRAIT, PLAYER_SELF = 1, 3, 1
BOTS = 7                 # the state carries eight blips: this player and seven others
MODEL_HEAD = 16
# GevrCompanionState (gevr_companion.h; test_companion.py holds the offsets against the C)
CLOCK_AT, POINTS_AT, DEATH_EVENTS_AT = 60, 64, 74
OBJ_COUNT_AT, STAGE_AT, BLIP_COUNT_AT, BLIPS_AT, NAME_AT, DIFFICULTY_AT = 80, 81, 82, 83, 131, 151
PAGE_AT, HAND_AT = 156, 157

INI = ('[VR]\nFrameRate=60\nWatchCompanion=1\nMpScenario=0\nMpStage=27\nMpLength=1\nMpFunFlags=0\n'
       f'MpBotCount={BOTS}\nMpBotDifficulty=5\n')
# 22.5 s: START the match; 30 s: START past its "press START" (pressstart: the round's first press is
# that, not a pause, the watch's too)
PLAY = TO_PRACTICE + ['22500 pad start 100', '30000 pad start 100', '400000 quit']


def fail(message, folder=None):
    print('FAIL:', message)
    if folder is not None:
        tail = [l for l in logs(folder).splitlines() if 'watch' in l or 'practice' in l][-20:]
        print('\n'.join(tail))
    sys.exit(1)


def parse_state(p):
    points, kills, deaths = struct.unpack_from('<3h', p, POINTS_AT)
    count = p[BLIP_COUNT_AT]
    return {
        't': time.monotonic(), 'mode': p[8], 'flags': p[9],
        'clock': struct.unpack_from('<i', p, CLOCK_AT)[0],
        'points': points, 'kills': kills, 'deaths': deaths,
        'deathEvents': struct.unpack_from('<H', p, DEATH_EVENTS_AT)[0],
        'objectives': p[OBJ_COUNT_AT], 'stage': p[STAGE_AT],
        'blips': [struct.unpack_from('<2b4B', p, BLIPS_AT + i * 6) for i in range(min(count, 8))],
        'blipCount': count,
        'name': p[NAME_AT:NAME_AT + 20].split(b'\0')[0].decode('ascii', 'replace'),
        'difficulty': p[DIFFICULTY_AT],
        'page': p[PAGE_AT], 'hand': p[HAND_AT],
    }


relay = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
relay.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 1 << 20)
relay.bind(('127.0.0.1', 0))
relay.settimeout(0.2)
port = relay.getsockname()[1]

lock = threading.Lock()
states = []
inventory = {}
scores = {}            # 'now': the newest scoreboard, (time, [players])
seen = {'objectives': 0, 'briefing': 0}
parts = {}             # item -> {(hash, parts): {part: data}}
press = {'seq': 0, 'command': 0, 'arg': 0, 'item': 0}
stop = threading.Event()


def phone():
    while not stop.is_set():
        try:
            p, addr = relay.recvfrom(65536)
        except socket.timeout:
            continue
        except OSError:
            return
        if len(p) < 12 or struct.unpack('<I', p[:4])[0] != MAGIC or p[4] != 1:
            continue
        with lock:
            if p[5] == KIND_STATE and len(p) > HAND_AT:
                states.append(parse_state(p))
            elif p[5] == KIND_OBJECTIVES and p[10]:
                seen['objectives'] += 1
            elif p[5] == KIND_BRIEFING:
                seen['briefing'] += 1
            elif p[5] == KIND_INVENTORY:
                inventory['now'] = [p[11 + i * 21] for i in range(p[10])]
            elif p[5] == KIND_SCORES:
                board = []
                for i in range(min(p[10], 8)):
                    at = 11 + i * 30
                    board.append({'slot': p[at], 'chr': p[at + 1], 'flags': p[at + 2],
                                  'score': struct.unpack_from('<3h', p, at + 4),
                                  'name': p[at + 10:at + 30].split(bytes(1))[0].decode('ascii', 'replace')})
                scores['now'] = (time.monotonic(), board)
            elif p[5] == KIND_MODEL:
                item, part, count = p[8] | p[11] << 8, p[9], p[10]   # reserved: the ask's kind
                hash_, size = struct.unpack_from('<HH', p, 12)
                parts.setdefault(item, {}).setdefault((hash_, count), {})[part] = p[MODEL_HEAD:MODEL_HEAD + size]
            c = dict(press)
        relay.sendto(struct.pack('<IBBHBBBBB', MAGIC, 1, 3, 1, 80, c['seq'], c['command'], c['arg'], c['item']), addr)


def send(command, arg=0, item=0):
    with lock:
        press.update(seq=(press['seq'] + 1) & 0xFF, command=command, arg=arg, item=item)
    return time.monotonic()


def wait_for(test, seconds, since):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        with lock:
            for s in states:
                if s['t'] > since and s['mode'] == MODE_MP and test(s):
                    return s
        time.sleep(0.05)
    return None


def since(t):
    with lock:
        return [s for s in states if s['t'] > t and s['mode'] == MODE_MP]


def wait_model(item, seconds):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        with lock:
            for (h, count), got in parts.get(item, {}).items():
                if len(got) == count:
                    return b''.join(got[i] for i in range(count))
        time.sleep(0.1)
    return None


build, rom = find_build(), find_rom()
if build is None or rom is None:
    fail('no PC build or no ROM')
folder = Path(tempfile.mkdtemp(prefix='gevr-companion-mp-'))
cmd, env, flags = prepare(build, rom, folder, script(PLAY), env_extra={'GEVR_WATCH_RELAY': f'127.0.0.1:{port}',
                              'GEVR_TEST_NO_PRESS_START': '0'})   # its press START is checked (the runner turns it off)
(folder / 'goldeneye-vr.ini').write_text(INI)
threading.Thread(target=phone, daemon=True).start()
with open(folder / 'out.txt', 'wb') as out:
    game = subprocess.Popen(cmd, cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags)
    try:
        # ---- 1. the match, as the watch hears it
        start = time.monotonic()
        live = None
        end = start + 90
        while time.monotonic() < end and live is None:
            run = [s for s in since(start) if not s['flags'] & (DEAD | PAUSED)]
            if len(run) >= 2 and run[-1]['t'] - run[0]['t'] >= 2:
                live = run[-1]
            time.sleep(0.1)
        if live is None:
            with lock:
                modes = sorted({s['mode'] for s in states})
            fail(f'no multiplayer states over the relay (modes {modes})', folder)
        end = time.monotonic() + 30
        while time.monotonic() < end and 'pressstart: player 0 pressed start' not in logs(folder):
            time.sleep(0.2)
        if 'pressstart: player 0 pressed start' not in logs(folder):
            fail('the match\'s "press START" was never passed', folder)
        live = wait_for(lambda s: not s['flags'] & (DEAD | PAUSED), 10, time.monotonic())
        if live is None:
            fail('no live state after the round began', folder)
        print(f'1. mode {live["mode"]}, "{live["name"]}", difficulty {live["difficulty"]:#x}, page {live["page"]:#x}')
        if not live['name']:
            fail('the match has no map name', folder)
        if live['difficulty'] != 0xFF:
            fail(f'a match carries difficulty {live["difficulty"]}, not 0xFF', folder)
        if live['objectives']:
            fail(f'a match carries {live["objectives"]} objectives', folder)

        # ---- 2. the radar: this player at the centre, then every bot
        full = wait_for(lambda s: s['flags'] & RADAR and s['blipCount'] == BOTS + 1, 20, start)
        if full is None:
            got = since(start)[-1]
            fail(f'the radar: flags {got["flags"]:#x}, {got["blipCount"]} blips (want {BOTS + 1})', folder)
        me = full['blips'][0]
        if me[:2] != (0, 0):
            fail(f'the first blip is not this player at the centre: {me}', folder)
        for x, y, r, g, b, a in full['blips'][1:]:
            if x * x + y * y > 128 * 128 or a == 0 or (r, g, b) == (0, 0, 0):
                fail(f'a bot\'s blip out of the radar or unseen: {(x, y, r, g, b, a)}', folder)
        moved = wait_for(lambda s: s['flags'] & RADAR and s['blipCount'] > 1 and s['blips'][1:] != full['blips'][1:], 10, full['t'])
        if moved is None:
            fail('the bots\' blips never move', folder)
        print(f'2. radar: {full["blipCount"]} blips, {full["blips"][:3]}...')

        # ---- 3. the match clock: 5 minutes, counting down
        a = wait_for(lambda s: True, 5, time.monotonic())
        time.sleep(3)
        b = wait_for(lambda s: True, 5, time.monotonic())
        if a is None or b is None:
            fail('the states stopped', folder)
        if not a['flags'] & CLOCK_LEFT:
            fail(f'a 5-minute match is not flagged as time left (flags {a["flags"]:#x})', folder)
        if not 0 < a['clock'] <= 5 * 60 * 60:
            fail(f'the clock left reads {a["clock"]} sixtieths', folder)
        rate = (a['clock'] - b['clock']) / (b['t'] - a['t'])
        if not 40 < rate < 80:
            fail(f'the clock left falls {rate:.1f} sixtieths a second, not 60 ({a["clock"]} -> {b["clock"]})', folder)
        print(f'3. clock: {a["clock"] / 60:.1f} s left, falling {rate:.1f}/s')

        # ---- 4. the weapons: the hand, the inventory, the hand's gun's model
        hand = b['hand']
        with lock:
            inv = list(inventory.get('now', []))
        if not inv:
            fail('no inventory from the match', folder)
        if hand not in inv:
            fail(f'the hand\'s item {hand} is not in the inventory {inv}', folder)
        # the hand's gun, or (unarmed at the spawn) the KF7, a demo gun (CompanionLink.nextDemoModel)
        gun = hand if hand > 1 else 8
        send(CMD_MODEL, 0, gun)
        data = wait_model(gun, 8)
        if data is None:
            fail(f'the model of item {gun} did not come back from the match', folder)
        if data[0] != 1 or data[1] != gun:
            fail(f'the model of item {gun}: version {data[0]}, item {data[1]}', folder)
        (folder / f'model-{gun}.bin').write_bytes(data)
        print(f'4. hand item {hand}, inventory {inv}, the model of item {gun}: {len(data)} bytes')

        # ---- 5. the Action Button: pause, unpause
        # pressed by a living player: a dead one's START doesn't pause, and the bots hunt the
        # one standing still (suite run 2026-12-19: killed as the press came, flags DEAD after
        # it). A press that a death beat to the game is pressed again once the player lives.
        time.sleep(1)
        for attempt in range(3):
            if wait_for(lambda s: not s['flags'] & DEAD, 30, time.monotonic()) is None:
                fail('no living player to press the Action Button', folder)
            t = send(CMD_WATCH)
            up = wait_for(lambda s: s['flags'] & (PAUSED | DEAD), 6, t)
            if up is None or up['flags'] & PAUSED:
                break
            late = wait_for(lambda s: s['flags'] & PAUSED, 2, t)   # paused after all: that press counts
            if late is not None:
                up = late
                break
            print(f'5. the player died as the press came (try {attempt + 1}); pressing again once alive')
        if up is not None and not up['flags'] & PAUSED:
            up = None
        if up is None:
            with lock:
                after = [(s['mode'], s['flags']) for s in states if s['t'] > t]
            fail(f'the Action Button did not pause the match: (mode, flags) after it {sorted(set(after))}', folder)
        time.sleep(2.5)
        t = send(CMD_WATCH)
        down = wait_for(lambda s: not s['flags'] & PAUSED, 8, t)
        if down is None:
            fail('the next press did not unpause the match', folder)
        print(f'5. press: paused (page {up["page"]:#x}), the next unpaused')

        # ---- 6. a death: the bots hunt a player standing still
        # from a living player: the bots may have killed the one standing still already (during
        # step 5's pause), and a state of that death is not this step's (suite run 2026-12-07:
        # "a death without the count: deaths 1, events 1 (before 1, 1)")
        before = wait_for(lambda s: not s['flags'] & DEAD, 30, time.monotonic())
        if before is None:
            fail('the player did not come back to life within 30 s', folder)
        dead = wait_for(lambda s: s['flags'] & DEAD, 180, before['t'])
        if dead is None:
            fail(f'no death in 3 minutes (deaths {before["deaths"]})', folder)
        if dead['flags'] & RADAR:
            fail('the radar shows while dead (radar.c hides it)', folder)
        after = wait_for(lambda s: s['deaths'] > before['deaths'] and s['deathEvents'] > before['deathEvents'], 10, dead['t'] - 1)
        if after is None:
            fail(f'a death without the count: deaths {dead["deaths"]}, events {dead["deathEvents"]} '
                 f'(before {before["deaths"]}, {before["deathEvents"]})', folder)
        with lock:
            negative = [s for s in states if s['mode'] == MODE_MP and min(s['points'], s['kills'], s['deaths']) < 0]
        if negative:
            fail(f'a negative score: {negative[0]["points"]}/{negative[0]["kills"]}/{negative[0]["deaths"]}', folder)
        print(f'6. dead: deaths {after["deaths"]}, events {after["deathEvents"]}, points {after["points"]}, kills {after["kills"]}')
        with lock:
            if seen['objectives'] or seen['briefing']:
                fail(f'a match sent objectives ({seen["objectives"]}) or a briefing ({seen["briefing"]})', folder)

        # ---- 7. the scoreboard, and the Match page's pictures
        board, mine, end = None, None, time.monotonic() + 15
        while time.monotonic() < end:
            with lock:
                state = [s for s in states if s['mode'] == MODE_MP][-1]
                board = scores.get('now', (0, None))[1]
            mine = [r for r in board or [] if r['flags'] & PLAYER_SELF]
            # the same frame's numbers (each sent as it changes: a moment apart at most)
            if mine and mine[0]['score'] == (state['points'], state['kills'], state['deaths']):
                break
            time.sleep(0.2)
        if not board:
            fail('no scoreboard from the match', folder)
        if len(board) != BOTS + 1 or len(mine) != 1:
            fail(f'the scoreboard has {len(board)} players ({len(mine)} flagged as this one), not {BOTS + 1} '
                 f'with one: {board}', folder)
        if mine[0]['score'] != (state['points'], state['kills'], state['deaths']):
            fail(f'this player\'s row {mine[0]["score"]} is not the state\'s '
                 f'{(state["points"], state["kills"], state["deaths"])}', folder)
        order = [(r['score'][0], -r['score'][2]) for r in board]
        if order != sorted(order, reverse=True):
            fail(f'the scoreboard is not best first: {order}', folder)
        if any(r['chr'] == 0xFF or not r['name'] for r in board) or len({r['slot'] for r in board}) != len(board):
            fail(f'a row without a character, a name or a slot of its own: {board}', folder)
        got = {}
        for kind, ident, what in ((ASK_PICTURE, 0x80 | state['stage'], 'arena photo'),
                                  (ASK_PORTRAIT, mine[0]['chr'], 'portrait')):
            data = None
            for _ in range(5):   # as the watch: again after 3 s if it never came
                send(CMD_MODEL, kind, ident)
                data = wait_model(kind << 8 | ident, 3)
                if data is not None:
                    break
            if data is None or data[0] != 1 or data[2] < 1:
                fail(f'the {what} (ask {kind}, {ident:#x}) never came back under its kind', folder)
            got[what] = f'{len(data)} bytes, {data[2]} textures'
        print(f'7. scoreboard: {len(board)} players, this one {mine[0]["name"]} {mine[0]["score"]} at '
              f'{board.index(mine[0]) + 1}; {got}')
        print(f'logs in {folder}')
    finally:
        stop.set()
        if game.poll() is None:
            game.kill()
        game.wait()
        relay.close()
print('PASS')
