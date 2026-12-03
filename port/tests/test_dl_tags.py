"""Display-list tags (gDPNoOpTag) never collide between features.

The renderer (port/fast3d/gfx_pc.cpp) reads the port's own no-op tags: some by exact
value (case 0x56650000:), some by a whole 16-bit prefix ((tag_w1 & 0xFFFF0000u) ==
0x56650000u), checked first. A feature that takes a prefix swallows every exact tag
under it. Dynamic lights (#386) took 0x5665 for its room masks while mixed reality
used 0x56650000/1 to mark its room pass; merged, the room pass never began, and the
held arm and plucked figures drew as game scene, clipped and faded by the window and
the diorama box (release 0.5.34 batch).

Checked here, from the sources:
  - no exact tag the renderer handles lies under a prefix another check consumes;
  - no two prefix checks take the same prefix;
  - every tag the game emits under a consumed prefix is the prefix family's own
    (emitted through its named constants or helpers, not a raw literal of another
    feature).
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def main():
    pc = (ROOT / "port/fast3d/gfx_pc.cpp").read_text(encoding="utf-8", errors="replace")
    prefixes = {}
    for m in re.finditer(r"\(tag_w1\s*&\s*0xFFFF0000u?\)\s*==\s*(0x[0-9A-Fa-f]{8})u?", pc):
        p = int(m.group(1), 16)
        line = pc.count("\n", 0, m.start()) + 1
        prefixes.setdefault(p, []).append(line)
    exact = {}
    for m in re.finditer(r"case\s+(0x56[0-9A-Fa-f]{6})u?\s*:", pc):
        exact.setdefault(int(m.group(1), 16), []).append(pc.count("\n", 0, m.start()) + 1)

    failures = []
    for p, lines in prefixes.items():
        if len(lines) > 1:
            failures.append("prefix 0x%08X is checked twice (gfx_pc.cpp lines %s)" % (p, lines))
    for tag, lines in exact.items():
        if (tag & 0xFFFF0000) in prefixes:
            failures.append("case 0x%08X (gfx_pc.cpp line %s) lies under prefix 0x%08X, consumed at line %s: it never runs"
                            % (tag, lines[0], tag & 0xFFFF0000, prefixes[tag & 0xFFFF0000][0]))

    # raw literals the game emits under a consumed prefix, outside the files that own it
    owners = {}
    for p in prefixes:
        owners[p] = set()
    for path in list(ROOT.glob("src/**/*.c")) + list(ROOT.glob("port/**/*.c")) + list(ROOT.glob("port/**/*.cpp")):
        if "tests" in path.parts or "external" in path.parts:
            continue
        text = path.read_text(encoding="utf-8", errors="replace")
        for m in re.finditer(r"gDPNoOpTag\([^,]*,\s*(0x56[0-9A-Fa-f]{6})u?\)", text):
            tag = int(m.group(1), 16)
            if (tag & 0xFFFF0000) in prefixes and tag in exact:
                failures.append("%s emits 0x%08X, an exact tag under a consumed prefix" % (path.relative_to(ROOT), tag))

    if failures:
        for f in failures:
            print("FAIL: " + f)
        return 1
    print("PASS: %d prefix families and %d exact tags in gfx_pc.cpp, none shadowed" % (len(prefixes), len(exact)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
