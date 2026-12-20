"""Floating VR arms (#423): every floating hand draws a whole forearm, on every art set.
# gevr_run_tests: hosts on the game's port

With VR player arms: Floating (RemoteVrArms=1) a remote VR player's rig arms are
capped into the shoulders and first-person hands float at the tracked grips
(gevr_remote_arms.c). The owner watched a Quest player from the PC build
(2026-12-20, N64 art, fedora outfit): "floating hands/arms offhand is missing
forarm and half sleeve and primary hand is missing half of sleeve". The shared
sleeve was squashed to a quarter of its length (a stub at the wrist, the
taser hand's bare forearm sticking out of it, the watch arm's forearm gone),
and it is the watch laser's first-person sleeve: an open half shell, only the
side first person sees, so from the other side half of it was not there.

Three hidden copies of the PC game: A hosts a deathmatch (Slappers Only) with
Floating arms, B and C join flat but send a tracked VR pose
(GEVR_TEST_FAKE_AVATAR=1), each holding one gesture
(GEVR_TEST_FAKE_AVATAR_PHASE): B the relaxed fist and the watch arm, C the
pointing hand and the gripping hand. B and C wear different sleeves (MpHands).
A stands round each of them in turn (gevr_warp.txt "at", front and both
sides), takes a shot, then a burst of frames while the floating hands are
drawn on every other frame and the joiners' bodies and the level's rooms on
none, the view mid grey behind them (gevr_remote_arms.txt "blink", PC only):
what differs between two frames of it is what the floating hands drew,
whatever their colour (a black sleeve differs from nothing in front of a
tuxedo or a dark wall). "probe" logs where each hand's wrist and the far end
of its whole forearm (the elbow: the cartridge's sleeve at its full length
from where it starts on that hand, gevr_remote_hands_data.h) land on the
screen, and a whole sleeve's radius there. For every hand in every view where
its forearm is in sight:

  a. the arm is continuous from the wrist to the elbow: the floating parts
     cover the forearm's line the whole way from the hand to 90% of the way to
     the elbow (the squashed sleeve stopped at a quarter, the forearm with it);
  b. the forearm is whole across: along that line its drawn width is at least
     two thirds of a whole sleeve's radius (a bare forearm is narrower than the
     sleeve, a sliver of shell is much narrower);
  c. it stops at the elbow: past the elbow's rim nothing floating is drawn (no
     sleeve running up through the chest);

and A's log says both of each joiner's hands are drawn, each in its sleeve
and the sleeve's mirrored half ("hands 3, sleeves 3, ..., sleeves closed 3").
That the two halves close the sleeve all round is the model's own geometry
(the watch laser's sleeves are open shells, cut along one plane: a shell's
open side shows its inside, as wide as the whole): test_remote_hands_data.py
checks it on every outfit's sleeve.

Every art set: the cartridge's models, Bean (the XBLA files), GE-X and Bean
with the Community Edition. GE-X's hands are its own models in their own
sleeves, placed on the tracked hand by their own fit, not the PP7 hand's: the
probe's line is not on them, so for GE-X the test checks that both hands draw
in their own sleeves and leaves the look to the shots. The shots, probes and
measured masks ("_look") stay in the run's temp when the test fails
(GEVR_KEEP_SHOTS=<dir>: copied there, as a passing test's temp is deleted).

The windows stay hidden and nothing goes online (GEVR_TEST_LOOPBACK=1, the
services' URLs at 127.0.0.1:9). Needs a PC build, the ROM, Bean's files, the
GE-X ROM and the Community Edition updater (tools/gevr_run_tests.py finds them).
"""
import json
import math
import os
import re
import sys
import tempfile
import time
from pathlib import Path

import numpy as np
from PIL import Image

from gevr_testcc import link_dir, unlink_dir
from test_campaign_level_sweep import asset, ce_overlay
from test_catch_oddjob_sync import Copy, wait
from test_oddjob_hats_play import bean_files
from test_photo_sync import put
from test_split_playtest import find_build, find_rom

# Slappers Only (MpWeaponSet=0): no pickup on the floor behind a forearm (a black
# gun behind a black sleeve differs from nothing)
INI = ('[VR]\nFrameRate=60\nMpMode=0\nMpScenario=0\nMpBotMode=0\nMpBotCount=0\nMpStage=27\nMpLength=0\n'
       'MpWeaponSet=0\n'
       'MpLobby=1\nMpWarmup=0\nMpChr=0\nRemoteVrArms={arms}\nMpHands={hands}\n'
       'XblaVisualsMode={bean}\nBeanCommunityEdition={ce}\nGexGuns={gex}\n')
VIDEO = '[Video]\nDefaultWidth=1280\nDefaultHeight=720\nDefaultFullscreen=0\n'
FLOATING = re.compile(r'remote arms: player (\d+) floating, style (\d+), right hand (\d+), left hand (\d+)')
FRONT = re.compile(r'warphook: front of slot (\d+) at (-?[\d.]+) (-?[\d.]+) (-?[\d.]+) facing (-?[\d.]+)')
DRAWN = re.compile(r'remote arms: player (\d+) drawn, hands (\d+), sleeves (\d+), rig arms capped \d+'
                   r'(?:, sleeves closed (\d+))?')
PROBE = re.compile(r'remote arms: test: player (\d+) hand (\d+) kind (\d+) wrist (-?[\d.]+) (-?[\d.]+) '
                   r'elbow (-?[\d.]+) (-?[\d.]+) radius ([\d.]+) ([\d.]+)')
# gevr_look.h GEVR_HANDS_*: Auto, tuxedo, blue suit, boiler suit, jungle, snow
HANDS = {'auto': 0, 'tuxedo': 1, 'blue': 2, 'boiler': 3, 'jungle': 4, 'snow': 5}
# gevr_remote_arms.h GevrRemoteHandModel
KINDS = {1: 'watch arm', 2: 'fist', 3: 'grip', 4: 'point', 5: 'GE-X'}
# the art sets: Bean, Community Edition, GE-X; the two joiners' sleeves
ARTS = {
    'n64': (0, 0, 0, ('auto', 'jungle')),
    'bean': (1, 0, 0, ('blue', 'snow')),
    'gex': (0, 0, 1, ('tuxedo', 'boiler')),
    'ce': (1, 1, 0, ('boiler', 'auto')),
}
VIEWS = (0, 70, -70)        # degrees round the player from its front
REACH = 125                 # how far from the player A stands
DIFF = 3                    # a pixel the floating hands changed this much (0-255) is theirs (the
                            # burst's frames differ in nothing else: 1 is the dither, a navy sleeve
                            # on a dark wall in Bean's light is 3 to 10)
BURST = 6                   # frames a blink burst keeps


def load(path):
    return np.asarray(Image.open(path).convert('RGB'), np.int16)


def blink_pair(frames):
    """of a burst taken while the floating hands blink (drawn every other game
    frame), the two frames next to each other that differ most: one with them,
    one without (a redraw between game frames repeats one)"""
    best = None
    for a, b in zip(frames, frames[1:]):
        n = int((np.abs(a - b).max(2) >= DIFF).sum())
        if best is None or n > best[0]:
            best = (n, a, b)
    return best[1], best[2]


def mask_of(a, b):
    m = np.abs(a - b).max(2) >= DIFF
    # opened (eroded, then grown back) by two pixels: the body's idle sway and the
    # scene's edges between the two shots are thin lines, a hand or a sleeve is not
    k = range(-2, 3)
    eroded = np.ones_like(m)
    for dy in k:
        for dx in k:
            eroded &= np.roll(np.roll(m, dy, 0), dx, 1)
    opened = np.zeros_like(m)
    for dy in k:
        for dx in k:
            opened |= np.roll(np.roll(eroded, dy, 0), dx, 1)
    return opened & m


def picture(img):
    """the rows and columns the game's picture fills (the window letterboxes it)"""
    lit = img.max(2) > 6
    rows, cols = np.nonzero(lit.any(1))[0], np.nonzero(lit.any(0))[0]
    return rows.min(), rows.max() + 1, cols.min(), cols.max() + 1


def to_px(ndc, rect):
    top, bottom, left, right = rect
    return np.array([left + (ndc[0] + 1) * 0.5 * (right - left), top + (1 - ndc[1]) * 0.5 * (bottom - top)])


def measure(mask, wrist, elbow, radius, rect):
    """along the forearm's line from the wrist (0) to the elbow (1) and on past it:
    which samples the floating parts cover, and their drawn width across it there in
    pixels (None off the picture); radius(t), a whole sleeve's radius there in pixels,
    bounds the search"""
    top, bottom, left, right = rect
    d = elbow - wrist
    length = float(np.linalg.norm(d))
    u = d / length
    n = np.array([-u[1], u[0]])
    ys, xs = np.nonzero(mask)
    pts = np.stack([xs + 0.5, ys + 0.5], 1) - wrist
    along = pts @ u / length
    across = pts @ n
    out = []
    for t in np.arange(0.0, 2.01, 0.05):
        x, y = wrist + d * t
        edge = radius(t) + 2
        if not (left + edge <= x < right - edge and top + edge <= y < bottom - edge):
            out.append((round(float(t), 2), None))
            continue
        sel = (np.abs(along - t) <= 0.025) & (np.abs(across) <= 1.5 * radius(t) + 4)
        if not sel.any():
            out.append((round(float(t), 2), 0.0))
            continue
        a = np.sort(across[sel])
        # the run of drawn pixels across the line nearest it (gaps over 2 px split it)
        gap = 2.5
        runs, start = [], a[0]
        for x, y in zip(a, a[1:]):
            if y - x > gap:
                runs.append((start, x))
                start = y
        runs.append((start, a[-1]))
        near = min(runs, key=lambda r: 0 if r[0] <= 0 <= r[1] else min(abs(r[0]), abs(r[1])))
        width = near[1] - near[0] if near[0] - 0.25 * radius(t) <= 0 <= near[1] + 0.25 * radius(t) else 0.0
        out.append((round(float(t), 2), float(width)))
    return length, out


def play(build, rom, root, art, extras, check):
    bean, ce, gex, sleeves = ARTS[art]
    host = Copy(build, rom, root / 'host')
    players = [Copy(build, rom, root / f'player{i + 1}') for i in range(2)]
    copies = [host] + players
    (host.folder / 'goldeneye.ini').write_text(VIDEO)
    (host.folder / 'goldeneye-vr.ini').write_text(INI.format(arms=1, hands=0, bean=bean, ce=ce, gex=gex))
    for i, p in enumerate(players):
        (p.folder / 'goldeneye-vr.ini').write_text(INI.format(arms=0, hands=HANDS[sleeves[i]], bean=0, ce=0, gex=0))
        p.env['GEVR_TEST_FAKE_AVATAR'] = '1'
        p.env['GEVR_TEST_FAKE_AVATAR_PHASE'] = str(i * 2)   # B: fist + watch arm; C: point + grip
    links = []
    if gex:
        import shutil
        shutil.copy2(extras['gex'], host.folder / 'data' / 'gex.z64')
    if bean:
        pack = host.folder / 'texture-packs' / 'ge007-bean'
        pack.mkdir(parents=True, exist_ok=True)
        link_dir(extras['bean'], pack / 'files')
        links.append(pack / 'files')
        if ce:
            link_dir(extras['ce'], pack / 'ce')
            links.append(pack / 'ce')
    views = []
    try:
        host.start()
        wait(lambda: host.has('vr: session driven'), 90, [host])
        time.sleep(3)
        host.net('host deathmatch')
        check('the host hosts and opens the lobby', wait(lambda: host.has('net: Multiplayer server hosted on port')
                                                         and host.has('net: config applied: the pre-match lobby'), 90, [host]))
        for i, p in enumerate(players):
            p.start()
            started = copies[:i + 2]
            wait(lambda: p.has('vr: session driven'), 90, started)
            time.sleep(3)
            p.net('join 127.0.0.1')
            check(f'player {i + 1} joins', wait(lambda: p.has('Connected! Assigned local slot'), 90, started))
        time.sleep(8)
        for p in players:
            p.net('play')
        time.sleep(2)
        host.net('start')
        check('every copy spawns every player',
              wait(lambda: all(spawned(c.log()) >= {0, 1, 2} for c in copies), 120, copies))
        time.sleep(3)
        shots = host.folder / 'shots'
        for slot in (1, 2):
            put(host, 'gevr_warp.txt', f'front {slot} {REACH}')
            if not wait(lambda: FRONT.search(host.log()) and any(int(m[0]) == slot for m in FRONT.findall(host.log())),
                        20, copies):
                check(f'the host stands in front of player {slot}', False)
                continue
            _, x, y, z, theta = [m for m in FRONT.findall(host.log()) if int(m[0]) == slot][-1]
            x, y, z, theta = float(x), float(y), float(z), float(theta)
            for phi in VIEWS:
                a = math.radians(theta + phi)
                hx, hz = x - math.sin(a) * REACH, z + math.cos(a) * REACH
                facing = (theta + phi + 180.0) % 360.0
                mark = len(host.log())
                put(host, 'gevr_warp.txt', f'at {hx:.1f} {y:.1f} {hz:.1f} {facing:.1f}')
                time.sleep(2.5)
                name = f'p{slot}_v{phi:+d}'.replace('+', 'p').replace('-', 'm')
                put(host, 'gevr_remote_arms.txt', 'probe')
                time.sleep(1.0)
                put(host, 'gevr_script.txt', f'0 shot {name}')
                wait(lambda: (shots / f'{name}.bmp').exists(), 10, copies)
                put(host, 'gevr_remote_arms.txt', 'blink')
                wait(lambda: host.log().count('floating hands blinking') > len(views), 10, copies)
                put(host, 'gevr_script.txt', f'0 burst {name}_blink {BURST}')
                wait(lambda: f'wrote the burst {name}_blink,' in host.log(), 20, copies)
                put(host, 'gevr_remote_arms.txt', 'show')
                wait(lambda: host.log().count('floating hands shown') > len(views), 10, copies)
                probes = {}
                for m in PROBE.findall(host.log()[mark:]):
                    if int(m[0]) == slot:
                        probes[int(m[1])] = (int(m[2]), (float(m[3]), float(m[4])), (float(m[5]), float(m[6])),
                                             (float(m[7]), float(m[8])))
                views.append((slot, phi, name, probes))
        check('every copy still running', all(c.alive() for c in copies))
    finally:
        for c in copies:
            c.stop()
        for link in links:
            unlink_dir(link)   # the junction only, never the player's files behind it

    seen = [tuple(map(int, m)) for m in FLOATING.findall(host.log())]
    check('the host draws both joiners\' floating hands', {p for p, *_ in seen} >= {1, 2}, f'{sorted(set(seen))}')
    shots = host.folder / 'shots'
    tested = {}
    for slot, phi, name, probes in views:
        burst = [shots / f'{name}_blink_{i:03d}.bmp' for i in range(BURST)]
        if not (shots / f'{name}.bmp').exists() or not all(p.exists() for p in burst):
            check(f'{name}: the shot and the burst taken', False)
            continue
        shot = load(shots / f'{name}.bmp')
        rect = picture(shot)
        mask = mask_of(*blink_pair([load(p) for p in burst]))
        # what the floating hands drew, red, on the shot, with each forearm's line (wrist green, elbow blue)
        look = shot.astype(np.uint8).copy()
        look[mask] = (look[mask] // 2 + np.array([127, 0, 0])).astype(np.uint8)
        for hand, (kind, w, e, r) in probes.items():
            a, b = to_px(w, rect), to_px(e, rect)
            for f in np.linspace(0, 1, 200):
                x, y = (a + (b - a) * f).astype(int)
                if 0 <= x < mask.shape[1] and 0 <= y < mask.shape[0]:
                    look[y, x] = (0, int(255 * (1 - f)), int(255 * f))
        Image.fromarray(look).save(shots / f'{name}_look.png')
        (shots / f'{name}_probe.json').write_text(json.dumps(probes))
        for hand, (kind, w, e, r) in sorted(probes.items()):
            wrist, elbow = to_px(w, rect), to_px(e, rect)
            half = (rect[1] - rect[0]) / 2   # the probe's radius is on the view's half height
            rw, re_ = r[0] * half, r[1] * half

            def radius(t, rw=rw, re_=re_):
                return rw + (re_ - rw) * min(max(t, 0.0), 1.0)
            length, line = measure(mask, wrist, elbow, radius, rect)
            label = f'{art} player {slot} {"right" if hand == 0 else "left"} {KINDS.get(kind, kind)} from {phi:+d} deg'
            if kind == 5:
                continue   # GE-X's own hand and sleeve: not on the PP7 hand's frame (below)
            if length < 40:
                print(f'note: {label}: the forearm points at the eye ({length:.0f} px), not measured', flush=True)
                continue
            if sum(wd is None for t, wd in line if t <= 1.0) > 4:
                print(f'note: {label}: the forearm leaves the picture, not measured', flush=True)
                continue
            line = [(t, wd) for t, wd in line if wd is not None]
            tested.setdefault((slot, hand), 0)
            tested[(slot, hand)] += 1
            gaps = [t for t, wd in line if t <= 0.9 and wd <= 0.0]
            check(f'a. {label}: continuous from the wrist to the elbow', not gaps,
                  f'{length:.0f} px, gaps at {gaps}')
            thin = [t for t, wd in line if 0.15 <= t <= 0.85 and wd < 2 * radius(t) / 3]
            check(f'b. {label}: whole across', not thin,
                  f'sleeve radius {rw:.0f}-{re_:.0f} px, widths '
                  + ' '.join(f'{t:.2f}:{wd:.0f}' for t, wd in line if 0.15 <= t <= 0.85))
            # past the elbow's rim (seen end on, the sleeve's oval reaches half as far again as
            # its radius) for a quarter forearm
            rim = 1 + (1.5 * re_ + 4) / length
            past = [t for t, wd in line if rim <= t <= rim + 0.25 and wd > 0.0]
            check(f'c. {label}: nothing past the elbow', not past, f'rim at {rim:.2f}, drawn at {past}')
    drawn = [tuple(int(x) if x else -1 for x in m) for m in DRAWN.findall(host.log())]
    for slot in (1, 2):
        if gex:
            # GE-X's hands wear their own sleeve: both hands drawn, no shared sleeve on them
            check(f'{art}: player {slot}\'s GE-X hands drawn, in their own sleeves',
                  (slot, 3, 0) in [(p, h, sl) for p, h, sl, _ in drawn] and seen
                  and all(r == 5 and l == 5 for p, _, r, l in seen if p == slot),
                  f'{sorted(set(d for d in drawn if d[0] == slot))}')
            continue
        check(f'{art}: player {slot}\'s hands drawn, each in a closed sleeve', (slot, 3, 3, 3) in drawn,
              f'{sorted(set(d for d in drawn if d[0] == slot))}')
        for hand in (0, 1):
            check(f'{art}: player {slot}\'s {"right" if hand == 0 else "left"} hand measured in a view',
                  tested.get((slot, hand), 0) > 0)


def spawned(text):
    return {int(p) for p in re.findall(r'look: player (\d+) \(look \d+\) wears body', text)}


def main():
    build, rom = find_build(), find_rom()
    wanted = [a.strip() for a in os.environ.get('GEVR_ARMS_ARTS', '').split(',') if a.strip()] or list(ARTS)
    need, extras = [], {}
    if not build or not rom:
        need.append('a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
    root = Path(tempfile.mkdtemp(prefix='gevr-remote-arms-whole-'))
    if any(ARTS[a][0] for a in wanted):
        extras['bean'] = bean_files()
        if not extras['bean']:
            need.append("Bean's files (GEVR_BEAN_FILES, or the main checkout's build/xbla-files)")
    if any(ARTS[a][2] for a in wanted):
        extras['gex'] = asset('GEVR_GEX_ROM', 'gex-6a.z64')
        if not extras['gex']:
            need.append('gex-6a.z64 (GEVR_GEX_ROM)')
    if any(ARTS[a][1] for a in wanted) and extras.get('bean'):
        extras['ce'], note = ce_overlay(extras['bean'], root)
        if not extras['ce']:
            need.append('the Community Edition overlay: ' + note)
    if need:
        print('FAIL: needs ' + '; '.join(need))
        return 1
    failed = []
    for art in wanted:
        def check(label, ok, detail='', art=art):
            print(('PASS ' if ok else 'FAIL ') + f'{art}: ' + label + (f' ({detail})' if detail else ''), flush=True)
            if not ok:
                failed.append(f'{art}: {label}')
        play(build, rom, root / art, art, extras, check)
    keep = os.environ.get('GEVR_KEEP_SHOTS')
    if keep:
        # the runner deletes a passing test's temp: the shots, probes and measured masks kept
        import shutil
        for art in wanted:
            for f in (root / art / 'host' / 'shots').glob('*'):
                if '_blink_' not in f.name:
                    (Path(keep) / art).mkdir(parents=True, exist_ok=True)
                    shutil.copyfile(f, Path(keep) / art / f.name)
    print('PASS' if not failed else f'FAIL: {len(failed)} check(s) (shots in {root})')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
