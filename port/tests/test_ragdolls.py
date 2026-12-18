"""Build the real Jolt backend and adapter against synthetic game models.

Requires CMake and a C/C++ compiler. Pass --jolt-source for an existing v5.6.0
checkout; otherwise CMake fetches the pinned upstream source normally.
"""
from pathlib import Path
import argparse
import re
import shutil
import subprocess
import sys
from gevr_testcc import sanitize  # the sanitizers where the compiler links them

ROOT = Path(__file__).resolve().parents[2]


def function(source, name):
    start = re.search(r"^[A-Za-z_][\w *]*\b" + re.escape(name)
                      + r"\([^;{]*\)\s*\{", source, re.M).start()
    opening = source.index("{", start)
    depth, end = 1, opening + 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--jolt-source", type=Path)
    parser.add_argument("--build-dir", type=Path, default=ROOT / "build" / ("ragdoll-tests-" + sys.platform))
    args = parser.parse_args()
    # The fixture requires GNU flags and pthread. Keep its Ninja build
    # separate from an existing Visual Studio generator cache.
    mingw = sys.platform == "win32" and shutil.which("ninja") and shutil.which("g++")
    build = args.build_dir.resolve()
    if mingw and build.name == "ragdoll-tests-win32":
        build = build.with_name("ragdoll-tests-mingw")
    build.mkdir(parents=True, exist_ok=True)
    model = (ROOT / "src/game/model.c").read_text()
    fixture = (ROOT / "port/tests/ragdoll_native.c").read_text()
    lookups = "\n".join(function(model, name) for name in
                         ("modelGetNodeRwData", "modelApplyHeadRelations", "modelFindNodeMtxIndex"))
    maths = (ROOT / "src/game/matrixmath.c").read_text()
    lookups += "\n" + "\n".join(function(maths, name) for name in
        ("matrix_4x4_copy", "matrix_4x4_multiply", "matrix_4x4_multiply_in_place",
         "matrix_4x4_set_identity", "matrix_4x4_set_position", "matrix_4x4_set_identity_and_position",
         "matrix_4x4_set_rotation_around_y", "matrix_4x4_set_rotation_around_z",
         "matrix_column_3_scalar_multiply_2"))
    props = (ROOT / "src/game/propobj.c").read_text()
    lookups += "\n" + "\n".join(function(props, name) for name in
        ("chrobjGetBboxFromObjFile", "chrobjGetBboxFromObjectRecord",
         "sub_GAME_7F04F244", "door7F0526EC"))
    test_source = build / "ragdoll_native.c"
    test_source.write_text(fixture.replace("/* PRODUCTION_LOOKUPS */", lookups))
    configure = ["cmake", "-S", str(ROOT / "port/tests/ragdoll"), "-B", str(build),
                 # forward slashes: CMake reads a Windows path's backslashes as escapes
                 "-DCMAKE_BUILD_TYPE=Release", "-DGEVR_TEST_SOURCE=" + test_source.as_posix(),
                 "-DGEVR_TEST_SANITIZE=" + ("ON" if sanitize("-fsanitize=address,undefined", cc=shutil.which("c++") or "c++")
                                            else "OFF")]
    if mingw:
        configure.extend(["-G", "Ninja", "-DCMAKE_C_COMPILER=gcc", "-DCMAKE_CXX_COMPILER=g++"])
        cached = ROOT / "port/tests/ragdoll/build/_deps/joltphysics-src"
        if not args.jolt_source and (cached / ".git").exists():
            revision = subprocess.run(["git", "-C", str(cached), "rev-parse", "HEAD"],
                                      capture_output=True, text=True)
            if revision.returncode == 0 and "GIT_TAG " + revision.stdout.strip() in (ROOT / "cmake/physics.cmake").read_text():
                args.jolt_source = cached
    if args.jolt_source:
        configure.append("-DFETCHCONTENT_SOURCE_DIR_JOLTPHYSICS=" + args.jolt_source.resolve().as_posix())
    subprocess.run(configure, check=True)
    subprocess.run(["cmake", "--build", str(build), "--parallel", "4"], check=True)
    subprocess.run([str(build / "ragdoll_native")], check=True)
