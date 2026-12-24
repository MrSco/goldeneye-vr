"""The repository's own files, for the tests that scan its sources.

Walking the disk (Path.rglob, '**' globs) also finds what a build or a tool left
in the source folders: android/app/.cxx holds the Android build's copies of
libarchive, libdatachannel and mbedtls, port/tests/ragdoll/build a CMake tree,
tools/webtest/node_modules npm's packages. A scan meant for our code then
judges theirs, and passes or fails with whatever was last built here:
test_rename_class failed on the .cxx copies after an APK build, and other
scans carried their own 'node_modules' and '/build/' skips.

git knows which files are the repository's: those it tracks, plus new ones
it does not ignore (a file still being written counts before its commit).
test_scans_tracked.py fails on a scan of the repository's folders that walks
the disk instead of calling repo_files.
"""
from functools import lru_cache
from pathlib import Path
import re
import subprocess

ROOT = Path(__file__).resolve().parents[2]


@lru_cache(maxsize=None)
def _listed(root):
    out = subprocess.run(['git', '-C', root, 'ls-files', '-z', '--cached', '--others', '--exclude-standard'],
                         capture_output=True, check=True).stdout
    return tuple(sorted({p for p in out.decode('utf-8', 'surrogateescape').split('\0') if p}))


@lru_cache(maxsize=None)
def _pattern(glob):
    """a glob from the root ('src/**/*.c': '**/' any folders or none, '*' and '?' within one name)"""
    out = ''
    i = 0
    while i < len(glob):
        if glob.startswith('**/', i):
            out += '(?:.*/)?'
            i += 3
        elif glob.startswith('**', i):
            out += '.*'
            i += 2
        elif glob[i] == '*':
            out += '[^/]*'
            i += 1
        elif glob[i] == '?':
            out += '[^/]'
            i += 1
        else:
            out += re.escape(glob[i])
            i += 1
    return re.compile(out + r'\Z')


def function_source(text, signature):
    """the function of a C or C++ source whose head has signature, from there to its closing brace in
    column 0: its definition, wherever a declaration stands above it. A test that took the first match
    cut out the declaration and whatever followed it once input.c declared two functions early
    (test_drop_weapon_binds, 2026-12-24)"""
    text = text.replace('\r\n', '\n')
    i = text.find(signature)
    while i >= 0:
        head = re.compile('[;{]').search(text, i + len(signature.rstrip('{\n ')))
        if head and head.group() == '{':
            return text[i:text.index('\n}', i) + 2]
        i = text.find(signature, i + 1)
    raise ValueError(f'no definition of {signature!r}')


def repo_files(*globs, root=ROOT):
    """the repository's files matching any of globs (paths from root, as Path.glob takes
    them: 'port/**/*.cpp'), as Paths, sorted, each once; files git lists but the disk no
    longer has are left out"""
    pats = [_pattern(g.strip('/')) for g in globs]
    root = Path(root)
    return [root / rel for rel in _listed(str(root))
            if any(p.match(rel) for p in pats) and (root / rel).is_file()]
