#!/usr/bin/env python3
"""
Find the functions the browser build calls with the wrong signature, and give
each the prototype of its definition (src/gevr_implicit_protos.h).

Why WebAssembly cares
---------------------
The decomp calls many functions without a prototype in scope, so C gives them
"int f()". On the N64, AArch64 and x86-64 a call through such a guess still
reaches the function and, when nothing reads the result, works: that is why
gevr_implicit_decls.py only lists the guesses that break there (pointer,
narrow and float returns). WebAssembly checks every call's exact signature:
a void function called as one returning int, or with an int where it takes a
pointer, is not linked to its definition at all. wasm-ld warns ("function
signature mismatch") and the call becomes a trap. The browser build died on
its first frame at boss.c's image_entries_load() for exactly this.

The warnings name both sides:

    wasm-ld: warning: function signature mismatch: image_entries_load
    >>> defined as () -> i32 in CMakeFiles/gevr.dir/src/boss.c.o
    >>> defined as () -> void in CMakeFiles/gevr.dir/src/game/initimages.c.o

This finds each function's definition, copies its signature into
gevr_implicit_protos.h (which bondtypes.h includes, so every game file sees it)
and lists the ones it could not place, to fix by hand.

Usage
-----
    python tools/gevr_wasm_signatures.py <web-link-log> [--write]

where the log is a web build's output (tools/build_web.ps1 ... *> log). With
--write it updates src/gevr_implicit_protos.h; without, it only reports.
"""

import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import gevr_implicit_decls as gid  # noqa: E402

HEADER = os.path.join(gid.REPO, "src", "gevr_implicit_protos.h")
# C library names the game defines for itself (port/src/libultra.c): their declarations
# live in include/bstring.h and port/pc/pc_compat.h, by platform, not here
LIBC = {"bcopy", "bzero", "bcmp", "memcpy", "memset", "memmove", "strlen", "strcpy", "strcmp"}
# typedefs from headers bondtypes.h does not include: the header names their struct tags
# (the same types), declared ahead by emit_header
STRUCT_TAGS = {"textoverride": "struct textoverride", "save_data": "struct save_data"}
MISMATCH_RE = re.compile(r"function signature mismatch: (\w+)")
SIDE_RE = re.compile(r">>> defined as (.*?) in (?:CMakeFiles/[^/]+\.dir/)?(\S+?)\.o\b")


def mismatches(log):
    out, current = {}, None
    with open(log, encoding="utf-8", errors="replace") as f:
        for line in f:
            m = MISMATCH_RE.search(line)
            if m:
                current = m.group(1)
                out.setdefault(current, [])
                continue
            s = SIDE_RE.search(line)
            if s and current:
                out[current].append((s.group(1), s.group(2).replace("\\", "/")))
            elif not line.startswith(">>>"):
                current = None
    return out


def find_definition(name, sources):
    def_re = re.compile(gid.DEF_RE_TMPL % re.escape(name), re.M)
    for path, text in sources.items():
        for m in def_re.finditer(text):
            j, depth = m.end() - 1, 0
            while j < len(text):
                if text[j] == "(":
                    depth += 1
                elif text[j] == ")":
                    depth -= 1
                    if depth == 0:
                        break
                j += 1
            # what follows the parameters, comments aside ("//#MATCH" marks matched functions)
            rest = re.sub(r"^(\s+|//[^\n]*|/\*.*?\*/)*", "", text[j + 1:j + 400], flags=re.S)
            if rest[:1] != "{":
                continue
            if m.group(1).split()[0] == "static":
                continue
            return path
    return None


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    if not args:
        print(__doc__)
        return 2
    found = mismatches(args[0])
    sources = {}
    sources.update(gid.load_sources("src/**/*.c"))
    sources.update(gid.load_sources("port/src/**/*.c"))

    placed, unplaced = [], []
    for name in sorted(found):
        if name in LIBC:
            continue
        deffile = find_definition(name, sources)
        if not deffile:
            unplaced.append(name)
            continue
        callers = sorted({src for _, src in found[name] if not src.endswith(deffile)})
        placed.append((name, deffile, callers))

    print("%d functions called with the wrong signature; %d placed, %d to fix by hand" % (len(found), len(placed), len(unplaced)))
    for name in unplaced:
        print("  by hand: %s  (%s)" % (name, "; ".join("%s in %s" % s for s in found[name])))

    if "--write" in sys.argv:
        entries = []
        for name, deffile, callers in placed:
            entries.append((name, "", deffile, [], callers or ["(declared differently)"]))
        sig = gid.signature

        def tagged(name, deffile, srcs):
            text = sig(name, deffile, srcs)
            for typedef, tag in STRUCT_TAGS.items():
                text = re.sub(r"(?<!struct )\b%s\b" % typedef, tag, text)
            return text
        gid.signature = tagged
        try:
            gid.emit_header(HEADER, entries, sources)
        finally:
            gid.signature = sig
    return 1 if unplaced else 0


if __name__ == "__main__":
    sys.exit(main())
