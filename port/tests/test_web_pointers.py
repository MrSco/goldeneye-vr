"""The browser build's JavaScript bridges take pointers as Numbers.

The web build is wasm64 (MEMORY64): a C pointer handed to an EM_JS or EM_ASM body
arrives in JavaScript as a BigInt. Emscripten's UTF8ToString then fails inside
findStringEnd ("Cannot mix BigInt and other types"), so a bridge that passes its
pointer straight through throws on first use. Joining a PC-hosted game from the
browser died that way in gevr_js_lobby_command (release 0.5.34 batch, 2026-12-01).

Checked here, from the sources under port/web: every UTF8ToString, HEAPU8 and
HEAP* read of a value in an EM_JS / EM_ASM body converts it with Number() first.
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
BAD = [
    re.compile(r"UTF8ToString\(\s*(?!Number\()"),
    re.compile(r"HEAP(?:U?8|U?16|U?32|F32|F64)\s*\.\s*(?:subarray|slice)\(\s*(?!Number\(|off\b|idx\b)"),
]

def bodies(text):
    """the JavaScript of each EM_JS(...) and EM_ASM(...) in a C/C++ file"""
    for m in re.finditer(r"\bEM_(?:JS|ASM\w*)\s*\(", text):
        depth, i = 0, m.end() - 1
        while i < len(text):
            c = text[i]
            if c == "(":
                depth += 1
            elif c == ")":
                depth -= 1
                if depth == 0:
                    break
            i += 1
        yield text.count("\n", 0, m.start()) + 1, text[m.start():i + 1]

def main():
    problems = []
    files = [p for p in (ROOT / "port" / "web").rglob("*") if p.suffix in (".c", ".cpp", ".h")]
    count = 0
    for path in files:
        text = path.read_text(encoding="utf-8", errors="replace")
        for line, body in bodies(text):
            count += 1
            for pat in BAD:
                for hit in pat.finditer(body):
                    at = line + body.count("\n", 0, hit.start())
                    problems.append(f"{path.relative_to(ROOT)}:{at}: a pointer reaches JavaScript as a BigInt: wrap it in Number()")
    if count == 0:
        problems.append("no EM_JS / EM_ASM bodies found under port/web: the scan is broken")
    if problems:
        print("\n".join(problems))
        return 1
    print(f"PASS: {count} JavaScript bridges under port/web convert their pointers with Number() (wasm64)")
    return 0

if __name__ == "__main__":
    sys.exit(main())
