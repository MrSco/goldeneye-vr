"""Blood: real guard hits in a hidden copy on Dam, in front of the rock wall."""
import math
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import time

from test_boot_straight import prepare, find_build, find_rom


def play(folder, ragdolls, enabled=1):
    ini = f'[VR]\nPlayMode=1\nFrameRate=60\nBloodPatch={enabled}\nRagdolls={ragdolls}\nDismemberment=0\nXblaVisualsMode=0\n'
    cmd, env, flags = prepare(find_build(), find_rom(), folder, '1000 key Return 200\n60000 quit\n',
                              {'goldeneye-vr.ini': ini})
    cmd += ['--no-launcher', '--boot-stage', '33', '--blood-probe']
    log = folder / 'gevr.log'

    def hook(name, text):
        tmp = folder / 'next.tmp'
        tmp.write_text(text + '\n')
        tmp.replace(folder / f'gevr_{name}.txt')

    def wait(pattern):
        until = time.monotonic() + 110
        while time.monotonic() < until and game.poll() is None:
            if log.exists() and re.search(pattern, log.read_text(errors='replace')):
                return
            time.sleep(.1)
        raise AssertionError(pattern)

    with open(folder / 'out.txt', 'wb') as out:
        game = subprocess.Popen(cmd, cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags)
        try:
            wait('intro-mode: 0 -> 4')
            hook('warp', 'at 20167 60 16893 180')
            wait('warphook: pad .* -> 20167')
            hook('cheat', 'invincible infammo spawn3')
            wait('cheathook: spawn 3: 3 guards')
            # A headshot, follow the fall, then put a round in the right guard's chest.
            script = ['300 capture', '900 move 0 -42 1', '1600 shot before', '1800 click 90',
                      '2100 move 0 10 23', '5300 shot down', '5800 move 210 -100 1',
                      '6600 shot right', '6800 click 90', '6950 shot body', '8800 quit']
            if os.environ.get('GEVR_BLOOD_EVIDENCE'):
                script += [f'{ms} shot f{ms + 8200}' for ms in range(1850, 5000, 75)]
            hook('script', '\n'.join(sorted(script, key=lambda cmd: int(cmd.split()[0]))))
            assert game.wait(timeout=80) == 0
        finally:
            if game.poll() is None:
                game.kill()
                game.wait()
            if dest := os.environ.get('GEVR_BLOOD_EVIDENCE'):
                target = Path(dest) / (str(ragdolls) if enabled else 'off')
                target.mkdir(parents=True, exist_ok=True)
                if log.exists():
                    shutil.copy2(log, target)
                for shot in (folder / 'shots').glob('*.bmp'):
                    shutil.copy2(shot, target)
    return log.read_text(errors='replace')


def check(text, ragdolls, enabled):
    # An off run must still have hit both targets.
    hits = re.findall(r'blood hit: part=(\d+) fatal=(\d+)', text)
    assert len(hits) == 2 and hits[0] == ('8', '1') and hits[1][0] == '15', hits
    if not enabled:
        assert 'blood: ' not in text
        return
    neck = re.findall(r'blood: pulse part=8 neck=1 tick=(\d+) body=(\d+) at=([-\d.,]+)', text)
    assert [int(t) for t, _, _ in neck] == [t + dt for t in range(0, 120, 24) for dt in (0, 2, 4, 6)], neck
    assert len({body for _, body, _ in neck}) == 1 and (int(neck[0][1]) > 0) == bool(ragdolls)
    points = [tuple(map(float, p.split(','))) for _, _, p in neck]
    # the jet follows the neck. A ragdoll falls at once; an animated death is one of 28 at random
    # (chr.c death_head), and in death_neck and death_head the guard holds his throat, on his feet
    # past the last pulse (2026-12-24): there the jet moves with him, and one left behind moves 0
    if ragdolls:
        assert points[0][1] - points[-1][1] > 70 and math.dist(points[0], points[-1]) > 100, points
    path = sum(math.dist(p, q) for p, q in zip(points, points[1:]))
    assert path > 15, (path, points)
    chest = re.findall(r'blood: pulse part=15 neck=0 tick=(\d+)', text)
    assert list(map(int, chest)) == [0, 2, 4, 6, 12, 14, 16, 18], chest
    ends = re.findall(r'blood: end neck=(\d) tick=(\d+)', text)
    assert len(ends) == 2 and all(int(n) == neck and life <= int(t) < life + 10
                                  for (n, t), (neck, life) in zip(ends, [(1, 120), (0, 24)])), ends
    head, torso = text.split('blood hit: part=15')
    for shot in (head, torso):
        assert 'blood: landed splat floor=1' in shot
        assert 'blood: active=0 sweeps=0' in shot
    activity = re.findall(r'blood: active=(\d+) sweeps=(\d+)', text)
    draws = re.findall(r'blood: draws=(\d+) tris=(\d+)', text)
    particles, sweeps = (max(map(int, col)) for col in zip(*activity))
    calls, triangles = (max(map(int, col)) for col in zip(*draws))
    assert 34 <= particles <= 96 and 1 <= sweeps <= 10, (particles, sweeps)
    assert calls == 1 and 0 < triangles <= 384, (calls, triangles)
    print(f'Ragdolls={ragdolls}, {particles} live drops, {sweeps} sweeps, {calls} draw, '
          f'{triangles} triangles peak, {text.count("blood: landed")} landing decals')


if __name__ == '__main__':
    for physics, blood in ((1, 1), (0, 1), (1, 0)):
        with tempfile.TemporaryDirectory(prefix='gevr-blood-') as root:
            check(play(Path(root), physics, blood), physics, blood)
