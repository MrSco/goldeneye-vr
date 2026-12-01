"""The browser build's pointers cross into JavaScript and back the wasm64 way.

The web build is wasm64 (MEMORY64): a C pointer handed to an EM_JS or EM_ASM body
arrives in JavaScript as a BigInt. Emscripten's UTF8ToString then fails inside
findStringEnd ("Cannot mix BigInt and other types"), so a bridge that passes its
pointer straight through throws on first use. Joining a PC-hosted game from the
browser died that way in gevr_js_lobby_command (release 0.5.34 batch, 2026-12-01).

The other way the same: a C export taking a pointer must get a BigInt. The page
turned _malloc's BigInt into a Number for HEAPU8 and passed that to gevrWebNetPush
("Cannot convert 549002312 to a BigInt" in rtc-transport.js, the next step of the
same join).

Checked here, from the sources under port/web:
  - every UTF8ToString, HEAPU8 and HEAP* read of a value in an EM_JS / EM_ASM body
    converts it with Number() first;
  - every call from the page (port/web/shell/*.js) to an exported C function hands
    each non-string pointer parameter the value _malloc returned, not a Number.
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
BAD = [
    re.compile(r"UTF8ToString\(\s*(?!Number\()"),
    re.compile(r"HEAP(?:U?8|U?16|U?32|F32|F64)\s*\.\s*(?:subarray|slice)\(\s*(?!Number\(|off\b|idx\b)"),
]
EXPORT = re.compile(r"EMSCRIPTEN_KEEPALIVE\s+[\w\s\*]*?\b(gevr\w+)\s*\(([^)]*)\)")
MALLOCED = re.compile(r"(?:const|let|var)\s+(\w+)\s*=\s*[^;\n]*_malloc\(")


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
        malloced = set(MALLOCED.findall(text))
        for name, ptrs in exports.items():
            call = re.compile(r"ccall\(\s*'%s'[^\[]*\[[^\]]*\]\s*,\s*\[([^\]]*)\]|\._%s\(([^)]*)\)" % (name, name))
            for m in call.finditer(text):
                args = [a.strip() for a in (m.group(1) if m.group(1) is not None else m.group(2)).split(",")]
                calls += 1
                for i in ptrs:
                    if i >= len(args) or args[i] not in malloced:
                        at = text.count("\n", 0, m.start()) + 1
                        problems.append(f"{js.relative_to(ROOT)}:{at}: {name} argument {i + 1} is a pointer: pass the BigInt _malloc returned")

    if count == 0:
        problems.append("no EM_JS / EM_ASM bodies found under port/web: the scan is broken")
    if not exports or calls == 0:
        problems.append("no exported pointer functions, or no calls to them, found: the scan is broken")
    if problems:
        print("\n".join(problems))
        return 1
    print(f"PASS: {count} JavaScript bridges under port/web take pointers as Numbers, and the page's "
          f"{calls} calls into C pass BigInt pointers (wasm64)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
