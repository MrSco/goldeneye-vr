"""Floating VR arms (#423): another player's hands are first person's own, as that
player's headset draws them.
# gevr_run_tests: hosts on the game's port
# gevr_run_tests: timeout 2400

Two hidden copies of the PC game. Copy B joins flat with test controllers held still
in its view (flat_headset.c GEVR_TEST_STEREO_HANDS) and sends what a headset sends
for them (GEVR_TEST_FAKE_AVATAR=3: gevr_avatar.c's own capture); B's own first
person draws them in stereo, as the headset does (bondview2.c maybe_mp_interface).
Copy A hosts with VR player arms: Floating (RemoteVrArms=1) and puts its camera at
B's tracked head (gevr_warp.txt "eyes 1": B's body not drawn there).

For each art set (the cartridge's in the default, jungle and snow sleeves, Bean,
Bean with the Community Edition, GoldenEye X) and each thing in B's hand (nothing,
a PP7, a KF7, a remote mine), each copy's hands are found as what a shot with the
first-person hands has and one without them ("hands off") lacks:

  a. A's floating hands of B, seen from B's head, cover what B's own hands cover:
     their silhouettes' intersection over union at least MATCH, and neither
     reaches far from the other's (no doubled sleeve, arm on a hand or gap at the
     wrist one side has and the other does not);
  b. A draws them where B's controllers are, at all (each mask at least MIN_PIXELS);
  c. A draws B's held gun in the floating hand once, not the held one too (log);
  d. both copies still running.

Shots from the front, the side and behind (A standing there) go on one sheet per art
set and item with the pair compared (GEVR_REMOTE_HANDS_OUT, else the run folder:
kept when a check fails). Needs a PC build, the ROM, Bean's files, the Community
Edition updater and gex-6a.z64 (the owner's test assets).
"""
import math
import os
import re
import shutil
import sys
import tempfile
import time
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw

from gevr_testcc import link_dir, unlink_dir
from test_campaign_level_sweep import asset, ce_overlay
from test_catch_oddjob_sync import Copy, wait
from test_oddjob_hats_play import bean_files
from test_photo_sync import put
from test_split_playtest import find_build, find_rom

INI = ('[VR]\nFrameRate=60\nMpMode=0\nMpScenario=0\nMpBotMode=0\nMpBotCount=0\nMpStage=27\nMpLength=1\n'
       'MpLobby=1\nMpWarmup=0\nMpChr=0\nRemoteVrArms={arms}\nMpHands={hands}\n'
       'XblaVisualsMode={bean}\nBeanCommunityEdition={ce}\nGexGuns={gex}\n')
# art set: (bean, ce, gex, the remote player's Hands: 0 auto, 4 jungle, 5 snow)
ARTS = {
    'n64': (0, 0, 0, 0),
    'n64-jungle': (0, 0, 0, 4),
    'n64-snow': (0, 0, 0, 5),
    'bean': (1, 0, 0, 0),
    'bean-ce': (1, 1, 0, 0),
    'gex': (0, 0, 1, 0),
}
# what B holds: the item (gevr_cheat.txt "hold N", with ammo: an empty gun's NO AMMO
# label is B's own HUD, not its hands), None for B's start (unarmed)
ITEMS = [('unarmed', None), ('pp7', 4), ('kf7', 8), ('mine', 29)]
MATCH = 0.80          # intersection over union of the two silhouettes
MIN_PIXELS = 400      # a hand pair at this distance covers thousands
FAR = 12              # pixels: no part of one silhouette this far from the other's
DRAWN = re.compile(r'remote arms: player 1 drawn, hands 3, rig arms capped 1')
GUN = 'remote arms: player 1 holds a gun in the floating hand 0, as first person holds it'


def mask(on, off):
    """the pixels a shot with the hands has and the same shot without them lacks"""
    a, b = Image.open(on).convert('RGB'), Image.open(off).convert('RGB')
    diff = ImageChops.difference(a, b).convert('L')
    return diff.point(lambda v: 255 if v > 12 else 0)


def count(m):
    return sum(1 for v in m.getdata() if v)


def compare(ma, mb):
    """intersection over union, and how many pixels of each lie more than FAR from the other"""
    da, db = list(ma.getdata()), list(mb.getdata())
    inter = sum(1 for x, y in zip(da, db) if x and y)
    union = sum(1 for x, y in zip(da, db) if x or y)
    grow = lambda m: m.filter(__import__('PIL.ImageFilter', fromlist=['MaxFilter']).MaxFilter(2 * FAR + 1))
    ga, gb = list(grow(ma).getdata()), list(grow(mb).getdata())
    stray_a = sum(1 for x, y in zip(da, gb) if x and not y)
    stray_b = sum(1 for x, y in zip(db, ga) if x and not y)
    return (inter / union if union else 0.0), stray_a, stray_b


def overlay(ma, mb, size):
    """A's mask red, B's green: both yellow"""
    im = Image.new('RGB', size)
    im.paste((255, 0, 0), mask=ma)
    g = Image.new('RGB', size, (0, 255, 0))
    im = Image.composite(Image.blend(im, g, 0.5).point(lambda v: min(255, v * 2)), im, mb)
    return im


def sheet(path, title, tiles):
    """a row of (label, image) tiles at half size, labelled"""
    w, h = tiles[0][1].size
    w2, h2 = w // 2, h // 2
    out = Image.new('RGB', (w2 * len(tiles), h2 + 18), (20, 20, 20))
    d = ImageDraw.Draw(out)
    for i, (label, im) in enumerate(tiles):
        out.paste(im.convert('RGB').resize((w2, h2)), (i * w2, 18))
        d.text((i * w2 + 4, 3), label, fill=(255, 255, 255))
    d.text((out.width - 8 * len(title) - 4, 3), title, fill=(255, 255, 0))
    out.save(path)


def play(build, rom, root, art, extras, out, check):
    bean, ce, gex, hands = ARTS[art]
    host, player = Copy(build, rom, root / 'host'), Copy(build, rom, root / 'player')
    for c, arms, h in ((host, 1, 0), (player, 0, hands)):
        (c.folder / 'goldeneye-vr.ini').write_text(INI.format(arms=arms, hands=h, bean=bean, ce=ce, gex=gex))
        if gex:
            shutil.copy2(extras['gex'], c.folder / 'data' / 'gex.z64')
    player.env['GEVR_TEST_FAKE_AVATAR'] = '3'
    player.env['GEVR_TEST_STEREO_HANDS'] = '1'
    links = []
    if bean:
        for c in (host, player):
            pack = c.folder / 'texture-packs' / 'ge007-bean'
            pack.mkdir(parents=True, exist_ok=True)
            link_dir(extras['bean'], pack / 'files')
            links.append(pack / 'files')
            if ce:
                link_dir(extras['ce'], pack / 'ce')
                links.append(pack / 'ce')
    both = [host, player]
    shots = {}

    def shoot(copy, name):
        put(copy, 'gevr_script.txt', f'0 shot {name}')
        path = copy.folder / 'shots' / f'{name}.bmp'
        wait(lambda: path.exists() and path.stat().st_size > 0, 15, both)
        time.sleep(0.3)
        return path

    def hook(copy, file, text, logline):
        before = copy.log().count(logline)
        put(copy, file, text)
        ok = wait(lambda: copy.log().count(logline) > before, 15, both)
        time.sleep(0.6)   # a few frames with it
        return ok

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
        if not check('the player joins', wait(lambda: player.has('Connected! Assigned local slot'), 60, both)):
            return
        time.sleep(8)
        player.net('play')
        time.sleep(2)
        host.net('start')
        check('both copies spawn', wait(lambda: 'wears body' in host.log() and 'wears body' in player.log(), 120, both))
        time.sleep(4)
        put(host, 'gevr_warp.txt', 'front 1 120')
        check('the host stands in front of the player', wait(lambda: host.has('warphook: front of slot 1 at'), 20, both))
        m = re.search(r'warphook: front of slot 1 at (-?\d+) (-?\d+) (-?\d+) facing (-?[\d.]+)', host.log())
        check('b. the host draws B\'s floating hands', wait(lambda: DRAWN.search(host.log()) is not None, 30, both))
        items = [i for i in os.environ.get('GEVR_REMOTE_HANDS_ITEMS', '').split(',') if i]
        for item, cheat in [x for x in ITEMS if not items or x[0] in items]:
            if cheat:
                put(player, 'gevr_cheat.txt', f'hold{cheat} maxammo')
                wait(lambda: player.has(f'cheathook: hold item {cheat}'), 15, both)
                time.sleep(4)   # synced, and the first-person model loaded on the host
            tag = f'{art}-{item}'
            # B's own, in stereo, and A's of B from B's head: each on black ("hands only"),
            # with the hands and without them
            hook(host, 'gevr_warp.txt', 'eyes 1', 'warphook: eyes 1')
            pairs = {}
            for who, c in (('own', player), ('eyes', host)):
                world = shoot(c, f'{tag}-{who}-world')
                hook(c, 'gevr_warp.txt', 'hands only', 'warphook: hands only')
                on = shoot(c, f'{tag}-{who}-on')
                hook(c, 'gevr_warp.txt', 'hands off', 'warphook: hands off')
                off = shoot(c, f'{tag}-{who}-off')
                hook(c, 'gevr_warp.txt', 'hands on', 'warphook: hands on')
                hook(c, 'gevr_warp.txt', 'hands world', 'warphook: hands world')
                pairs[who] = (world, on, off)
            hook(host, 'gevr_warp.txt', 'eyes -1', 'warphook: eyes -1')
            (world_b, on_b, off_b), (world_a, on_a, off_a) = pairs['own'], pairs['eyes']
            views = [('front', shoot(host, f'{tag}-front'))]
            if m:
                x, y, z, t = int(m.group(1)), int(m.group(2)), int(m.group(3)), float(m.group(4))
                hook(host, 'gevr_warp.txt', 'slot 1 120', 'warphook: slot 1 at')
                views.append(('behind', shoot(host, f'{tag}-behind')))
                # side on: B's right, else B's left when a wall stops the warp short (ahead is
                # (-sin, cos), bondview2.c "front"; the warp walks from the nearest pad)
                th = math.radians(t)
                for sign in (1, -1):
                    want = (x + sign * 110 * math.cos(th), z + sign * 110 * math.sin(th))
                    before = host.log().count('warphook: pad ')
                    hook(host, 'gevr_warp.txt', f'at {want[0]:.0f} {y} {want[1]:.0f} {(t + sign * 90) % 360:.1f}',
                         'warphook: pad ')
                    got = re.findall(r'warphook: pad -?\d+ -> (-?\d+) -?\d+ (-?\d+)', host.log())[before:]
                    if got and math.dist(want, (int(got[-1][0]), int(got[-1][1]))) < 30:
                        break
                views.append(('side', shoot(host, f'{tag}-side')))
                hook(host, 'gevr_warp.txt', 'front 1 120', 'warphook: front of slot 1 at')
            ma, mb = mask(on_a, off_a), mask(on_b, off_b)
            iou, stray_a, stray_b = compare(ma, mb)
            na, nb = count(ma), count(mb)
            shots[item] = (iou, na, nb, stray_a, stray_b)
            size = Image.open(on_a).size
            sheet(out / f'{tag}.png', f'{tag} IoU {iou:.2f}',
                  [('B own (stereo)', Image.open(world_b)), ('A from B head', Image.open(world_a)),
                   ('masks A red B green', overlay(ma, mb, size))] + [(n, Image.open(p)) for n, p in views])
            check(f'b. {item}: both draw the hands ({na} and {nb} pixels)', na >= MIN_PIXELS and nb >= MIN_PIXELS)
            check(f'a. {item}: the floating hands are B\'s own (IoU {iou:.3f} >= {MATCH}; '
                  f'{stray_a} of A\'s and {stray_b} of B\'s pixels over {FAR} px from the other\'s)',
                  iou >= MATCH and stray_a <= na // 100 and stray_b <= nb // 100, str(out / f'{tag}.png'))
            if item in ('pp7', 'kf7'):
                check(f'c. {item}: the held gun is the floating hand\'s', host.has(GUN))
        check('d. both copies still running', host.alive() and player.alive())
    finally:
        for c in both:
            c.stop()
        for link in links:
            unlink_dir(link)   # the junction only, never the files behind it
    return shots


def main():
    build, rom, xbla = find_build(), find_rom(), bean_files()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    if not xbla:
        print("FAIL: needs Bean's files (GEVR_BEAN_FILES, or the main checkout's build/xbla-files)")
        return 1
    root = Path(tempfile.mkdtemp(prefix='gevr-remote-hands-match-'))
    extras = {'bean': xbla, 'gex': asset('GEVR_GEX_ROM', 'gex-6a.z64')}
    if not extras['gex']:
        print('FAIL: needs gex-6a.z64 (GEVR_GEX_ROM)')
        return 1
    # GEVR_REMOTE_HANDS_ARTS=n64,bean: only those (a quicker look while working)
    pick = [a for a in os.environ.get('GEVR_REMOTE_HANDS_ARTS', '').split(',') if a]
    wanted = [a for a in ARTS if not pick or a in pick]
    if any(ARTS[a][1] for a in wanted):
        extras['ce'], note = ce_overlay(xbla, root)
        if not extras['ce']:
            print('FAIL: the Community Edition overlay: ' + note)
            return 1
    out = Path(os.environ.get('GEVR_REMOTE_HANDS_OUT') or root / 'sheets')
    out.mkdir(parents=True, exist_ok=True)
    failed = []
    for art in wanted:
        def check(label, ok, detail='', art=art):
            print(('PASS ' if ok else 'FAIL ') + f'{art}: ' + label + (f' ({detail})' if detail else ''), flush=True)
            if not ok:
                failed.append(f'{art}: {label}')
            return ok
        play(build, rom, root / art, art, extras, out, check)
    print(f'sheets in {out}')
    print('PASS' if not failed else f'FAIL: {len(failed)} check(s) (logs in {root})')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
