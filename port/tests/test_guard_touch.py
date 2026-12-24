"""A guard who walks up to a standing player and stops never nudges them (review, 2026-12-21).

bondview2.c gevrChrBumpOut pushes a player out of a guard they were put inside of. A walk tests
the mover's circle against the other's diamond, so on the diagonal a guard legally stopped at
the player was 2.9 units "inside" by the player's test alone, and the player was pushed. The
overlap (port/include/gevr_collision.h gevrGuardOverlap) is compiled natively here:

  a. all round, a guard stopped at the player by his own test: no overlap;
  b. all round, a player stopped at the guard by theirs: no overlap;
  c. all round, three units further in than either stop, and on his centre: an overlap;
  d. the bump-out uses it.
The push itself is played in test_guard_bump_out_play.py.
"""
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
CODE = r"""
#include <stdio.h>
#include "gevr_collision.h"
#define P 30.0f
#define G 20.0f
/* how far out along the angle a mover (radius m) is stopped by the other's diamond (radius o) */
static float stop(float m, float o, float x, float z)
{
    const float d[8] = { o, 0, 0, o, -o, 0, 0, -o };
    float r = 100.0f;
    while (r > 0.0f && gevrPolygonClearance(d, 4, x * r, z * r) > m) r -= 0.01f;
    return r;
}
int main(void)
{
    float a = 0.0f, b = 0.0f, c = 1e9f;
    for (int i = 0; i < 360; i++) {
        const float x = cosf(i * 0.0174533f), z = sinf(i * 0.0174533f);
        const float guard = stop(G, P, x, z), player = stop(P, G, x, z), in = fminf(guard, player) - 3.0f;
        a = fmaxf(a, gevrGuardOverlap(P, G, x * guard, z * guard));
        b = fmaxf(b, gevrGuardOverlap(P, G, x * player, z * player));
        c = fminf(c, gevrGuardOverlap(P, G, x * in, z * in));
    }
    const int ok[3] = { a <= 0.5f, b <= 0.5f, c > 0.5f && gevrGuardOverlap(P, G, 0, 0) > 20.0f };
    printf("%s a. a guard stopped at the player: no overlap (%.2f)\n", ok[0] ? "PASS" : "FAIL", a);
    printf("%s b. a player stopped at the guard: no overlap (%.2f)\n", ok[1] ? "PASS" : "FAIL", b);
    printf("%s c. further in, and on his centre: an overlap (%.2f)\n", ok[2] ? "PASS" : "FAIL", c);
    return !(ok[0] && ok[1] && ok[2]);
}
"""


def main():
    with tempfile.TemporaryDirectory(prefix="gevr-guard-touch-") as t:
        src, exe = Path(t) / "touch.c", Path(t) / ("touch.exe" if sys.platform == "win32" else "touch")
        src.write_text(CODE, encoding="utf-8")
        subprocess.run([shutil.which("gcc") or "gcc", "-std=gnu11", "-I" + str(ROOT / "port/include"), str(src),
                        "-o", str(exe), "-lm"], check=True)
        bad = subprocess.run([str(exe)]).returncode
    view = (ROOT / "src/game/bondview2.c").read_text(encoding="utf-8")
    start = view.index("static void gevrChrBumpOut(struct coord3d *move_offset)\n{")
    good = "gevrGuardOverlap(g_CurrentPlayer->field_488.collision_radius, chr->chrwidth, dx, dz)" in view[start:view.index("\n}", start)]
    print(("PASS" if good else "FAIL") + " d. the bump-out measures with it (bondview2.c)")
    return int(bool(bad) or not good)


if __name__ == "__main__":
    sys.exit(main())
