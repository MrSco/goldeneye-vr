"""No fsync in the browser build.

Emscripten's fsync, with threads, syncs the file's whole mount (IndexedDB: /data, the
ROM in it) and waits for the page's thread to finish it. A thread the page waits on
never gets that answer: the launch's sync (port/src/main.c, the page joins it) hung
the browser game at PLAY on its first written file. Every other thread pays a whole
IndexedDB sync per file. The browser's way is webStoreFilesSoon (port/pc/pc_http.h):
the page stores /data soon, asked and not waited for.

Here every fsync/fdatasync in the game's sources must sit in a branch the browser
build doesn't compile: under #if !defined(GEVR_WEB), #ifndef GEVR_WEB, the #else of
a GEVR_WEB test, or a Windows-only branch. Instant; no build.
"""
from pathlib import Path
from gevr_sources import repo_files
import re
import sys

ROOT = Path(__file__).resolve().parents[2]
SOURCES = [p for d in ("port/pc", "port/src", "port/vr", "port/web", "port/include", "src")
           for p in repo_files(d + "/**/*") if p.suffix in (".c", ".cpp", ".h")]
CALL = re.compile(r"\b(fsync|fdatasync)\s*\(")
NOT_WEB = re.compile(r"^#\s*ifndef\s+GEVR_WEB\b|!\s*defined\s*\(?\s*GEVR_WEB\b")
WEB = re.compile(r"^#\s*ifdef\s+GEVR_WEB\b|^#\s*(el)?if\s+defined\s*\(?\s*GEVR_WEB\b\s*\)?\s*$")
WINDOWS = re.compile(r"^#\s*ifdef\s+_WIN32\s*$|^#\s*if\s+defined\s*\(?\s*_WIN32\s*\)?\s*$")


def excluded(frames):
    """the branch being read is one the browser build skips"""
    for cond, in_else in frames:
        if not in_else and (NOT_WEB.search(cond) or WINDOWS.search(cond)):
            return True
        if in_else and WEB.search(cond):
            return True
    return False


def scan(text):
    """(line number, line) of each fsync the browser build compiles"""
    frames = []   # [condition of the branch being read, in its #else]
    bad = []
    for n, line in enumerate(text.splitlines(), 1):
        s = line.strip()
        if re.match(r"#\s*if", s):
            frames.append([s, False])
        elif re.match(r"#\s*elif", s) and frames:
            frames[-1] = [s, False]
        elif re.match(r"#\s*else", s) and frames:
            frames[-1][1] = True
        elif re.match(r"#\s*endif", s) and frames:
            frames.pop()
        elif CALL.search(line.split("//")[0]) and not excluded(frames):
            bad.append((n, s))
    return bad


def self_check():
    """the scanner itself, on the shapes it has to tell apart"""
    assert scan("x;\nfsync(fd);\n"), "a bare fsync"
    assert not scan("#ifndef GEVR_WEB\nfsync(fd);\n#endif\n")
    assert not scan("#if !defined(_WIN32) && !defined(GEVR_WEB)\nfsync(fd);\n#endif\n")
    assert scan("#ifndef _WIN32\nfsync(fd);\n#endif\n"), "only Windows left out"
    assert not scan("#ifdef _WIN32\nFlush();\n#elif !defined(GEVR_WEB)\nfsync(fd);\n#endif\n")
    assert scan("#ifdef _WIN32\nFlush();\n#else\nfsync(fd);\n#endif\n"), "the #else of Windows"
    assert not scan("#ifdef GEVR_WEB\nstore();\n#else\nfsync(fd);\n#endif\n")
    assert scan("#ifdef GEVR_WEB\nfsync(fd);\n#endif\n")
    assert not scan("// fsync(fd) in a comment\n")


def main():
    self_check()
    failed = 0
    for p in sorted(SOURCES):
        for n, s in scan(p.read_text(encoding="utf-8", errors="replace")):
            print(f"FAIL {p.relative_to(ROOT)}:{n}: the browser build compiles {s}")
            failed += 1
    print(f"{'FAIL' if failed else 'PASS'}: {len(SOURCES)} sources, "
          f"{failed or 'no'} fsync the browser build compiles")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
