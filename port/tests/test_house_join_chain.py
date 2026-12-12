"""A joined door's way to the level's paths (src/game/gevr_house_setup.c houseJoinChain,
docs/house-mixed-reality.md step 10) fits its buffers at its longest: a way of all
HOUSE_JOIN_TILES tiles has a point in each and the goal's pad after them, one more than pt[]
and ptTile[] held (release review 2026-12-10, finding 12).

The function is compiled as written into port/tests/house_join_chain_native.c, over a corridor
of GoldenEye stand tiles, its buffers allocated with a guard band checked as they are freed.
"""
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
from gevr_testcc import host_libc, sanitize
from test_reinforcements import block

ROOT = Path(__file__).resolve().parents[2]


def main():
    setup = (ROOT / "src/game/gevr_house_setup.c").read_text(encoding="utf-8")
    tiles = re.search(r"#define HOUSE_JOIN_TILES (\d+)", setup)
    assert tiles and tiles.group(1) == "2048", "house_join_chain_native.c's corridor is HOUSE_JOIN_TILES long: change it too"
    adj = re.search(r"#define HOUSE_ADJ_MAX \d+\n", setup).group(0)
    start, end = setup.index("#define HOUSE_JOIN_TILES"), setup.index("static s32 houseJoinChain(")
    code = "\n".join((adj, block(setup, "static void houseAdj("), setup[start:end],
                      block(setup, "static s32 houseJoinChain(")))
    fixture = (ROOT / "port/tests/house_join_chain_native.c").read_text(encoding="utf-8")
    assert "/* INSERT_JOIN */" in fixture
    cc = shutil.which("gcc") or "gcc"
    flags = ["-std=gnu11", "-O1", "-fms-extensions", "-Wno-builtin-declaration-mismatch", "-w"]
    flags += ["-D" + v for v in ("GEVR=1", "PLATFORM_64BIT=1", "_LANGUAGE_C=1", "VERSION=2", "VERSION_US=1", "LANG_US=1")]
    flags += ["-I" + str(ROOT / p) for p in (".", "port/include", "port/tests", "include", "src", "src/game")]
    flags += host_libc() + sanitize("-fsanitize=address,undefined", "-fno-sanitize-recover=all")
    with tempfile.TemporaryDirectory(prefix="gevr-house-join-") as temp:
        source, exe = Path(temp) / "house_join_chain_native.c", Path(temp) / "house_join_chain_native"
        source.write_text(fixture.replace("/* INSERT_JOIN */", code), encoding="utf-8")
        subprocess.run([cc, *flags, str(source), "-lm", "-o", str(exe)], check=True)
        return subprocess.run([str(exe)], timeout=120).returncode


if __name__ == "__main__":
    sys.exit(main())
