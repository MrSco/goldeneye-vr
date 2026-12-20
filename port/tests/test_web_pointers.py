"""The browser build's pointers cross into JavaScript and back the wasm64 way.

The web build is wasm64 (MEMORY64): a C pointer handed to an EM_JS or EM_ASM body
arrives in JavaScript as a BigInt. Emscripten's UTF8ToString then fails inside
findStringEnd ("Cannot mix BigInt and other types"), so a bridge that passes its
pointer straight through throws on first use. Joining a PC-hosted game from the
browser died that way in gevr_js_lobby_command (release 0.5.34 batch, 2026-12-01).

The other way the same: a C export taking a pointer must get a BigInt. Emscripten
wraps only its own exports (_malloc takes and returns Numbers); the game's
EMSCRIPTEN_KEEPALIVE functions are raw, and ccall turns a Number into a BigInt
only for an argument typed 'pointer'. gevrWebNetPush got its buffer as a 'number'
("Cannot convert 549002312 to a BigInt" in rtc-transport.js, the next step of the
same join, twice).

Checked here, from the sources under port/web:
  - every UTF8ToString, HEAPU8 and HEAP* read of a value in an EM_JS / EM_ASM body
    converts it with Number() first;
  - every call from the page (port/web/shell/*.js) to an exported C function with a
    non-string pointer parameter goes through ccall with that argument typed
    'pointer' (a direct Module._name(...) call is refused).
"""
import re
import sys
from pathlib import Path
from gevr_sources import repo_files

ROOT = Path(__file__).resolve().parents[2]
BAD = [
    re.compile(r"UTF8ToString\(\s*(?!Number\()"),
    re.compile(r"HEAP(?:U?8|U?16|U?32|F32|F64)\s*\.\s*(?:subarray|slice)\(\s*(?!Number\(|off\b|idx\b)"),
]
EXPORT = re.compile(r"EMSCRIPTEN_KEEPALIVE\s+[\w\s\*]*?\b(gevr\w+)\s*\(([^)]*)\)")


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


def line_of(text, pos):
    return text.count("\n", 0, pos) + 1


def main():
    problems = []
    files = [p for p in repo_files("port/web/**/*") if p.suffix in (".c", ".cpp", ".h")]
    count = 0
    exports = {}
    for path in files:
        text = path.read_text(encoding="utf-8", errors="replace")
        for line, body in bodies(text):
            count += 1
            for pat in BAD:
                for hit in pat.finditer(body):
                    at = line + body.count("\n", 0, hit.start())
                    problems.append(f"{path.relative_to(ROOT)}:{at}: a pointer reaches JavaScript as a BigInt: wrap it in Number()")
        for m in EXPORT.finditer(text):
            params = [p.strip() for p in m.group(2).split(",") if p.strip() and p.strip() != "void"]
            ptrs = [i for i, p in enumerate(params) if "*" in p and not re.search(r"\bchar\s*\*", p)]
            if ptrs:
                exports[m.group(1)] = ptrs

    calls = 0
    for js in sorted((ROOT / "port" / "web" / "shell").glob("*.js")):
        text = js.read_text(encoding="utf-8", errors="replace")
        for name, ptrs in exports.items():
            for m in re.finditer(r"ccall\(\s*'%s'\s*,\s*[^,]+,\s*\[([^\]]*)\]" % name, text):
                types = [t.strip().strip("'\"") for t in m.group(1).split(",")]
                calls += 1
                for i in ptrs:
                    if i >= len(types) or types[i] != "pointer":
                        problems.append(f"{js.relative_to(ROOT)}:{line_of(text, m.start())}: {name} argument {i + 1} is a pointer: type it 'pointer' in ccall")
            for m in re.finditer(r"\._%s\(" % name, text):
                problems.append(f"{js.relative_to(ROOT)}:{line_of(text, m.start())}: {name} takes a pointer: call it through ccall with a 'pointer' type, not directly")

    if count == 0:
        problems.append("no EM_JS / EM_ASM bodies found under port/web: the scan is broken")
    if not exports or calls == 0:
        problems.append("no exported pointer functions, or no calls to them, found: the scan is broken")
    if problems:
        print("\n".join(problems))
        return 1
    print(f"PASS: {count} JavaScript bridges under port/web take pointers as Numbers, and the page's "
          f"{calls} calls into C type their pointers 'pointer' (wasm64)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
