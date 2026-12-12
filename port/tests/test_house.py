"""The scanned home (docs/house-mixed-reality.md): its model and text form
(port/src/gevr_house.c), where guards walk in it (port/src/gevr_house_nav.c), and
its floor as linked triangles, the collision tiles' shape (port/src/gevr_house_tiles.c),
where it stands in a level (port/src/gevr_house_spot.c),
and those added to a level's collision tiles (port/src/gevr_house_stan.c), read back by
GoldenEye's own stan code: its room tables, the tile under a point, the walk between two.

GEVR_HOUSE_PRIVATE=<a gevr_house.txt>: also walks a real scan (the owner's is kept
out of the repo) and prints what each floor's rooms reach.
"""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile
from gevr_testcc import sanitize
from test_reinforcements import block

ROOT = Path(__file__).resolve().parents[2]
cc = shutil.which("gcc") or "gcc"
# _GNU_SOURCE as the game's own build (CMakeLists.txt): glibc hides strnlen and the other POSIX names under -std=c11
flags = ["-std=c11", "-O1", "-Wall", "-Wextra", "-Werror", "-D_GNU_SOURCE", "-I" + str(ROOT / "port/include")]
flags += sanitize("-fsanitize=address,undefined", "-fno-sanitize-recover=all")
with tempfile.TemporaryDirectory(prefix="gevr-house-") as temp:
    for name, sources, args in (
        ("house_native", ["port/src/gevr_house.c", "port/tests/house_native.c"], [temp]),
        ("house_nav_native", ["port/src/gevr_house.c", "port/src/gevr_house_nav.c", "port/tests/house_nav_native.c"],
         [os.environ["GEVR_HOUSE_PRIVATE"]] if os.environ.get("GEVR_HOUSE_PRIVATE") else []),
        ("house_tiles_native", ["port/src/gevr_house.c", "port/src/gevr_house_nav.c", "port/src/gevr_house_tiles.c",
                                "port/tests/house_tiles_native.c"],
         [os.environ["GEVR_HOUSE_PRIVATE"]] if os.environ.get("GEVR_HOUSE_PRIVATE") else []),
        ("house_occlude_native", ["port/src/gevr_house.c", "port/src/gevr_house_nav.c", "port/src/gevr_house_tiles.c",
                                  "port/src/gevr_house_occlude.c", "port/src/gevr_house_stairs.c",
                                  "port/src/gevr_house_drop.c", "port/tests/house_occlude_native.c"], []),
        ("house_decal_native", ["port/src/gevr_house.c", "port/src/gevr_house_nav.c", "port/src/gevr_house_tiles.c",
                                "port/src/gevr_house_occlude.c", "port/src/gevr_house_decal.c",
                                "port/tests/house_decal_native.c"], []),
        ("envdepth_native", ["port/src/gevr_envdepth.c", "port/tests/envdepth_native.c"], []),
        ("house_breach_native", ["port/src/gevr_house.c", "port/src/gevr_house_nav.c", "port/src/gevr_house_tiles.c",
                                 "port/src/gevr_house_pads.c", "port/src/gevr_house_occlude.c",
                                 "port/src/gevr_house_breach.c", "port/tests/house_breach_native.c"], []),
        ("house_stations_native", ["port/src/gevr_house.c", "port/src/gevr_house_breach.c",
                                   "port/src/gevr_house_stations.c", "port/tests/house_stations_native.c"], []),
        ("house_drop_native", ["port/src/gevr_house.c", "port/src/gevr_house_drop.c", "port/tests/house_drop_native.c"], []),
        ("house_pack_native", ["port/src/gevr_house.c", "port/src/gevr_house_pack.c", "port/tests/house_pack_native.c"],
         [os.environ["GEVR_HOUSE_PRIVATE"]] if os.environ.get("GEVR_HOUSE_PRIVATE") else []),
        ("house_pads_native", ["port/src/gevr_house.c", "port/src/gevr_house_nav.c", "port/src/gevr_house_tiles.c",
                               "port/src/gevr_house_pads.c", "port/src/gevr_house_drop.c", "port/src/gevr_house_stairs.c",
                               "port/tests/house_pads_native.c"],
         [os.environ["GEVR_HOUSE_PRIVATE"]] if os.environ.get("GEVR_HOUSE_PRIVATE") else []),
        # a scan's or the host's floor of any shape fails cleanly (review 2026-12-10): the
        # static functions, their files included
        ("house_pads_chain_native", ["port/src/gevr_house.c", "port/src/gevr_house_nav.c", "port/src/gevr_house_tiles.c",
                                     "port/src/gevr_house_drop.c", "port/src/gevr_house_stairs.c",
                                     "port/tests/house_pads_chain_native.c"], []),
    ):
        exe = Path(temp) / name
        subprocess.run([cc, *flags, *[str(ROOT / s) for s in sources], "-lm", "-o", str(exe)], check=True)
        subprocess.run([str(exe), *args], check=True, timeout=120)

    # the floor's outline clipped on a stair grid and ear-clipped, too big for the buffers: left
    # out (review 2026-12-10); stack-protected, so an overrun stops the run where no sanitizer links
    exe = Path(temp) / "house_tiles_bounds_native"
    subprocess.run([cc, *flags, "-fstack-protector-all",
                    *[str(ROOT / s) for s in ("port/src/gevr_house.c", "port/src/gevr_house_nav.c",
                                              "port/tests/house_tiles_bounds_native.c")], "-lm", "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True, timeout=120)

    # where the house stands in a level (gevr_house_spot.c). gcc 13 reads gevrHouseStanAppend's
    # copy of the stan's tail (linked for gevrStanInfo) as a negative size; its bounds are
    # checked before it, so those warnings are off here
    exe = Path(temp) / "house_spot_native"
    subprocess.run([cc, *flags, "-Wno-array-bounds", "-Wno-stringop-overflow", "-Wno-restrict", "-I" + str(ROOT / "port/tests"),
                    *[str(ROOT / s) for s in ("port/src/gevr_house.c", "port/src/gevr_house_nav.c",
                                              "port/src/gevr_house_tiles.c", "port/src/gevr_stage.c",
                                              "port/src/gevr_house_stan.c", "port/src/gevr_house_spot.c",
                                              "port/tests/house_spot_native.c")], "-lm", "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True, timeout=120)

    # the house in the level (step 10 part 3, gevr_house_cut.c): the level's floor where it stands
    # cut out, its doors out joined to the level's floor outside them, at three level scales
    exe = Path(temp) / "house_cut_native"
    subprocess.run([cc, *flags, "-Wno-array-bounds", "-Wno-stringop-overflow", "-Wno-restrict", "-I" + str(ROOT / "port/tests"),
                    *[str(ROOT / s) for s in ("port/src/gevr_house.c", "port/src/gevr_house_nav.c",
                                              "port/src/gevr_house_tiles.c", "port/src/gevr_stage.c",
                                              "port/src/gevr_house_stan.c", "port/src/gevr_house_spot.c",
                                              "port/src/gevr_house_breach.c", "port/src/gevr_house_cut.c",
                                              "port/tests/house_cut_native.c")], "-lm", "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True, timeout=120)
    # ...a piece of it never past CUT_MAXV points (review 2026-12-10; the file included for its
    # static functions)
    exe = Path(temp) / "house_cut_bounds_native"
    subprocess.run([cc, *flags, "-Wno-array-bounds", "-Wno-stringop-overflow", "-Wno-restrict", "-I" + str(ROOT / "port/tests"),
                    *[str(ROOT / s) for s in ("port/src/gevr_house.c", "port/src/gevr_house_nav.c",
                                              "port/src/gevr_house_tiles.c", "port/src/gevr_stage.c",
                                              "port/src/gevr_house_stan.c", "port/src/gevr_house_spot.c",
                                              "port/src/gevr_house_breach.c",
                                              "port/tests/house_cut_bounds_native.c")], "-lm", "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True, timeout=120)

    # As the game links it: GoldenEye's own atan2f (0..2 pi) and table acosf/asinf replace the
    # C library's in libgevr.so, so the recenter's anchor yaw (gevrHouseYawOf) is run with them too
    math = [str(ROOT / "src/game" / n) for n in ("math_atan2f.c", "math_asinfacosf.c", "math_asinacos.c")]
    exe = Path(temp) / "house_native_game_math"
    subprocess.run([cc, "-std=c11", "-O1", "-D_LANGUAGE_C", "-I" + str(ROOT / "port/include"), "-I" + str(ROOT / "include"),
                    "-I" + str(ROOT / "src"), "-I" + str(ROOT / "src/game"),
                    str(ROOT / "port/src/gevr_house.c"), str(ROOT / "port/tests/house_native.c"), *math, "-lm",
                    "-o", str(exe)], check=True)
    subprocess.run([str(exe), temp], check=True, timeout=120)

    # port/tests/house_fixture.txt (the PC build's --house test house) is the fixture's text form
    maker = Path(temp) / "house_fixture_save.c"
    maker.write_text('#include "gevr_house.h"\n#include <stdio.h>\n#include "house_fixture.inc.h"\n'
                     'int main(int c, char **v) { GevrHouse h; (void)c; build(&h, 1); return gevrHouseSave(&h, v[1]); }\n',
                     encoding="utf-8")
    exe = Path(temp) / "house_fixture_save"
    subprocess.run([cc, "-std=c11", "-I" + str(ROOT / "port/include"), "-I" + str(ROOT / "port/tests"), str(maker),
                    str(ROOT / "port/src/gevr_house.c"), "-lm", "-o", str(exe)], check=True)
    saved = Path(temp) / "house_fixture.txt"
    subprocess.run([str(exe), str(saved)], check=True)
    assert saved.read_bytes().replace(b"\r\n", b"\n") == (ROOT / "port/tests/house_fixture.txt").read_bytes().replace(b"\r\n", b"\n"), \
        "port/tests/house_fixture.txt differs from house_fixture.inc.h's house: write it again"

    # the stan: GoldenEye's own functions, as they are in src/game/stan.c
    stan = (ROOT / "src/game/stan.c").read_text(encoding="utf-8")
    production = "\n\n".join(block(stan, s) for s in (
        "void stanBuildRoomData(", "bool stanTileHasZeroArea(", "void getTileMidPoint(StandTile *tile, coord3d *out)\n{",
        "f32 getShortest2dDispToInfTripleEdge(StandTile *tile, s32 start3index, f32 p_x, f32 p_z)\n{",
        "f32 getShortest2dDispToInfTileEdge(StandTile *tile,s32 index,f32 p_x,f32 p_z)\n{",
        "f32 stanGetPositionYValue(", "int getRotationalDirectionBetween(", "s32 sub_GAME_7F0B07BC(",
        "bool sub_GAME_7F0B0914(", "s32 walkTilesBetweenPoints_NoCallback(", "StandTile *stanFindTileBelowPos(coord3d *pos, u8 *rooms, f32 *yRtn)\n{"))
    fixture = (ROOT / "port/tests/house_stan_native.c").read_text(encoding="utf-8")
    source = Path(temp) / "house_stan_native.c"
    source.write_text(fixture.replace("/* INSERT_STAN */", production), encoding="utf-8")
    exe = Path(temp) / "house_stan_native"
    game = ["-std=gnu11", "-O1", "-fms-extensions", "-Wno-builtin-declaration-mismatch", "-w"]
    game += ["-D" + v for v in ("GEVR=1", "PLATFORM_64BIT=1", "_LANGUAGE_C=1", "VERSION=2", "VERSION_US=1", "LANG_US=1")]
    game += ["-I" + str(ROOT / p) for p in (".", "port/include", "port/tests", "include", "src", "src/game")]
    game += sanitize("-fsanitize=address,undefined", "-fno-sanitize-recover=all")
    subprocess.run([cc, *game, str(source), *[str(ROOT / s) for s in (
        "port/src/gevr_stage.c", "port/src/gevr_house.c", "port/src/gevr_house_nav.c",
        "port/src/gevr_house_tiles.c", "port/src/gevr_house_stan.c", "port/src/gevr_house_drop.c",
        "port/src/gevr_house_stairs.c")], "-lm", "-o", str(exe)], check=True)
    subprocess.run([str(exe), *([os.environ["GEVR_HOUSE_PRIVATE"]] if os.environ.get("GEVR_HOUSE_PRIVATE") else [])],
                   check=True, timeout=120)
