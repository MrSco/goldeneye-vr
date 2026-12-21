"""A level picture the release fades by its vertices samples clamped where DAB clamps it (#441).

Dam's server room lamp throws a cone of light: 8 triangles of a 32x32 picture whose
alpha runs from 6 at one edge to 234 at the other, on vertices of alpha 0x82, with v 0
at the lamp and 1.32 at the floor. The loader ported only the first clause of DAB's
gebeanstage.c clampCutouts() (v within one repeat), so the cone's foot wrapped round to
the picture's opaque lamp end: a solid white skirt round a flat grey slab, on every
platform (the reporter's phone, PC, Quest). DAB's second clause clamps a picture of
fading triangles whose v starts at a repeat and runs past it by less than half, the
picture itself a fade (its first and last rows' alpha 0x80 or more apart).

  a. the loader's own cases (gevr_bean_fade_clamp_test.c, no game data): the cone and
     its variants clamped, the pictures DAB leaves wrapped left wrapped;
  b. the class, on the release's files: every level (new/background/*/default.bin)
     loaded, and every fading picture DAB's rule clamps is clamped, Dam's cone among them.

Needs the extracted XBLA files (GEVR_BEAN_FILES, or the main checkout's build/xbla-files).
Optional argument: another gevr_bean_load.c to build against (the failure before a fix).
"""
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_oddjob_hats_play import bean_files  # noqa: E402


def main():
    loader = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else ROOT / 'port/src/gevr_bean_load.c'
    xbla = bean_files()
    with tempfile.TemporaryDirectory(prefix='gevr-fade-clamp-') as directory:
        source = Path(directory) / 'fade_clamp.c'
        source.write_text((ROOT / 'port/tests/gevr_bean_fade_clamp_test.c').read_text()
                          .replace('#include "../src/gevr_bean_load.c"', '#include "%s"' % loader.as_posix())
                          .replace('#include "../src/gevr_bean_tex.c"',
                                   '#include "%s"' % (ROOT / 'port/src/gevr_bean_tex.c').as_posix()))
        exe = Path(directory) / 'fade_clamp.exe'
        subprocess.run([shutil.which('gcc') or 'cc', '-std=c11', '-O2', '-include', 'stdarg.h',
                        '-I' + str(ROOT / 'port/include'), '-I' + str(ROOT / 'port/src'), str(source),
                        str(ROOT / 'port/src/gevr_bean_logic.c'), str(ROOT / 'port/src/gevr_fsreplace.c'),
                        '-lm', '-o', str(exe)], check=True)
        own = subprocess.run([str(exe)], capture_output=True, text=True)
        print(own.stdout, end='')
        failed = own.returncode != 0
        print(('FAIL' if failed else 'PASS') + ' a. the loader\'s own cases')
        if not xbla:
            print("FAIL b. needs the XBLA files (GEVR_BEAN_FILES, or the main checkout's build/xbla-files)")
            return 1
        levels = sorted(Path(xbla, 'new', 'background').glob('*/default.bin'))
        run = subprocess.run([str(exe), *map(str, levels)], capture_output=True, text=True)
        out = run.stdout
        for line in out.splitlines():
            if line.startswith('FAIL') or 'dam' in line.lower() and 'fading' in line:
                print(line)
        dam = [line for line in out.splitlines() if '/dam/default.bin:' in line.replace('\\', '/')
               and 'fading pictures' in line]
        ok = run.returncode == 0 and len(levels) >= 20 and dam and not dam[0].endswith(': 0 fading pictures past their repeat')
        print(('PASS' if ok else 'FAIL') + f' b. {len(levels)} levels: every fading picture DAB clamps is clamped')
        if failed or not ok:
            return 1
    print('PASS')
    return 0


if __name__ == '__main__':
    sys.exit(main())
