"""A flat game on a fast screen draws its in-between frames online too (#377).

Between the game's 60 Hz frames, a screen faster than that (120, 144, 180 Hz)
is given the last frame again with the camera turned by the look since
(#274, port/flat/flat_headset.c). That is for one view on the screen: split
screen keeps the 60 Hz clock. The test was getPlayerCount() == 1, the
players in the game; online every machine has the whole party's players, so
co-op and deathmatch stayed at 60 fps on a 180 Hz monitor. The test is now
the views this screen draws (net_core.c gevrLocalViewCount: online its own
players, a couch match its seats, offline getPlayerCount as before).

Checks both places that allow the redraw in bondview2.c: the look's record
and the camera the redraws move from.
"""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def body(text, signature):
    start = text.index(signature)
    brace = text.index("{", start)
    depth, end = 1, brace + 1
    while depth:
        depth += {"{": 1, "}": -1}.get(text[end], 0)
        end += 1
    return text[brace:end]


def code(text):
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def main():
    src = (ROOT / "src/game/bondview2.c").read_text(encoding="utf-8")
    look = code(body(src, "static void gevrFlatLookRecord(void)"))
    ok = re.search(r"l->ok = ([^;]*);", look)
    assert ok, "gevrFlatLookRecord no longer sets l->ok"
    assert "gevrLocalViewCount() == 1" in ok.group(1), ok.group(1)
    assert "getPlayerCount()" not in ok.group(1), "the redraw is for one view, not one player: " + ok.group(1)

    flat = code(src[src.index("flatCameraWorld(cam_pos.f") - 900:src.index("flatCameraWorld(cam_pos.f")])
    gate = flat[flat.rindex("if (!g_gevrStereo && !s_gevrCopyTrace"):]
    assert "gevrLocalViewCount() == 1" in gate and "getPlayerCount()" not in gate, gate

    net = (ROOT / "port/src/net/net_core.c").read_text(encoding="utf-8")
    views = code(body(net, "int gevrLocalViewCount(void)"))
    assert "netLocalSlotCount()" in views, "online: the views are this machine's own players"
    print("flat redraws: one view on the screen, online or not")


if __name__ == "__main__":
    main()
