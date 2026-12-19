"""Lines keep their file's endings across a batch (regression audit, 2026-12-19).

The repository keeps each file's line endings as they are (.gitattributes "* -text"), and
some files mix CRLF and LF. An editor that inserts a CRLF line after an existing one can
drop the existing line's CR: the diff then shows a line changed that was not, and the file
gains a lone LF line in a CRLF run (CMakeLists.txt, vr_settings.cpp's MpFaces save and
load, vr_settings.h's VrMpFaces, found 2026-12-19).

Every file changed since the base release (GEVR_LINE_ENDINGS_BASE, default the newest
v* tag reachable from HEAD), its lines matched to the base's by text (difflib, endings
aside): no line the base had CRLF is LF now between two CRLF lines. Mutation: drop the CR
of vr_settings.h's VrMpFaces line and it fails.
"""
import difflib
import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def git(*args):
    return subprocess.run(['git', *args], cwd=ROOT, capture_output=True, check=True).stdout


def main():
    base = os.environ.get('GEVR_LINE_ENDINGS_BASE')
    if not base:
        base = git('describe', '--tags', '--abbrev=0', '--match', 'v*', 'HEAD').decode().strip()
    files = git('diff', '--name-only', '--diff-filter=M', base, '--').decode().split()
    lost = []
    for name in files:
        path = ROOT / name
        if not path.is_file():
            continue
        new = path.read_bytes()
        if b'\r\n' not in new or b'\0' in new[:8192]:
            continue
        lines = new.split(b'\n')
        old = git('show', f'{base}:{name}').split(b'\n')
        match = difflib.SequenceMatcher(None, [l.rstrip(b'\r') for l in old], [l.rstrip(b'\r') for l in lines],
                                        autojunk=False)
        for a, b, n in match.get_matching_blocks():
            for k in range(n):
                i, l = b + k, lines[b + k]
                if (old[a + k].endswith(b'\r') and not l.endswith(b'\r') and 0 < i < len(lines) - 1
                        and lines[i - 1].endswith(b'\r') and lines[i + 1].endswith(b'\r')):
                    lost.append(f'{name}:{i + 1} {l[:80].decode(errors="replace")}')
    for line in lost:
        print('FAIL lost its CR: ' + line)
    print(f'{len(files)} files changed since {base}; {len(lost)} lines lost their CR')
    return 1 if lost else 0


if __name__ == '__main__':
    sys.exit(main())
