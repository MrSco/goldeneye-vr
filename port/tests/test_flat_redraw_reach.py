"""A flat refresh between game frames shows only what the game frame drew (#401).

On a screen faster than 60 Hz the frames between game frames draw the last
game frame again with the camera turned by the mouse since
(port/flat/flat_headset.c flatRedrawFrame). What the game frame drew past the
screen's edges is all such a frame can show; past that the clear colour,
black, showed in wedges at the edges (180 Hz report, looking up a ladder).

- The sky was built to the screen's edges exactly (sky.c). It is now built
  over a screen widened by GEVR_SKY_OVERSCAN each way while those frames are
  wanted, with pixels turned into clip space against the real screen.
- The turn was clamped to 7 degrees, but a yaw while looking up or down also
  turns the picture about its middle, and at a wide view 7 degrees of yaw
  carries a corner past an eighth. flatTurnShare cuts the turn so that every
  corner of the turned view lands within FLAT_REDRAW_REACH of the frame's.

The class: anything the frame draws only to the screen's edges. The reach
must stay inside what each of them draws past the edges: the portal test
(bg.c, an eighth), the sky's overscan, fast3d's clip margin (0.3).
"""
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
CC = shutil.which("gcc") or "gcc"


def body(text, signature):
    """the definition's text, from its signature through its closing brace (not a
    forward declaration: the first match followed by its body)"""
    start = text.index(signature)
    while text[text.index(")", start) + 1:].lstrip()[0] != "{":
        start = text.index(signature, start + 1)
    brace = text.index("{", start)
    depth, end = 1, brace + 1
    while depth:
        depth += {"{": 1, "}": -1}.get(text[end], 0)
        end += 1
    return text[start:end]


def code(text):
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def number(text, pattern):
    m = re.search(pattern, text)
    assert m, pattern
    return float(m.group(1))


HARNESS = r"""
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
typedef float f32;
struct { f32 pitchDeg; } g_gevrFlatLook;
void flatLookDelta(float yaw, float pitch, float out[16]);
float flatTurnShare(float yaw, float pitch, float tx, float ty);
%(reach)s
%(look)s
%(covered)s
%(share)s

static int failures;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: " __VA_ARGS__); printf("\n"); failures++; } } while (0)

int main(void)
{
    /* GoldenEye's 60 degree view on a 16:9 window, and zoomed in, and a 4:3 one */
    const float views[3][2] = { { 1.0264f, 0.5774f }, { 0.3f, 0.17f }, { 0.7698f, 0.5774f } };
    float delta[16];

    for (int v = 0; v < 3; v++) {
        const float tx = views[v][0], ty = views[v][1];
        for (int p = -85; p <= 85; p += 5) {
            g_gevrFlatLook.pitchDeg = (float)p;
            /* a small turn is shown whole */
            CHECK(flatTurnShare(0.5f, 0.0f, tx, ty) == 1.0f, "view %%d pitch %%d: half a degree cut", v, p);
            for (int y = -7; y <= 7; y++) {
                for (int q = -7; q <= 7; q += 7) {
                    if (p + q > 90 || p + q < -90) continue;
                    const float s = flatTurnShare((float)y, (float)q, tx, ty);
                    flatLookDelta(y * s, q * s, delta);
                    CHECK(flatTurnCovered(delta, tx, ty), "view %%d pitch %%d turn %%d,%%d share %%.3f: a corner past the reach", v, p, y, q, s);
                    CHECK(s >= 0.2f, "view %%d pitch %%d turn %%d,%%d: share %%.3f, frames between ticks barely turn", v, p, y, q, s);
                }
            }
        }
    }
    /* the report: looking up a ladder, a 7 degree flick; the old clamp let the corners past */
    g_gevrFlatLook.pitchDeg = 75.0f;
    flatLookDelta(7.0f, 0.0f, delta);
    CHECK(!flatTurnCovered(delta, 1.0264f, 0.5774f), "the reported turn should need cutting");
    CHECK(flatTurnShare(7.0f, 0.0f, 1.0264f, 0.5774f) < 1.0f, "the reported turn was not cut");
    /* no view recorded: the turn is left as it was */
    CHECK(flatTurnShare(7.0f, 7.0f, 0.0f, 0.0f) == 1.0f, "no view: the turn should stand");
    if (failures) return 1;
    printf("flat refreshes: every corner within what the game frame drew\n");
    return 0;
}
"""


def main():
    flat = (ROOT / "port/flat/flat_headset.c").read_text(encoding="utf-8")
    reach_line = re.search(r"#define FLAT_REDRAW_REACH [^\n]*", flat).group(0)
    reach = number(reach_line, r"FLAT_REDRAW_REACH ([0-9.]+)f")
    look = body(flat, "void flatLookDelta(float yaw, float pitch, float out[16])\n{")
    covered = body(flat, "static int flatTurnCovered(")
    share = body(flat, "float flatTurnShare(")

    redraw = code(body(flat, "int flatRedrawFrame(void)"))
    turn = redraw[redraw.index("inputMousePeekLookDeg"):]
    assert turn.index("flatTurnShare(") < turn.index("flatLookDelta(yaw, pitch, delta)"), \
        "flatRedrawFrame must cut the turn (flatTurnShare) before it builds the delta"

    record = code(body((ROOT / "src/game/bondview2.c").read_text(encoding="utf-8"),
                       "static void gevrFlatLookRecord(void)"))
    assert "l->tanX =" in record and "l->tanY =" in record, "the look record no longer keeps the view's size"

    # what the frame draws past the edges, each at least the reach
    sky = (ROOT / "src/game/sky.c").read_text(encoding="utf-8")
    overscan = number(sky, r"#define GEVR_SKY_OVERSCAN ([0-9.]+)f")
    assert 1.0 + 2.0 * overscan >= reach, f"sky overscan {overscan} short of the reach {reach}"
    bg = code((ROOT / "src/game/bg.c").read_text(encoding="utf-8"))
    flatPortal = bg[bg.index("if (flatHighRefreshWanted())"):]
    portal = number(flatPortal, r"\* ([0-9.]+)f;")
    assert 1.0 + 2.0 * portal >= reach, f"portal widening {portal} short of the reach {reach}"
    gfx = (ROOT / "port/fast3d/gfx_pc.cpp").read_text(encoding="utf-8")
    clip = number(gfx, r"vr_clip_margin_x_w = vr_clip_margin_y_w = ([0-9.]+)f;")
    assert 1.0 + clip >= reach, f"fast3d's flat clip margin {clip} short of the reach {reach}"

    # the sky: widened while those frames are wanted, emitted against the real screen
    entry = code(body(sky, "Gfx *skyRender(Gfx *gdl)\n{"))
    assert "flatHighRefreshWanted()" in entry and "c_screenleft = left - mx" in entry, \
        "skyRender no longer widens the screen for a flat refresh"
    for sig in ("static Gfx *skyPortRenderPoly(", "static Gfx *skyPortRenderWaterPoly(",
                "void sub_GAME_7F097388("):
        fn = code(body(sky, sig))
        assert "getPlayer_c_screen" not in fn, f"{sig} must turn pixels into clip space with SKY_REAL_*"
    fill = code(body(sky, "static Gfx *skyPortRenderFill("))
    assert "x1 = rl - rw" in fill, "the fill's far edges must be the real screen's (s16 range)"
    for scale in re.findall(r"\(maxAbsW > [^;]*;", code(sky)):
        assert "SKY_NDC_MAX()" in scale, "a sky wScale ignores the overscan's wider NDC: " + scale

    harness = HARNESS % {"reach": reach_line, "look": look, "covered": covered, "share": share}
    with tempfile.TemporaryDirectory(prefix="gevr-reach-") as temp:
        src = Path(temp) / "reach.c"
        exe = Path(temp) / "reach.exe"
        src.write_text(harness, encoding="utf-8")
        subprocess.run([CC, "-std=c11", "-O2", "-Wall", "-Werror", str(src), "-o", str(exe), "-lm"], check=True)
        subprocess.run([str(exe)], check=True)


if __name__ == "__main__":
    main()
