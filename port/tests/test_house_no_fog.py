"""Your House has no fog and no fade at range (owner's headset round, 2026-12-07).

A house round loads a theme level, and that level's fog went on reaching the props in the
real room. Over passthrough a prop fading at range shows the room through it while its solid
pixels still write depth (VR_FADE_DEPTH), so a pickup or a guard's body across the room
stood invisible and hid what was behind it. The real functions, cut from the game's sources
and built with stand-ins for what they call:
- propobj.c chrobjFogVisRangeRelated: a prop past the fog's far edge fades out (0) on a level,
  and stays whole (1) in a house round, at every depth;
- bgfog.c gevrFogDepthColor: a prop the fog tints (1) or hides (0) on a level is drawn clear (2)
  in a house round.
"""

import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]

PRELUDE = r"""
#include <stdio.h>
typedef float f32;
typedef int s32;
typedef struct { f32 zDepth; } PropRecord;
typedef struct NearFogRecord { f32 NearFog; f32 MaxVisRange; f32 MaxObfuscationRange; } NearFogRecord;
typedef union { f32 rgba[4]; } rgba_f32;
static NearFogRecord s_fog = { 1000.0f, 4000.0f, 500.0f };
static int s_house, s_diorama, s_fogged;
int VrFog = 1;
NearFogRecord *fogGetNearFogValuesP(void) { return &s_fog; }
f32 getPlayer_c_lodscalez(void) { return 1.0f; }
f32 gevrFogPropVisRange(f32 maxvisrange) { return maxvisrange; }
int vr_mr_diorama_active(void) { return s_diorama; }
int vr_mr_flat_diorama_active(void) { return s_diorama; }
int gevrHouseRoundLive(void) { return s_house; }
s32 gevrFogDepthColorOn(f32 zDepth, rgba_f32 *color) { (void)zDepth; (void)color; return s_fogged; }
"""

MAIN = r"""
int main(void)
{
    static const f32 depths[] = { 100.0f, 600.0f, 2000.0f, 5000.0f, 50000.0f };
    PropRecord prop;
    rgba_f32 colour;
    int failed = 0;
    for (int house = 0; house < 2; house++) {
        s_house = house;
        for (unsigned i = 0; i < sizeof(depths) / sizeof(depths[0]); i++) {
            prop.zDepth = depths[i];
            printf("fade house=%d depth=%g %g\n", house, depths[i], chrobjFogVisRangeRelated(&prop, 30.0f));
        }
        for (s_fogged = 0; s_fogged < 3; s_fogged++)
            printf("fog house=%d on=%d %d\n", house, s_fogged, gevrFogDepthColor(1000.0f, &colour));
    }
    return failed;
}
"""


def function(source, signature):
    start = source.index(signature)
    end = source.index("{", start) + 1
    depth = 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]


def main():
    propobj = (ROOT / "src/game/propobj.c").read_text(encoding="utf-8", errors="replace")
    bgfog = (ROOT / "src/game/bgfog.c").read_text(encoding="utf-8", errors="replace")
    code = (PRELUDE + function(propobj, "f32 chrobjFogVisRangeRelated(PropRecord *prop, f32 size)") + "\n"
            + function(bgfog, "s32 gevrFogDepthColor(f32 zDepth, rgba_f32 *color)") + "\n" + MAIN)
    cc = os.environ.get("CC") or shutil.which("clang") or shutil.which("gcc")
    if not cc:
        print("FAIL: needs a C compiler (clang or gcc)")
        return 1
    with tempfile.TemporaryDirectory(prefix="gevr-house-fog-") as temp:
        source, exe = Path(temp) / "house_fog.c", Path(temp) / "house_fog.exe"
        source.write_text(code, encoding="utf-8")
        built = subprocess.run([cc, "-std=c11", "-O1", "-DGEVR=1", "-DVERSION_US=1", str(source), "-o", str(exe)],
                               text=True, capture_output=True)
        if built.returncode:
            print("FAIL: the functions do not build\n" + built.stderr)
            return 1
        lines = subprocess.run([str(exe)], text=True, capture_output=True, check=True).stdout.split("\n")
    fades = {}
    fogs = {}
    for line in lines:
        part = line.split()
        if part and part[0] == "fade":
            fades[(part[1], part[2])] = float(part[3])
        elif part and part[0] == "fog":
            fogs[(part[1], part[2])] = int(part[3])
    failed = []

    def check(name, ok, detail=""):
        print(("PASS " if ok else "FAIL ") + name + (f" ({detail})" if detail else ""), flush=True)
        if not ok:
            failed.append(name)

    level = {k[1]: v for k, v in fades.items() if k[0] == "house=0"}
    house = {k[1]: v for k, v in fades.items() if k[0] == "house=1"}
    check("on a level, a prop past the fog's far edge fades out", level.get("depth=50000") == 0.0, str(level))
    check("on a level, a near prop is whole", level.get("depth=100") == 1.0, str(level))
    check("in a house round, a prop is whole at every depth", house and all(v == 1.0 for v in house.values()),
          str(house))
    check("on a level, the fog tints and hides as it says",
          fogs.get(("house=0", "on=1")) == 1 and fogs.get(("house=0", "on=0")) == 0, str(fogs))
    check("in a house round, nothing is fogged or hidden by fog",
          all(fogs.get(("house=1", f"on={i}")) == 2 for i in range(3)), str(fogs))
    print("FAIL" if failed else "PASS", "test_house_no_fog")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
