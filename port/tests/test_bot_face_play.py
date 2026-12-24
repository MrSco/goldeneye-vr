"""Bots in a saved face (docs/in-game-launcher.md step 6d), played on the hidden PC build.
# gevr_run_tests: hosts on the game's port

The copy's folder has two saved faces, written as the face library keeps them
(goldeneye-vr.ini's Face<i>Name/Chr/Outfit/Head, $S/photos/face<i>.png): "Red"
(face 0, a red front photo) and "Blue" (face 1, blue), both Bond in the Custom
head. Bot Looks is Red (MpBotFace=1), so every bot starts in the red face; the
host then gives one bot the blue face on its Select Character strip: down to the
bot, right to the strip's end (the faces follow the characters: the last is
Blue), A.

  1. Offline, Practice against two bots: the bots wear Red and Blue ("Red (Bot)",
     "Blue (Bot)"), each head its own photo (the host's log: a head wears photos
     5 + the slot), and in front of each bot the screen shows its colour.
  2. Online, two copies: the host hosts with two bots (Fixed), the player joins;
     the host gives a bot Blue with the player in the lobby, the other bot wore Red
     from before the player came. The player gets both slots' photos ("photo:
     slot N arrived"), the bots' names and looks in the lobby state, and in the
     match its screen shows each bot's colour on its face (heads wear photos 5 + slot).

Fails without the bot faces: no face tiles, no names, no photos. Nothing goes
online (GEVR_TEST_LOOPBACK=1). Needs a PC build and the ROM.
"""
import re
import sys
import tempfile
import time
from pathlib import Path

from PIL import Image

from test_boot_straight import logs, run
from test_catch_oddjob_sync import Copy, wait
from test_online_folder import HOST, TO_PRACTICE, script
from test_photo_sync import BLUE, RED, photos, put
from test_split_playtest import find_build, find_rom

FACES = ('Face0Name=Red\nFace0Chr=0\nFace0Outfit=0\nFace0Head=0\n'
         'Face1Name=Blue\nFace1Chr=0\nFace1Outfit=0\nFace1Head=0\n')
REACH = 90


def face_files(folder):
    photos(folder / 'photos' / 'face0.png', RED)
    photos(folder / 'photos' / 'face1.png', BLUE)


def strip_to_blue(t):
    """the strip open on the host's own: down to the first bot, right to the end (Blue), A"""
    out = [f'{t} pad dpdown 100']
    for k in range(50):
        out.append(f'{t + 1500 + k * 220} pad dpright 100')
    out.append(f'{t + 1500 + 50 * 220 + 6000} pad a 100')
    return out


def face_counts(path, own, other):
    """(own's pixels, other's where own's are, other's in all). A bot shot by the other wears blood on its suit,
    red enough to fail Blue's face that drew right (the full suite, 2026-12-24)."""
    seen = hue_pixels(path, own)
    others = hue_pixels(path, other)
    if not seen:
        return 0, 0, len(others)
    (x0, x1), (y0, y1) = [(min(v), max(v)) for v in zip(*seen)]
    return len(seen), sum(1 for x, y in others if x0 <= x <= x1 and y0 <= y <= y1), len(others)


def hue_pixels(path, colour):
    """where the pixels of the colour's hue are, the shot's width but its edges (the warp leaves the bot off to
    the right, outside test_photo_sync's middle half), below the radar and above the gun. By hue,
    not brightness: the face is lit where the bot stands, and in a dim corridor the blue photo
    drew (8, 12, 67), a third of (25, 40, 220), and never counted (Linux, 2026-12-11)."""
    im = Image.open(path).convert('RGB')
    w, h = im.size
    im = im.crop((w // 16, h // 6, w * 15 // 16, h * 5 // 6))
    top = max(colour)
    hue = [c / top for c in colour]
    return [(n % im.width, n // im.width) for n, px in enumerate(im.get_flattened_data())
            if max(px) >= 40 and all(abs(c / max(px) - k) < 0.2 for c, k in zip(px, hue))]


def still(copy, copies, on=True):
    """the copy's bots stand where they are, facing as they were (gevr_cheat.txt "botsstill"), or
    think again ("botsgo"): whether the game took it"""
    mark = len(copy.log())
    put(copy, 'gevr_cheat.txt', 'botsstill' if on else 'botsgo')
    said = 'cheathook: bots stand still' if on else 'cheathook: bots think again'
    return wait(lambda: said in copy.log()[mark:], 20, copies)


def look_at(copy, slot, name, copies, tries=16, me=0, bots=None):
    """stand REACH in front of the slot's player facing them, and shoot the window: the shots.
    The bots keep moving: about one try in four finds the face square on, so sixteen.
    The bots fight: shot dead (the screen red, PRESS START), the copy presses START first.
    bots, the copy the bots run on, holds them still over each warp and shot and lets them walk
    between tries: a moving bot walked off between the warp and the shot on a busy computer
    (Linux, the full suite, 2026-12-14), and one held still all along stood facing a wall corner,
    the spot in front of it inside the wall, for every try."""
    shots = []
    seen = len(copy.log())
    for n in range(tries):
        log = copy.log()
        if f'killed player {me}:' in log[seen:]:
            put(copy, 'gevr_script.txt', '0 pad start 100')
            time.sleep(4)
        seen = len(log)
        if bots is not None:
            if n:
                still(bots, copies, False)
                time.sleep(1.5)   # a new spot and way to face for this try
            still(bots, copies)
        mark = len(copy.log())
        # in front, facing them, in one warp (a second warp's wait let the bot walk off), the shot at once
        put(copy, 'gevr_warp.txt', f'front {slot} {REACH}')
        if not wait(lambda: f'warphook: front of slot {slot} at' in copy.log()[mark:], 20, copies):
            break
        shot = copy.folder / 'shots' / f'{name}{n}.bmp'
        put(copy, 'gevr_script.txt', f'0 shot {name}{n}')
        wait(lambda: shot.exists(), 20, copies)
        time.sleep(1)
        if shot.exists():
            shots.append(shot)
    return shots


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    root = Path(tempfile.mkdtemp(prefix='gevr-bot-face-'))
    failed = []

    def check(label, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + label + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(label)

    def colours(shots, colour):
        """each shot's (the bot's own colour, the other's on its face, the other's in all)"""
        return [face_counts(s, colour, BLUE if colour == RED else RED) for s in shots]

    # 1. offline: Practice, two bots; START, the pause window's Player tab and Select Character
    ini = ('[VR]\nFrameRate=60\nMpScenario=0\nMpBotCount=2\nMpBotDifficulty=0\nMpStage=27\nMpLength=0\n'
           'MpChr=0\nMpBotFace=1\n' + FACES)
    practice = Copy(build, rom, root / 'practice')
    (root / 'practice' / 'goldeneye-vr.ini').write_text(ini)
    face_files(root / 'practice')
    (root / 'practice' / 'script.txt').write_text(script(
        TO_PRACTICE + ['22500 pad start 100', '30000 pad start 100', '30700 pad a 100', '31500 shot pause']
        + PAUSE_PLAYER_TAB + PAUSE_SELECT_CHARACTER + strip_to_blue(37000)))
    try:
        practice.start()
        picked = wait(lambda: practice.has('the host chose face 1'), 120, [practice])
        check('1. Practice: the host gives a bot the Blue face on its strip', picked)
        if picked:
            # the bots fight: the one looking can't die, or its shots are the death screen's red
            put(practice, 'gevr_cheat.txt', 'invincible')
            time.sleep(2)
            # the pause window is still open after the strip's pick: B closes it (the window takes
            # every pad button, START too); a death's respawn used to, before the looker was invincible
            put(practice, 'gevr_script.txt', '0 pad b 100')
            time.sleep(2)
            log = practice.log()
            bots = sorted({int(s) for s in re.findall(r'bot (\d+): in face 0', log)})
            blue = sorted({int(s) for s in re.findall(r'bot (\d+): the host chose face 1', log)})
            check('1. the bots started in Bot Looks\' Red face', len(bots) == 2, f'{bots}')
            red_slot = next((s for s in bots if s not in blue), None)
            for slot, colour, name in ((blue[0] if blue else None, BLUE, 'blue'), (red_slot, RED, 'red')):
                if slot is None:
                    check(f'1. a bot in {name}', False)
                    continue
                shots = look_at(practice, slot, f'practice_{name}', [practice], bots=practice)
                c = colours(shots, colour)
                check(f'1. in front of the {name} bot (slot {slot}): its colour on its face',
                      any(o > 150 and x * 10 < o and rest < o for o, x, rest in c), f'{c}')
            log = practice.log()
            for slot in [s for s in (red_slot, blue[0] if blue else None) if s is not None]:
                check(f'1. a head wears bot {slot}\'s photos ({5 + slot})', f'a head wears photos {5 + slot} (' in log)
        check('1. Practice ran to the end', practice.alive())
    finally:
        practice.stop()

    # 2. online: the host hosts with two bots; the player joins; a bot is given Blue
    hini = ('[VR]\nFrameRate=60\nMpMode=0\nMpScenario=0\nMpBotMode=2\nMpBotCount=2\nMpBotDifficulty=0\nMpStage=27\n'
            'MpLength=1\nMpLobby=1\nMpWarmup=0\nMpChr=0\nMpBotFace=1\n' + FACES)
    host, player = Copy(build, rom, root / 'host'), Copy(build, rom, root / 'player')
    (root / 'host' / 'goldeneye-vr.ini').write_text(hini)
    (root / 'player' / 'goldeneye-vr.ini').write_text('[VR]\nFrameRate=60\nMpChr=0\n')
    face_files(root / 'host')
    (root / 'host' / 'script.txt').write_text(script(HOST[:-1] + LOBBY_PLAYER_TAB + LOBBY_SELECT_CHARACTER
                                                     + strip_to_blue(LOBBY_STRIP_AT)))
    both = [host, player]
    try:
        host.start()
        hosted = wait(lambda: host.has('net: Multiplayer server hosted on port'), 90, [host])
        check('2. the host hosts with bots in Red', hosted and wait(lambda: host.has(': in face 0'), 20, [host]))
        player.start()
        wait(lambda: player.has('vr: session driven'), 90, both)
        time.sleep(2)
        player.net('join 127.0.0.1')
        joined = wait(lambda: player.has('Connected! Assigned local slot'), 60, both)
        check('2. the player joins', joined)
        picked = joined and wait(lambda: host.has('the host chose face 1'), 120, both)
        check('2. the host gives a bot Blue with the player there', picked)
        if picked:
            hl = host.log()
            me = int(re.search(r'Assigned local slot: (\d+)', player.log()).group(1))
            blue = int(re.search(r'bot (\d+): the host chose face 1', hl).group(1))
            red = next(int(s) for s in re.findall(r'bot (\d+): in face 0', hl) if int(s) != blue)
            check('2. the player gets both bots\' photos',
                  wait(lambda: player.log().count(f'photo: slot {red} arrived') >= 1
                       and player.log().count(f'photo: slot {blue} arrived') >= 1, 30, both))
            time.sleep(3)
            player.net('play')
            time.sleep(2)
            host.net('start')
            time.sleep(20)   # the match loads on both
            put(player, 'gevr_cheat.txt', 'invincible')   # as Practice's: the bots can't kill the one looking
            time.sleep(2)
            for slot, colour, name in ((blue, BLUE, 'blue'), (red, RED, 'red')):
                shots = look_at(player, slot, f'player_{name}', both, me=me, bots=host)
                c = colours(shots, colour)
                check(f'2. the player in front of the {name} bot (slot {slot}): its colour on its face',
                      any(o > 150 and x * 10 < o and rest < o for o, x, rest in c), f'{c}')
                check(f'2. a head on the player\'s screen wears bot {slot}\'s photos ({5 + slot})',
                      f'a head wears photos {5 + slot} (another player\'s)' in player.log())
        check('2. both copies ran to the end', host.alive() and player.alive())
    finally:
        for c in both:
            c.stop()
    print('PASS' if not failed else f'FAIL: {len(failed)} check(s) (logs in {root})')
    if not failed:
        import shutil
        shutil.rmtree(root, ignore_errors=True)
    return 1 if failed else 0


# the pause window (canvas units) in Practice and the lobby window: the Player tab, then its
# Select Character button; a pointer moves twice before a click lands (test_bot_character_play.py)
PAUSE_PLAYER_TAB = ['32500 point 260 140', '32800 point 269 147', '33300 click 80']
PAUSE_SELECT_CHARACTER = ['34000 point 140 810', '34300 point 147 816', '34800 click 80']
LOBBY_PLAYER_TAB = ['26500 point 260 140', '26800 point 269 147', '27300 click 80']
LOBBY_SELECT_CHARACTER = ['28000 point 140 810', '28300 point 147 816', '28800 click 80']
LOBBY_STRIP_AT = 80000   # the player has joined by then (the test waits for it)


if __name__ == '__main__':
    sys.exit(main())
