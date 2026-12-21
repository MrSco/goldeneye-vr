"""The XBLA look's pause watch against the release's, played: Dam on hidden, muted PC copies.

The release (Bean, in Xenia: Dam, all five pages, 2026-12-21) draws its watch otherwise than
GoldenEye's: the dial lit (its blue bezel, white numbers, yellow lume markers), the green face
half GoldenEye's brightness at the same alpha, and no hands while the watch is open. We drew
the XBLA look with GoldenEye's own: the dial darkened by the open watch's env colour 0xcd
(bondview2.c bondviewRenderWatch), the full green ramp (glass2.c sub_GAME_7F0A33F8), and the
hands through the face. bondview2.c gevrPauseWatchIsBean() now picks the release's.

Two copies, the watch opened and each page at the inventory's zoom (inventory, briefing) shot
SHOTS times; each measure is the median over the page's shots, so GoldenEye's static (a
random strike that snows the face for a moment) does not decide it:

  a. XBLA look: the dial's 12 o'clock marker above the face is lit (it was black), the face's
     green is the release's (measured 10-33 on the release, ~23 here; it was 27-40), and the
     dial's middle is no brighter than the face round it (the hands' hub was +11 there)
  b. the class's other side, GoldenEye's own look, stays GoldenEye's: the dial dark, the full
     green, the hands drawn

Needs a PC build (GEVR_PC_BUILD or tools/build_pc.py's), the ROM (GEVR_GE_ROM) and the
extracted XBLA files (GEVR_BEAN_FILES); gevr_run_tests.py gives them all.
"""
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_boot_straight import logs, prepare  # noqa: E402
from test_death_texture_memory import link, unlink  # noqa: E402
from test_split_playtest import find_build, find_rom  # noqa: E402

SKIP, PAUSE = 12000, 16000   # the intro skipped; START opens the watch on the mission status
SHOTS = 5
PAGES = {1: 'inventory', 4: 'briefing'}   # pages at GoldenEye's 4.6 degree zoom
SCREEN = '[Video]\nDefaultWidth=1280\nDefaultHeight=720\nDefaultFullscreen=0\n'


def script():
    lines = [f'{SKIP - 1} wait intro-mode: 0 -> 3', f'{SKIP} pad start 100', f'{SKIP + 200} wait intro-mode: 0 -> 4',
             f'{PAUSE} pad start 100', f'{PAUSE + 100} wait watch: open, game paused']
    t, page = PAUSE + 1500, 0
    for want in sorted(PAGES):
        while page < want:
            lines.append(f'{t} pad dpright 120')
            t += 1200   # the page's zoom runs 15 frames; the face opens again after it
            page += 1
        for k in range(SHOTS):
            lines.append(f'{t} shot p{want}_{k}')
            t += 350
    lines.append(f'{t + 500} quit')
    return '\n'.join(lines) + '\n'


def measures(path):
    """(the 12 o'clock marker's brightness, the face's green, the dial's middle less the face)"""
    import numpy as np
    from PIL import Image
    a = np.asarray(Image.open(path).convert('RGB')).astype(float)
    h, w, _ = a.shape
    cx, cy = w / 2, h / 2
    s = h / 720
    top = a[0:int(60 * s), int(cx - 40 * s):int(cx + 40 * s)].mean()
    yy, xx = np.mgrid[0:h, 0:w]
    r = np.hypot(yy - cy, xx - cx) / s
    face = a[(r > 60) & (r < 160)]
    green = float(np.median(face[:, 1]))
    hub = a[r < 25].mean() - float(np.median(face.mean(1)))
    return top, green, hub


def play(build, rom, bean):
    """{page: (top, green, hub) medians}; gevr.log"""
    import numpy as np
    folder = Path(tempfile.mkdtemp(prefix='gevr-beanface-'))
    at = folder / 'texture-packs' / 'ge007-bean' / 'files'
    ini = '[VR]\nFrameRate=60\n' + ('XblaVisualsMode=1\nActiveTexturePack=ge007-bean\n' if bean else 'XblaVisualsMode=0\n')
    try:
        cmd, env, flags = prepare(build, rom, folder, script(), {'goldeneye.ini': SCREEN, 'goldeneye-vr.ini': ini})
        env['SDL_AUDIODRIVER'] = 'dummy'
        if bean:
            link(bean, at)
        with open(folder / 'out.txt', 'wb') as out:
            try:
                subprocess.run(cmd + ['--no-launcher', '--boot-stage', '33'], cwd=folder, env=env, stdout=out,
                               stderr=subprocess.STDOUT, creationflags=flags, timeout=240)
            except subprocess.TimeoutExpired:
                pass
        got = {}
        for page in PAGES:
            m = [measures(f) for f in sorted((folder / 'shots').glob(f'p{page}_*.bmp'))]
            if len(m) >= 3:
                got[page] = tuple(float(np.median([x[i] for x in m])) for i in range(3))
        log = logs(folder)
    finally:
        if bean:
            unlink(at)
    return got, log, folder


def main():
    build, rom = find_build(), find_rom()
    files = os.environ.get('GEVR_BEAN_FILES')
    if not build or not rom or not files or not (Path(files) / 'original').is_dir():
        print('SKIP: needs a PC build, the ROM and the XBLA files (GEVR_PC_BUILD, GEVR_GE_ROM, GEVR_BEAN_FILES)')
        return 0
    failures, folders = [], []
    for name, bean in (('XBLA', files), ('N64', None)):
        got, log, folder = play(build, rom, bean)
        folders.append(folder)
        if bean and 'ge007-bean/files/new/' not in log.replace('\\', '/'):
            failures.append(f'{name}: the XBLA look never came on')
        for page, label in PAGES.items():
            if page not in got:
                failures.append(f'{name} {label}: no shots ({folder})')
                continue
            top, green, hub = got[page]
            print(f'{name} {label}: marker {top:.0f}, face green {green:.0f}, middle {hub:+.0f}')
            if bean:
                if top < 40:
                    failures.append(f'{name} {label}: the dial is dark (marker {top:.0f}; the release lights it, ~59)')
                if not 12 <= green <= 32:
                    failures.append(f'{name} {label}: the face green {green:.0f} is not the release\'s (12-32)')
                if hub > 5:
                    failures.append(f'{name} {label}: the hands show through the face (middle {hub:+.0f})')
            else:
                if top > 25:
                    failures.append(f'{name} {label}: GoldenEye\'s dial is lit (marker {top:.0f}; it stays dark, ~13)')
                if green < 34:
                    failures.append(f'{name} {label}: GoldenEye\'s face green {green:.0f} dropped (~40)')
                if hub < 3:
                    failures.append(f'{name} {label}: GoldenEye\'s hands are gone (middle {hub:+.0f})')
    if failures:
        print('FAIL: ' + '; '.join(failures))
        return 1
    for f in folders:
        shutil.rmtree(f, ignore_errors=True)
    print('PASS: the XBLA watch has the release\'s lit dial, dark green face and no hands; GoldenEye\'s keeps its own')
    return 0


if __name__ == '__main__':
    sys.exit(main())
