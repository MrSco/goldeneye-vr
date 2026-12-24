"""No bool parameters across net_core.c's edge (#393).

net_core.c includes net/netenet.h, which undoes <stdbool.h>'s bool, so the
game's bondtypes.h typedef makes bool an s32 there. The launcher (C++) and the
port's C files that include <stdbool.h> pass a 1-byte bool, and on Windows x64
the caller sets only the argument register's low byte. In the 0.5.34 batch the
launcher's netSetJoinAsSpectator(false) stored the register's other bytes:
every PC client joined a co-op match as a spectator, its shots, presses and
lasered bolts ignored by the host (issue #393's Train floor). Flags passed in
are int. This fails when a function net_core.c defines for other files, or a
prototype in its headers, takes a bool again.

The game's own functions with bool parameters are called from port C files
through s32 externs (net_coop.c); a call from C++ to one fails here too.
"""
import re
import unittest
from pathlib import Path
from gevr_sources import repo_files

ROOT = Path(__file__).resolve().parents[2]
CORE = ROOT / "port/src/net/net_core.c"
HEADERS = [ROOT / "port/src/net/net_core.h", ROOT / "port/src/net/net_game.h"]
BOOL_PARAM = re.compile(r"\(([^;{)]*\bbool\s+\w+[^;{)]*)\)")


def strip_comments(text):
    return re.sub(r"//[^\n]*|/\*.*?\*/", " ", text, flags=re.S)


class NetBoolAbi(unittest.TestCase):
    def test_net_core_c_takes_no_bool_from_other_files(self):
        src = strip_comments(CORE.read_text(encoding="utf-8"))
        bad = []
        for m in re.finditer(r"^(?!static\b)[A-Za-z_][\w \*]*?\b(\w+)\s*(\([^;{)]*\))\s*\{", src, re.M):
            if BOOL_PARAM.search(m.group(2)):
                bad.append(m.group(1))
        self.assertEqual(bad, [], "net_core.c functions other files call take a bool parameter: use int")

    def test_net_headers_declare_no_bool_parameter(self):
        bad = []
        for h in HEADERS:
            for m in re.finditer(r"\b(\w+)\s*(\([^;{)]*\))\s*;", strip_comments(h.read_text(encoding="utf-8"))):
                if BOOL_PARAM.search(m.group(2)):
                    bad.append(f"{h.name}: {m.group(1)}")
        self.assertEqual(bad, [], "prototypes with a bool parameter: net_core.c reads it as 4 bytes")

    def test_cpp_calls_no_game_function_taking_bool(self):
        decl = set()
        for f in repo_files("src/**/*.c"):
            text = strip_comments(f.read_text(encoding="utf-8", errors="replace"))
            for m in re.finditer(r"^(?!static\b)[A-Za-z_][\w \*]*?\b(\w+)\s*(\([^;{)]*\))\s*\{", text, re.M):
                if BOOL_PARAM.search(m.group(2)):
                    decl.add(m.group(1))
        bad = []
        for f in repo_files("port/**/*.cpp"):
            if "tests" in f.parts:
                continue
            text = strip_comments(f.read_text(encoding="utf-8", errors="replace"))
            for name in decl:
                if re.search(r"(?<![\w.>])" + name + r"\s*\(", text):
                    bad.append(f"{f.relative_to(ROOT)}: {name}")
        self.assertEqual(bad, [], "C++ calls a game function whose bool parameter is s32: declare an s32 extern")


if __name__ == "__main__":
    unittest.main()
