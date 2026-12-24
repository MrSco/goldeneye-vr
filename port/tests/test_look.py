"""A player's look (src/game/gevr_look.c): the FACE page's outfit and head lists,
built from the character table, and the body, head, height and voice a look
gives, on this screen's seats and on an online slot.

look_native.c runs gevr_look.c against a small table: a body twice, a body
with its own head (Natalya's), a hack's head file. The real lists are checked
by the play test against the game's own table.
"""
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path
from gevr_sources import repo_files

ROOT = Path(__file__).resolve().parents[2]


def main():
    compiler = shutil.which('gcc') or 'gcc'
    headers = subprocess.check_output([compiler, '-print-file-name=include'], text=True).strip()
    with tempfile.TemporaryDirectory(prefix='gevr-look-') as tmp:
        exe = Path(tmp) / 'look'
        args = [compiler, '-std=c11', '-O1', '-g', '-include', 'stddef.h', '-include', headers + '/stdarg.h',
                '-fms-extensions', '-Wno-builtin-declaration-mismatch']
        args += ['-D' + v for v in ('GEVR=1', 'PLATFORM_64BIT=1', '_LANGUAGE_C=1', 'VERSION=2', 'VERSION_US=1', 'LANG_US=1')]
        args += ['-I' + str(ROOT / p) for p in ('.', 'port/include', 'include', 'src', 'src/game', 'port/src', 'port/src/net')]
        result = subprocess.run(args + [str(ROOT / 'port/tests/look_native.c'), '-o', str(exe)],
                                capture_output=True, text=True)
        if result.returncode:
            print('FAIL: build\n' + result.stderr[-4000:])
            return 1
        run = subprocess.run([str(exe)], capture_output=True, text=True)
        print(run.stdout.strip() or run.stderr.strip())
        if run.returncode:
            return run.returncode
    # a seat's head choices and photos follow the body the look resolves to (Custom: the
    # character's own; Jaws's has his head built in): only gevr_look.c's own tests may ask
    # whether an outfit carries a head, every other decision goes through
    # gevrLookBodyTakesHead / gevrLookPhotoShows
    users = [p.relative_to(ROOT).as_posix() for d in ('src/game', 'port/src', 'port/vr', 'port/pc')
             for p in repo_files(d + '/**/*.c*')
             if p.name != 'gevr_look.c' and 'gevrLookOutfitHasHead(' in p.read_text(encoding='utf-8', errors='replace')]
    if users:
        print('FAIL: decided by the outfit alone, not the resolved body (gevrLookBodyTakesHead): ' + ', '.join(users))
        return 1
    print('PASS: every head and photo decision follows the resolved body')
    return 0


if __name__ == '__main__':
    sys.exit(main())
