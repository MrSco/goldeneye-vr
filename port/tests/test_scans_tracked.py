"""Source scans read the repository's files, not whatever the disk holds (gevr_sources.py).

test_rename_class walked android/ with Path.rglob and, after an APK build, failed on
the Android build's own copies of libarchive, libdatachannel and mbedtls in
android/app/.cxx (gitignored). Other scans had grown 'node_modules' and '/build/'
skips for the same reason. They all take their files from gevr_sources.repo_files
now: what git tracks plus new files it does not ignore.

a. no test or tool walks the repository's folders itself: a line that names ROOT
   and calls .rglob( or a '**' .glob( fails (a test's own temporary folders are
   not ROOT, and stay free to walk)
b. repo_files, on a scratch repository: tracked and new files in, ignored files
   (a build folder) out, a tracked file deleted from the disk out, '**/' matching
   no folder as well as several
"""
from pathlib import Path
import re
import subprocess
import sys
import tempfile

from gevr_sources import ROOT, repo_files

WALK = re.compile(r"\.rglob\(|\.glob\(\s*[rbuf]*['\"][^'\"]*\*\*")
fails = 0


def check(name, ok, detail=''):
    global fails
    print(('PASS ' if ok else 'FAIL ') + name + (f': {detail}' if detail else ''))
    fails += 0 if ok else 1


def walks(text):
    """line numbers of a walk over ROOT (a '#' comment's text is not looked at)"""
    hits = []
    for n, line in enumerate(text.splitlines(), 1):
        code = line.split('#', 1)[0]
        if 'ROOT' in code and WALK.search(code):
            hits.append(n)
    return hits


def main():
    sample = ("for p in sorted((ROOT / 'port').rglob('*')):\n"
              "x = list(ROOT.glob('src/**/*.c'))\n"
              "y = list(tmp.rglob('*'))\n"
              "z = sorted((ROOT / 'port/tests').glob('test_*.py'))\n"
              "# (ROOT / 'port').rglob('*') in a comment\n")
    check('the scanner finds walks over ROOT, not over other folders or one folder\'s glob',
          walks(sample) == [1, 2], f'{walks(sample)}')

    found = []
    for path in repo_files('port/tests/**/*.py', 'tools/**/*.py'):
        if path.name in ('gevr_sources.py', Path(__file__).name):
            continue
        for n in walks(path.read_text(encoding='utf-8', errors='replace')):
            found.append(f'{path.relative_to(ROOT).as_posix()}:{n}')
    check('a. every scan of the repository takes gevr_sources.repo_files', not found,
          ', '.join(found) if found else 'none walks the disk')

    with tempfile.TemporaryDirectory(prefix='gevr-scans-') as tmp:
        t = Path(tmp)
        git = ['git', '-C', tmp]
        subprocess.run(git + ['init', '-q'], check=True)
        (t / '.gitignore').write_text('build/\n')
        for rel in ('a.c', 'sub/deep/b.c', 'build/c.c', 'new.c', 'gone.c', 'note.txt'):
            (t / rel).parent.mkdir(parents=True, exist_ok=True)
            (t / rel).write_text('int x;\n')
        subprocess.run(git + ['add', 'a.c', 'sub/deep/b.c', 'gone.c', 'note.txt', '.gitignore'], check=True)
        (t / 'gone.c').unlink()
        got = [p.relative_to(t).as_posix() for p in repo_files('**/*.c', root=t)]
        check('b. tracked and new files in; ignored and deleted ones out', got == ['a.c', 'new.c', 'sub/deep/b.c'],
              f'{got}')
        got = [p.relative_to(t).as_posix() for p in repo_files('sub/**/*.c', '*.txt', root=t)]
        check('b. several globs, \'**/\' across folders, \'*\' within one', got == ['note.txt', 'sub/deep/b.c'],
              f'{got}')

    print('scans tracked: %s' % ('FAIL' if fails else 'ok'))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
