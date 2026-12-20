"""Every watch-companion call the shared code makes has a web and server stand-in.

port/src/gevr_companion.c is two files in one: the real relay, and under
GEVR_WEB || GEVR_HEADLESS one-line stand-ins, since the browser game and the
dedicated server have no watch. The game code (src/, port/src/) is linked into
both, so a function it calls that only the real half defines links everywhere
but there. No test links those two builds: v0.6.0's release gate found
gevrCompanionFontMetrics (the watch's fonts, called from gevr_companion_game.c)
missing at the server's link.

Checked: for each function gevr_companion.c's real half defines and the shared
code calls, the stand-in half defines it too.
"""
from pathlib import Path
from gevr_sources import repo_files
import re
import sys

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "port/src/gevr_companion.c"
STUB_OPEN = "#if defined(GEVR_WEB) || defined(GEVR_HEADLESS)"
DEFINITION = re.compile(r"^[A-Za-z_][\w \*]*?\b(gevrCompanion\w+)\s*\([^;{]*\)\s*\{", re.M)
CALL = re.compile(r"\b(gevrCompanion\w+)\s*\(")


def halves(text):
    start = text.index(STUB_OPEN)
    els = text.index("\n#else", start)
    return text[start:els], text[els:]


def shared_calls():
    calls = {}
    for folder in ("src", "port/src"):
        for path in repo_files(folder + "/**/*.c"):
            if path == SOURCE:
                continue
            for name in CALL.findall(path.read_text(encoding="utf-8", errors="replace")):
                calls.setdefault(name, path.relative_to(ROOT).as_posix())
    return calls


def missing(text, calls):
    stub, real = halves(text)
    stubbed = set(DEFINITION.findall(stub))
    return sorted((name, calls[name]) for name in set(DEFINITION.findall(real))
                  if name in calls and name not in stubbed)


def main():
    text = SOURCE.read_text(encoding="utf-8")
    calls = shared_calls()
    assert "gevrCompanionFontMetrics" in calls, "the game no longer calls the font metrics: update this test"
    gaps = missing(text, calls)
    assert not gaps, "no web/server stand-in for " + ", ".join(f"{n} (called in {f})" for n, f in gaps)

    # the check itself: drop a stand-in and it must be caught
    stub, _ = halves(text)
    line = next(l for l in stub.splitlines() if "gevrCompanionFontMetrics(" in l)
    assert missing(text.replace(line, "", 1), calls) == [("gevrCompanionFontMetrics", calls["gevrCompanionFontMetrics"])]
    print("PASS: every companion call from the shared code has a web/server stand-in")


if __name__ == "__main__":
    try:
        main()
    except AssertionError as e:
        print("FAIL:", e)
        sys.exit(1)
