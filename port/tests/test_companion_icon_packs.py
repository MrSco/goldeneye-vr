"""The Apple Watch's ammo icons with a texture pack on (owner 2026-12-07: "the same
icons that the in-game watch uses, hd/bean ones if they are enabled"). The watch
asks for an item's ammo icon (GEVR_COMP_MODEL_AMMO | item) and gets the picture
the game draws by its watch's counts: the HD pack's or XBLA's in place of the
N64's. The capture kept the N64 picture for everything (right for the models),
so the HD pack's icons never reached the watch; and a pack picture still
decoding must not be sent as the N64 one (the watch would keep it): nothing is
sent, and the watch's ask 3 s later gets the pack's.

The hidden, muted PC game in Dam, twice: with the HD pack (texture-packs/ge007-hd
linked to a GoldenEye-007-HD checkout, GEVR_HD_PACK) and with Bean (the
extracted XBLA files at texture-packs/ge007-bean/files, GEVR_BEAN_FILES). For
the PP7's 9mm round, the KF7's rifle round and the grenade, asked as the watch
asks (again every 3 s until it comes):

1. one textured rectangle, the picture bigger than the N64's (8x12, 8x28, 16x18);
2. the rectangle over the same part of it as over the N64's (5 of 8 across for
   the rounds, 14 of 16 for the grenade: the rest is padding) and running up
   the screen, so the watch's crop is the game's;
3. with the HD pack, the game logged an ask waiting for its picture, or the
   picture was decoded before the first ask (either is fine; the N64 picture
   never is).

Needs a PC build, the ROM, GEVR_HD_PACK and GEVR_BEAN_FILES (tools/gevr_run_tests.py
gives them all).
"""
import os
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

from companion_rig import CMD_MODEL, MODE_SOLO, Rig
from test_boot_straight import logs
from test_split_playtest import find_build, find_rom

AMMO_ICON = 0x80
N64 = {5: (8, 12, 5), 8: (8, 28, 5), 26: (16, 18, 14)}   # texture size, texels the rectangle draws across
SCRIPT = '5000 pad start 100\n6500 pad start 100\n120000 quit\n'


def link(target, at):
    at.parent.mkdir(parents=True, exist_ok=True)
    if os.name == 'nt':
        subprocess.run(['cmd', '/c', 'mklink', '/J', str(at), str(Path(target).resolve())], check=True,
                       stdout=subprocess.DEVNULL)
    else:
        os.symlink(Path(target).resolve(), at)


def unlink(at):
    """the link only, never what it points at"""
    if os.path.lexists(at) or at.is_dir():
        if os.name == 'nt':
            subprocess.run(['cmd', '/c', 'rmdir', str(at)], check=True)
        else:
            os.unlink(at)


def icon(data):
    """(texture w, h, texels across the rectangle draws, runs up the screen) of a one-rectangle capture"""
    ntex, ngroups = data[2], data[3]
    if data[0] != 1 or ntex != 1 or ngroups != 1:
        return None
    w, h = data[20], data[21]
    at = 20 + 4 + w * h * 2
    tex, count = data[at], struct.unpack_from('<H', data, at + 2)[0]
    if tex != 0 or count != 6:
        return None
    verts = [struct.unpack_from('<5h', data, at + 4 + i * 14) for i in range(6)]
    across = (max(v[3] for v in verts) - min(v[3] for v in verts)) / 512
    top = max(v[1] for v in verts)
    up = min(v[4] for v in verts if v[1] == top) > max(v[4] for v in verts if v[1] != top)
    return w, h, across, up


def run(name, ini, links, build, rom):
    folder = Path(tempfile.mkdtemp(prefix=f'gevr-icon-{name}-'))
    made = []
    try:
        for target, at in links:
            link(target, folder / at)
            made.append(folder / at)
        rig = Rig(build, rom, folder, SCRIPT, '[VR]\nFrameRate=60\nWatchCompanion=1\n' + ini,
                  args=['--no-launcher', '--boot-stage', '33'])
        try:
            if rig.wait_for(lambda s: s['mode'] == MODE_SOLO, 60) is None:
                rig.fail(f'{name}: never in the mission ({rig.modes()})')
            for weapon, (nw, nh, drawn) in N64.items():
                ask, data = AMMO_ICON | weapon, None
                for _ in range(5):   # as the watch: again after 3 s if it never came
                    rig.send(CMD_MODEL, 0, ask)
                    data = rig.model(ask, 3)
                    if data is not None:
                        break
                if data is None:
                    rig.fail(f"{name}: item {weapon}'s ammo icon never came")
                got = icon(data)
                if got is None:
                    rig.fail(f"{name}: item {weapon}'s ammo icon is not one textured rectangle")
                w, h, across, up = got
                if w <= nw or h <= nh:
                    rig.fail(f"{name}: item {weapon}'s ammo icon is {w}x{h}: the N64 picture ({nw}x{nh}), "
                             "not the pack's")
                if abs(across * nw - drawn) > 0.25 or not up:
                    rig.fail(f"{name}: item {weapon}'s ammo icon's rectangle covers {across * nw:.2f} of "
                             f'{nw} across (want {drawn}), running {"up" if up else "down"} the screen')
                print(f"{name}: item {weapon}'s ammo icon {w}x{h}, {drawn}/{nw} across, upright")
            waited = 'waits for its texture pack picture' in logs(folder)
            print(f'{name}: an ask waited for its pack picture: {waited}')
        finally:
            rig.close()
    finally:
        for at in made:
            unlink(at)
    return folder


def main():
    build, rom = find_build(), find_rom()
    bean, hd = os.environ.get('GEVR_BEAN_FILES'), os.environ.get('GEVR_HD_PACK')
    if not build or not rom or not bean or not hd or not (Path(bean) / 'original').is_dir() \
            or not (Path(hd) / 'GOLDENEYE').is_dir():
        print('FAIL: needs a PC build, the ROM, the XBLA files and the HD pack '
              '(GEVR_PC_BUILD, GEVR_GE_ROM, GEVR_BEAN_FILES, GEVR_HD_PACK)')
        return 1
    run('hd', 'ActiveTexturePack=ge007-hd\n', [(hd, Path('texture-packs') / 'ge007-hd')], build, rom)
    run('bean', 'XblaVisualsMode=1\nActiveTexturePack=ge007-bean\n',
        [(bean, Path('texture-packs') / 'ge007-bean' / 'files')], build, rom)
    print('PASS')
    return 0


if __name__ == '__main__':
    sys.exit(main())
