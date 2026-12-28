"""Push to talk (Options > Voice, Talk), played on the hidden PC build.

The game hosts from the Online folder (the Host page's START) and sits in the
match: the mic opens (the dummy audio driver's capture; GEVR_TEST_MIC_TONE puts
a tone in its silence, and with it the codec's DTX is off: a steady tone is no speech to it). Then:

  a. Push to talk (VoiceTalk=1): nothing is sent until T is held; held 2 s it
     sends (about 50 frames a second, and the quarter second's tail), let go it
     stops, and nothing goes out until T is held again; the HUD says TALKING
     while it sends and not after (shots);
  b. Toggle (VoiceTalk=2): a press of T turns it on, the next off;
  c. Open mic (no VoiceTalk, the default): nothing changes, the mic sends with no
     key (the voice's ten-second count) and no talk gate is logged.

Needs a PC build and the ROM, found as test_split_playtest.py finds them.
Nothing goes online (127.0.0.1, GEVR_TEST_LOOPBACK).
"""
# gevr_run_tests: hosts on the game's port
import re
import sys
import tempfile
from pathlib import Path

from test_boot_straight import run
from test_online_folder import HOST, script
from test_split_playtest import find_build, find_rom

ROOT = Path(__file__).resolve().parents[2]
# Host a Game, START: no lobby first (MpLobby=0), so straight into the match's warmup; its window
# opens over it, and B (Resume) brings the HUD up
PLAYED = HOST[:-1] + ['26500 pad b 100']
PUSH = PLAYED + ['29000 shot before', '30000 key T 2000', '31200 shot talking', '33500 shot after',
                 '35000 key T 1500', '39000 quit']
TOGGLE = PLAYED + ['30000 key T 150', '33000 key T 150', '36000 quit']
OPEN = PLAYED + ['40000 quit']
INI = '[VR]\nFrameRate=60\nMpLobby=0\nMpBotCount=0\n{}'
ENV = {'GEVR_TEST_MIC_TONE': '1'}


def gevr_log(folder):
    p = Path(folder) / 'gevr.log'
    return p.read_text(errors='replace') if p.exists() else ''


def green_pixels(path, box):
    """the indicator's green (0x40FF40) in the shot's lower left"""
    data = Path(path).read_bytes()
    if data[:2] != b'BM':
        return -1
    off = int.from_bytes(data[10:14], 'little')
    w = int.from_bytes(data[18:22], 'little')
    h = int.from_bytes(data[22:26], 'little', signed=True)
    bpp = int.from_bytes(data[28:30], 'little') // 8
    stride = (w * bpp + 3) & ~3
    x0, y0, x1, y1 = (int(box[0] * w), int(box[1] * abs(h)), int(box[2] * w), int(box[3] * abs(h)))
    n = 0
    for y in range(y0, y1):
        row = (abs(h) - 1 - y) if h > 0 else y
        for x in range(x0, x1):
            p = off + row * stride + x * bpp
            b, g, r = data[p], data[p + 1], data[p + 2]
            if g > 200 and r < 140 and b < 140:
                n += 1
    return n


def frames_a_second(log):
    """50 from a mic that keeps its rate. SDL's pretend one on a busy machine doesn't: the game measures it (9131 Hz,
    2026-12-28) and converts from the nearest real rate (8000), so that much more is sent a second"""
    rate = re.search(r'voice: the mic runs at (\d+) Hz \((\d+)\)', log)
    return 50 * (int(rate.group(1)) / int(rate.group(2)) if rate else 1)


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    temp = Path(tempfile.mkdtemp(prefix='gevr-talk-'))

    # a. Push to talk
    folder = temp / 'push'
    code, _ = run(build, rom, folder, script(PUSH), {'goldeneye-vr.ini': INI.format('VoiceTalk=1\n')}, ENV)
    log = gevr_log(folder)
    check('a. hosted, in the match', 'net: Multiplayer server hosted' in log and 'Match launched' in log, f'exit {code}; log in {folder}')
    check('a. the mic opens', 'voice: capture open' in log)
    waits = re.findall(r'voice: talk waits for its key \(push to talk\) at packet (\d+)', log)
    ons = [int(n) for n in re.findall(r'voice: talk on \(push to talk\) at packet (\d+)', log)]
    offs = [(int(a), int(b)) for a, b in re.findall(r'voice: talk off, (\d+) frames sent, at packet (\d+)', log)]
    check('a. shut until T: nothing sent before the first press', waits == ['0'] and ons[:1] == [0], f'waits {waits}, ons {ons}')
    check('a. T held and let go twice: two talks', len(ons) == 2 and len(offs) == 2, f'ons {ons}, offs {offs}')
    check('a. the input saw T', log.count('input: talk held') == 2 and log.count('input: talk let go') == 2)
    if len(ons) == 2 and len(offs) == 2:
        # 2 s held and the 0.25 s tail at 50 frames a second; a hidden window's frames come unevenly
        second = frames_a_second(log)
        check('a. held 2 s, it sends the while', 0.7 <= offs[0][0] / (2.25 * second) <= 1.17, f'{offs[0][0]} frames, {second:.0f} a second')
        check('a. let go, nothing until T again', ons[1] == offs[0][1], f'off at {offs[0][1]}, next on at {ons[1]}')
        check('a. held 1.5 s', 0.63 <= offs[1][0] / (1.75 * second) <= 1.17, f'{offs[1][0]} frames')
    shots = folder / 'shots'
    box = (0.0, 0.70, 0.45, 1.0)
    before, talking, after = (green_pixels(shots / f'{n}.bmp', box) if (shots / f'{n}.bmp').exists() else -1
                              for n in ('before', 'talking', 'after'))
    check('a. the HUD says TALKING while it sends', talking > 20, f'{talking} green pixels')
    check('a. and not before or after', 0 <= before < 5 and 0 <= after < 5, f'before {before}, after {after}')

    # b. Toggle
    folder = temp / 'toggle'
    code, _ = run(build, rom, folder, script(TOGGLE), {'goldeneye-vr.ini': INI.format('VoiceTalk=2\n')}, ENV)
    log = gevr_log(folder)
    ons = [int(n) for n in re.findall(r'voice: talk on \(toggle\) at packet (\d+)', log)]
    offs = [int(a) for a in re.findall(r'voice: talk off, (\d+) frames sent, at packet \d+', log)]
    check('b. a press turns it on, the next off', ons == [0] and len(offs) == 1, f'exit {code}; ons {ons}, offs {offs}')
    check('b. on for the 3 s between the presses', bool(offs) and 0.8 <= offs[0] / (3 * frames_a_second(log)) <= 1.17,
          f'{offs}, {frames_a_second(log):.0f} a second')

    # c. Open mic: as before
    folder = temp / 'open'
    code, _ = run(build, rom, folder, script(OPEN), {'goldeneye-vr.ini': INI.format('')}, ENV)
    log = gevr_log(folder)
    sent = [int(n) for n in re.findall(r'voice: mic \d+ frames encoded, (\d+) sent', log)]
    check('c. open mic sends with no key', bool(sent) and max(sent) > 200, f'exit {code}; sent {sent}')
    check('c. no talk gate', 'voice: talk' not in log)
    print('PASS' if not failed else 'FAIL: ' + ', '.join(failed))
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
