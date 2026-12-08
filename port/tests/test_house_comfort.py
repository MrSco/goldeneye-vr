"""Your House: the stick turns and snaps nothing (the house stays lined up with the room,
bondview2.c gevrHouseViewLock), so the comfort ring must not close for it.
Owner 2026-12-08: "the right stick makes the vignette come up, even though it doesn't
move me around."

The ring is drawn only in stereo, which no PC test runs, so this checks the source: the
ring's input branch is shut while the view is locked, and the shut branch also drops a
snap turn's held pulse."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
view = (ROOT / "src/game/bondview2.c").read_text(encoding="utf-8")


def body(text, signature):
    """The function's text, from its signature to its closing brace at column 0."""
    start = text.index(signature)
    return text[start:text.index("\n}\n", start)]


ring = body(view, "float gevrStereoVignette(void)")
gate = ring[ring.index("    if (g_gevrStereo"):ring.index("    {", ring.index("    if (g_gevrStereo"))]
assert "!gevrHouseViewLock(NULL)" in gate, "the comfort ring still counts the stick in a house round"
assert "!vr_mr_suppress_head_walk()" in gate

# the branch it falls to clears a snap's pulse, so a snap that turned nothing shows no ring
shut = ring[ring.index("    else\n    {", ring.index(gate)):]
assert "s_gevrSnapVignetteHold = 0;" in shut[:shut.index("    }")]

# the lock is the same one that holds the heading (the turn code), not a look-alike
turn = view[view.index("/* Your House: no turning;"):]
assert "if (gevrHouseViewLock(NULL))" in turn[:400]
print("house comfort: the ring ignores the stick while the house holds the view")
