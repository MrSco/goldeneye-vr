"""Every text the room's 5x7 font draws has a glyph for each of its characters.

Owner, 2026-12-21, of a plucked guard's panel: "why is there a question mark after their
health? It's like 100% question mark?" The panel said "HEALTH %d%%" (chr.c gevrMrCopyTick)
and the font (port/vr/gevr_bitmap_font.h) had no '%': mr_font_glyph draws anything it lacks
as '?'. The class: any fixed text sent to the room's tags, panels and board. This test reads
the font's character list from the header, and every printf-style format and literal in the
code that feeds that font: the held figure's panels (chr.c gevrMrCopyTick), the
spectator's tags, board and tips (port/src/gevr_spectator.c) and the board drawn in vr_mr.cpp.
Conversions (%d, %s, %.*s...) are left out, since names and numbers vary; '%%' is a '%'.
"""
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[2]
FONT = (ROOT / "port/vr/gevr_bitmap_font.h").read_text(encoding="utf-8")
CHR = (ROOT / "src/game/chr.c").read_text(encoding="utf-8", errors="replace")
SPEC = (ROOT / "port/src/gevr_spectator.c").read_text(encoding="utf-8", errors="replace")
MR = (ROOT / "port/vr/vr_mr.cpp").read_text(encoding="utf-8", errors="replace")

CONV = re.compile(r"%[-+ #0]*(?:\*|\d+)?(?:\.(?:\*|\d+))?(?:hh|h|ll|l|z)?[diouxXfFeEgGsc]")


def font_chars():
    m = re.search(r's_mrFontChars\[\] = "((?:[^"\\]|\\.)*)";', FONT)
    return set(m.group(1)) | {"\n"}


def function(src, head):
    at = src.index(head)
    depth, i = 0, src.index("{", at)
    while True:
        if src[i] == "{":
            depth += 1
        elif src[i] == "}":
            depth -= 1
            if depth == 0:
                return src[at:i + 1]
        i += 1


def literals(code):
    """the string literals of each snprintf/sprintf format and each vr_mr_ call"""
    out = []
    for m in re.finditer(r"\b(?:snprintf|sprintf|vr_mr_\w+)\s*\(", code):
        depth, i = 0, m.end() - 1
        while True:
            c = code[i]
            if c == "(":
                depth += 1
            elif c == ")":
                depth -= 1
                if depth == 0:
                    break
            elif c == '"':
                j = i + 1
                while code[j] != '"':
                    j += 2 if code[j] == "\\" else 1
                i = j
            i += 1
        for s in re.findall(r'"((?:[^"\\]|\\.)*)"', code[m.end():i]):
            out.append(s.replace("\\n", "\n").replace('\\"', '"'))
    return out


def bad_chars(text, have):
    text = CONV.sub("", text.replace("%%", "\x01")).replace("\x01", "%")
    return sorted({c for c in text.upper() if c not in have})


def main():
    have = font_chars()
    ok = True
    sources = [
        ("chr.c gevrMrFigurePanels", function(CHR, "void gevrMrFigurePanels(")),
        ("gevr_spectator.c", SPEC),
        ("vr_mr.cpp board", MR[MR.index("static void mr_emit_text("):]),
    ]
    count = 0
    for where, code in sources:
        for text in literals(code):
            count += 1
            missing = bad_chars(text, have)
            if missing:
                print(f"FAIL {where}: {text!r} draws {missing} as '?'")
                ok = False
    good = "%" in have and not bad_chars("HEALTH %d%%", have)
    print(("PASS" if good else "FAIL") + " a. the font has a '%' (a held guard's \"HEALTH 100%\")")
    ok &= good
    print(("PASS" if ok else "FAIL") + f" b. every one of {count} fixed texts the room font draws has its glyphs")
    print("all checks passed" if ok else "FAILED")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
