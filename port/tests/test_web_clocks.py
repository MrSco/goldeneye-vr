"""The browser build asks only for clocks Emscripten has.

Emscripten defines CLOCK_MONOTONIC_RAW (and other Linux clock ids) but implements only
CLOCK_REALTIME and CLOCK_MONOTONIC: clock_gettime on another id fails and leaves the
timespec as it was, stack garbage. ENet read CLOCK_MONOTONIC_RAW whenever it was
defined, so in the browser its time jumped about, round trips read as tens of seconds
and peers timed out at random (a play.goldeneyevr.com spectator dropped seconds into a
match, 2026-12-01).

Checked here, from the sources the web build compiles (port/, src/, not port/external
except the headers the game includes): every clock_gettime on another clock id is
behind a check that excludes __EMSCRIPTEN__.
"""
import re
import sys
from pathlib import Path
from gevr_sources import repo_files

ROOT = Path(__file__).resolve().parents[2]
ALLOWED = {"CLOCK_MONOTONIC", "CLOCK_REALTIME"}
CALL = re.compile(r"clock_gettime\(\s*([A-Z_]+)")


def main():
    files = [p for d in ("port", "src") for p in repo_files(d + "/**/*")
             if p.suffix in (".c", ".cpp", ".h") and "port/external/" not in p.as_posix().replace(str(ROOT.as_posix()) + "/", "")
             and "port/tests" not in p.as_posix()]
    files = sorted(set(files) | {ROOT / "port/include/external/enet.h"})
    problems, seen = [], 0
    for path in files:
        text = path.read_text(encoding="utf-8", errors="replace")
        lines = text.splitlines()
        for i, line in enumerate(lines):
            m = CALL.search(line)
            if not m or m.group(1) in ALLOWED:
                continue
            seen += 1
            # the nearest enclosing #if above it must keep it out of Emscripten
            guarded = False
            for k in range(i - 1, max(-1, i - 12), -1):
                if re.match(r"\s*#\s*if", lines[k]):
                    guarded = "__EMSCRIPTEN__" in lines[k] and ("!defined(__EMSCRIPTEN__)" in lines[k] or "ifndef __EMSCRIPTEN__" in lines[k])
                    break
            if not guarded:
                problems.append(f"{path.relative_to(ROOT)}:{i + 1}: clock_gettime({m.group(1)}) has no clock in Emscripten: guard it with !defined(__EMSCRIPTEN__)")
    if problems:
        print("\n".join(problems))
        return 1
    print(f"PASS: {seen} clock_gettime call(s) on other clocks, each kept out of the browser build")
    return 0


if __name__ == "__main__":
    sys.exit(main())
