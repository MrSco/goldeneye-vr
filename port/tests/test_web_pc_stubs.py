"""The browser build has a stand-in for every PC test-input function the shared code calls.

The web build swaps all of port/pc for port/web (CMakeLists.txt, GEVR_WEB), so a
port/pc function named in shared code links only if port/web defines it too.
pcTestInputOwnPresses (input.c, #393 split screen) and pcTestInputTakeBurst
(flat_render.cpp, the high refresh capture) had none: the 0.5.34 batch's web build
stopped at the link (wasm-ld: undefined symbol), and no test builds the web game.

Checked here: each pcTestInput* name called anywhere outside port/pc and port/web
is declared in port/pc/pc_testinput.h and defined in port/web.
"""
import re
from pathlib import Path
from gevr_sources import repo_files

ROOT = Path(__file__).resolve().parents[2]
SHARED = ("port/src", "port/flat", "port/fast3d", "port/vr", "src")
CALL = re.compile(r"\b(pcTestInput\w+)\s*\(")
DEFINED = re.compile(r"^[\w \t\*]*?\b(pcTestInput\w+)\s*\([^;{]*\)\s*\{", re.M)

called = {}
for folder in SHARED:
    for path in repo_files(folder + "/**/*"):
        if path.suffix in (".c", ".cpp", ".h"):
            for name in CALL.findall(path.read_text(errors="replace")):
                called.setdefault(name, path.relative_to(ROOT).as_posix())
assert called, "no pcTestInput calls found: has the module been renamed?"

header = (ROOT / "port/pc/pc_testinput.h").read_text()
web = "\n".join(p.read_text(errors="replace") for p in (ROOT / "port/web").glob("*.c*"))
web_defs = set(DEFINED.findall(web))

problems = []
for name, where in sorted(called.items()):
    if not re.search(r"\b" + name + r"\s*\(", header):
        problems.append(f"{name} (called in {where}) is not declared in port/pc/pc_testinput.h")
    if name not in web_defs:
        problems.append(f"{name} (called in {where}) has no stand-in in port/web: the web build cannot link")
assert not problems, "\n".join(problems)
print(f"PASS: {len(called)} test-input functions called by shared code, each declared and stubbed for the web build")
