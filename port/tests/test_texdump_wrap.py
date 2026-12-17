"""The texture dump (files/gevr_packdump, tools/texai) gives each texture the wrap it is drawn with
(owner report 2026-12-17: thin lines down the HD + AI pack's Copy and Erase icons).

The icons wrap in s on the cartridge (assets/oddtextures.c), but front.c draws them as texture
rectangles that stay inside one copy, so the wrap is never seen (port/fast3d/gfx_pc.cpp
gevr_rect_one_copy). The dump gave the cartridge's flags, so tools/texai upscaled the icons
wrapped round: each icon's far edge blended into its sides, baked into the pack's pictures.

A hidden, muted PC copy with the dump on goes title -> file select -> mode select, and its
index.tsv is checked:

  a. Copy (5A516EDA) and Erase (63999CD0) are given clamped in s and t (bit 1 of cms and cmt);
  b. the folders' cover (C1CD7453), drawn as triangles across copies, keeps its wrap.

Needs a PC build (GEVR_PC_BUILD, tools/build_pc.py's default, or build/pc-*) and the retail ROM
(GEVR_GE_ROM); gevr_run_tests.py gives them.
"""
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_boot_straight import prepare  # noqa: E402
from test_split_playtest import find_build, find_rom  # noqa: E402

SCRIPT = ['6000 pad start 100', '8000 pad start 100', '10000 pad start 100', '12000 pad start 100',
          '15500 pad start 100', '19000 quit']
CLAMPED = {'Copy': 'GOLDENEYE#5A516EDA#0#3_all.png', 'Erase': 'GOLDENEYE#63999CD0#0#3_all.png'}
WRAPPED = {'cover': 'GOLDENEYE#C1CD7453#0#2_all.png'}


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('SKIP: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 0
    folder = Path(tempfile.mkdtemp(prefix='gevr-texdump-wrap-'))
    fails = 0
    try:
        cmd, env, flags = prepare(build, rom, folder, '\n'.join(SCRIPT) + '\n',
                                  {'goldeneye-vr.ini': '[VR]\nFrameRate=60\nXblaVisualsMode=0\n'})
        (folder / 'goldeneye.ini').write_text('[Video]\nDefaultWidth=1280\nDefaultHeight=720\nDefaultFullscreen=0\n')
        (folder / 'gevr_packdump').write_text('')
        env['SDL_AUDIODRIVER'] = 'dummy'
        with open(folder / 'out.txt', 'wb') as out:
            try:
                subprocess.run(cmd, cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags,
                               timeout=120)
            except subprocess.TimeoutExpired:
                pass
        index = folder / 'texture-dump' / 'index.tsv'
        rows = {}
        if index.is_file():
            for line in index.read_text(encoding='utf-8').splitlines():
                p = line.split('\t')
                if len(p) >= 10:
                    rows.setdefault(p[0], p)
        print(f'{len(rows)} textures dumped')

        def check(name, ok, detail):
            nonlocal fails
            print(f"{'ok  ' if ok else 'FAIL'} {name}: {detail}")
            fails += 0 if ok else 1

        for what, name in CLAMPED.items():
            r = rows.get(name)
            check(f'a. {what}', bool(r) and int(r[5]) & 2 and int(r[6]) & 2,
                  f'cms {r[5]} cmt {r[6]} (clamped: drawn inside one copy)' if r else f'{name} not dumped')
        for what, name in WRAPPED.items():
            r = rows.get(name)
            check(f'b. {what}', bool(r) and not int(r[5]) & 2 and r[7] != '0',
                  f'cms {r[5]} mask {r[7]} (wraps: drawn across copies)' if r else f'{name} not dumped')
    finally:
        if fails:
            print(f'run folder kept: {folder}')
        else:
            shutil.rmtree(folder, ignore_errors=True)
    print('PASS' if not fails else 'FAIL')
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
