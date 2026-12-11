"""The Apple Watch's sound effects (owner 2026-12-09: the sounds GoldenEye's
own watch makes, on the watch app's pages and buttons, with a switch of their
own). The app ships no game audio: the game renders the sounds from the ROM
with its own sound player on a synthesizer of its own
(src/game/gevr_watchmusic.c) when the watch asks (GEVR_COMP_CMD_MODEL,
GEVR_COMP_MODEL_SOUNDS), and sends them as GEVR_COMP_MODEL parts: the "GEWS"
header gevr_companion.h describes, then IMA ADPCM (docs/apple-watch.md).

The hidden, muted PC game in Dam with the watch companion on and its relay on
loopback (GEVR_WATCH_RELAY); this test plays the iPhone and the watch:

1. The state carries the sounds' hash (soundsHash), the same every time.
2. Asked for, the sounds come back whole: every part of one hash, the header,
   the game's output rate, the five sounds GoldenEye's watch makes (the beep,
   the static, the option's choose, the watch up and down), each a sound's
   length and audible, the hash the state carries, and decoding to exactly the
   samples the header counts.
3. The game plays on while it renders, and a second ask is answered at once
   with the same sounds.

The sounds are written to the game's folder: as the watch keeps them
(watch-sounds.bin) and one .wav each.
Needs a PC build and the ROM, found as test_split_playtest.py finds them.
"""
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time
import wave
from pathlib import Path

from test_boot_straight import logs, prepare
from test_split_playtest import find_build, find_rom

MAGIC = 0x43574547
MODE_SOLO = 1
CMD_MODEL = 5
MODEL_SOUNDS = 0xFC
KIND_STATE, KIND_MODEL = 1, 6
SOUNDS_HASH_AT = 192
MODEL_HEAD = 16
# bondconstants.h: CAMERA_BEEP1_SFX, WATCH_STATIC_SFX, OPTION_CHOOSE_SFX, WATCH_ON_SFX, WATCH_OFF_SFX
SOUNDS = {159: 'beep', 236: 'static', 43: 'choose', 237: 'watch-on', 238: 'watch-off'}

STEP = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97,
        107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796,
        876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428,
        4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350,
        22385, 24623, 27086, 29794, 32767]
INDEX = [-1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8]


def fail(message, folder=None):
    print('FAIL:', message)
    if folder is not None:
        tail = [l for l in logs(folder).splitlines() if 'watch' in l][-20:]
        print('\n'.join(tail))
    sys.exit(1)


def decode(data, count):
    """IMA ADPCM, low nibble first, from predictor 0 and step index 0 (the watch's WatchSounds.decode)"""
    out, predictor, index = [], 0, 0
    for i in range(count):
        code = (data[i >> 1] >> (4 if i & 1 else 0)) & 15
        step = STEP[index]
        delta = step >> 3
        if code & 4: delta += step
        if code & 2: delta += step >> 1
        if code & 1: delta += step >> 2
        predictor = max(-32768, min(32767, predictor - delta if code & 8 else predictor + delta))
        index = max(0, min(88, index + INDEX[code]))
        out.append(predictor)
    return out


relay = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
relay.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 4 << 20)
relay.bind(('127.0.0.1', 0))
relay.settimeout(0.2)
port = relay.getsockname()[1]

lock = threading.Lock()
states = []            # (time, mode, soundsHash)
parts = {}             # (hash, parts) -> {part: data}
arrivals = []          # time of each complete answer
bad = []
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
            if p[5] == KIND_STATE and len(p) >= SOUNDS_HASH_AT + 2:
                states.append((time.monotonic(), p[8], struct.unpack_from('<H', p, SOUNDS_HASH_AT)[0]))
            elif p[5] == KIND_MODEL and p[8] == MODEL_SOUNDS and p[11] == 0:
                part, count = p[9], p[10]
                hash_, size = struct.unpack_from('<HH', p, 12)
                if len(p) != MODEL_HEAD + size:
                    bad.append(f'part {part}: {len(p)} bytes for {size}')
                got = parts.setdefault((hash_, count), {})
                got[part] = p[MODEL_HEAD:]
                if len(got) == count:
                    arrivals.append(time.monotonic())
                    parts[(hash_, count)] = {}
                    whole.append(b''.join(got[i] for i in range(count)))
            c = dict(press)
        relay.sendto(struct.pack('<IBBHBBBBB', MAGIC, 1, 3, 1, 80, c['seq'], c['command'], c['arg'], c['item']), addr)


whole = []


def send(command, arg=0, item=0):
    with lock:
        press.update(seq=(press['seq'] + 1) & 0xFF, command=command, arg=arg, item=item)
    return time.monotonic()


def wait_sounds(seconds, after):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        with lock:
            if len(whole) > after:
                return whole[after]
        time.sleep(0.05)
    return None


build, rom = find_build(), find_rom()
if build is None or rom is None:
    fail('no PC build or no ROM')
folder = Path(tempfile.mkdtemp(prefix='gevr-companion-sounds-'))
script = '240000 quit\n'
cmd, env, flags = prepare(build, rom, folder, script, env_extra={'GEVR_WATCH_RELAY': f'127.0.0.1:{port}'})
(folder / 'goldeneye-vr.ini').write_text('[VR]\nFrameRate=60\nWatchCompanion=1\n')
cmd += ['--no-launcher', '--boot-stage', '33']
threading.Thread(target=phone, daemon=True).start()
started = time.monotonic()
with open(folder / 'out.txt', 'wb') as out:
    game = subprocess.Popen(cmd, cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags)
    try:
        # ---- 1. the state's sounds hash
        playing = None
        end = time.monotonic() + 40
        while time.monotonic() < end and playing is None:
            with lock:
                run = [s for s in states if s[0] - started > 8 and s[1] == MODE_SOLO]
            if len(run) >= 10:
                playing = run
            time.sleep(0.1)
        if playing is None:
            fail(f'no mission states over the relay ({len(states)} states)', folder)
        hashes = {s[2] for s in playing}
        if len(hashes) != 1 or 0 in hashes:
            fail(f'the states\' soundsHash is {sorted(hashes)}, not one nonzero hash', folder)
        state_hash = hashes.pop()

        # ---- 2. asked for: the sounds, rendered and sent
        t = send(CMD_MODEL, 0, MODEL_SOUNDS)
        data = wait_sounds(20, 0)
        took = time.monotonic() - t
        if data is None:
            fail('the sounds did not come within 20 s', folder)
        if bad:
            fail(f'parts of the wrong size: {bad}', folder)
        magic, fmt, count, hash_, rate = data[:4], data[4], data[5], *struct.unpack_from('<HI', data, 6)
        if magic != b'GEWS' or fmt != 1:
            fail(f'the sounds\' header is {data[:8]!r}', folder)
        if hash_ != state_hash:
            fail(f'the sounds carry hash {hash_:04x}, the state {state_hash:04x}', folder)
        if rate != 22050:
            fail(f'the sounds are at {rate} Hz, not the game\'s 22050', folder)
        entries = [struct.unpack_from('<HHI', data, 12 + 8 * i) for i in range(count)]
        ids = [e[0] for e in entries]
        if sorted(ids) != sorted(SOUNDS):
            fail(f'the sounds are {ids}, not GoldenEye\'s watch\'s {sorted(SOUNDS)}', folder)
        at = 12 + 8 * count
        if len(data) != at + sum((e[2] + 1) // 2 for e in entries):
            fail(f'{len(data)} bytes for {[e[2] for e in entries]} samples', folder)
        lines, loudest = [], 0
        for sound, _, samples in entries:
            name = SOUNDS[sound]
            pcm = decode(data[at:], samples)
            at += (samples + 1) // 2
            if not 0.02 * rate <= samples <= 6 * rate:
                fail(f'the {name} lasts {samples / rate:.2f} s', folder)
            peak = max(abs(x) for x in pcm)
            loudest = max(loudest, peak)
            if peak < 1000:
                fail(f'the {name} is silent (peak {peak})', folder)
            with wave.open(str(folder / f'watch-sound-{name}.wav'), 'wb') as w:
                w.setnchannels(1)
                w.setsampwidth(2)
                w.setframerate(rate)
                w.writeframes(struct.pack(f'<{len(pcm)}h', *pcm))
            lines.append(f'{name} {samples / rate:.2f} s peak {peak}')
        if loudest < 16000:
            fail(f'the loudest sound peaks at {loudest}: not set to the full range', folder)
        (folder / 'watch-sounds.bin').write_bytes(data)   # the watch's own file, for a simulator
        print(f'sounds: {len(data)} bytes after {took:.1f} s: ' + ', '.join(lines))

        # ---- 3. the game played on, and a second ask comes at once
        with lock:
            during = [s for s in states if t <= s[0] <= t + took]
        if took > 2 and len(during) < took * 5:
            fail(f'{len(during)} states in the {took:.1f} s of rendering: the game stalled', folder)
        t2 = send(CMD_MODEL, 0, MODEL_SOUNDS)
        data2 = wait_sounds(5, 1)
        if data2 is None:
            fail('the second ask was not answered within 5 s', folder)
        if data2 != data:
            fail('the second ask sent other sounds', folder)
        with lock:
            later = {s[2] for s in states if s[0] > t2}
        if later != {state_hash}:
            fail(f'the soundsHash changed to {sorted(later)}', folder)
        print('\n'.join(l for l in logs(folder).splitlines() if 'watch sounds:' in l))
        print(f'second ask: {time.monotonic() - t2:.1f} s; sounds in {folder}')
    finally:
        stop.set()
        if game.poll() is None:
            game.kill()
        game.wait()
        relay.close()
print('PASS')
