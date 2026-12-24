"""No condition variable the game's threads wait on is destroyed at exit.

A namespace-scope `static std::condition_variable` is destroyed when the game exits
(the static destructors run from exit()). glibc's pthread_cond_destroy blocks while a
thread still waits on it, and the port's worker threads are detached: on Linux the game
hung on quit with HD pack textures still queued (gevr_texpack.cpp's loader, found by
test_gadget_watch_play in the 2026-12-19 Linux suite). Such a variable is made once on
the heap and never destroyed (`static std::condition_variable &cv = *new ...`).

Apple's and Android's libc don't block there, but the code is shared: the rule holds
for every C++ file the PC, Quest and web builds compile. visionOS-only files (.mm) and
third-party code are left out.
"""
import re
import sys
from pathlib import Path
from gevr_sources import repo_files

ROOT = Path(__file__).resolve().parents[2]
DESTROYED = re.compile(r'^\s*static\s+std::condition_variable(?:_any)?\s+\w+\s*(?:;|\{|=)', re.M)
SKIP_DIRS = ('port/tests/', 'port/external/', 'port/visionos/')


def main():
    bad = []
    files = 0
    for path in repo_files('port/**/*'):
        rel = path.relative_to(ROOT).as_posix()
        if path.suffix not in ('.cpp', '.cc', '.h', '.hpp') or rel.startswith(SKIP_DIRS):
            continue
        files += 1
        text = path.read_text(encoding='utf-8', errors='replace')
        for m in DESTROYED.finditer(text):
            line = text.count('\n', 0, m.start()) + 1
            bad.append(f'{rel}:{line}: {m.group(0).strip()}')
    for b in bad:
        print('FAIL a static condition variable is destroyed at exit (make it *new, never deleted): ' + b)
    print(f'{files} files: ' + ('FAIL' if bad else 'ok, no condition variable is destroyed at exit'))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
