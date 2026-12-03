"""The scanned home (docs/house-mixed-reality.md): its model and text form
(port/src/gevr_house.c), where guards walk in it (port/src/gevr_house_nav.c), and
its floor as linked triangles, the collision tiles' shape (port/src/gevr_house_tiles.c).

GEVR_HOUSE_PRIVATE=<a gevr_house.txt>: also walks a real scan (the owner's is kept
out of the repo) and prints what each floor's rooms reach.
"""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile
from gevr_testcc import sanitize

ROOT = Path(__file__).resolve().parents[2]
cc = shutil.which("gcc") or "gcc"
flags = ["-std=c11", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + str(ROOT / "port/include")]
flags += sanitize("-fsanitize=address,undefined", "-fno-sanitize-recover=all")
with tempfile.TemporaryDirectory(prefix="gevr-house-") as temp:
    for name, sources, args in (
        ("house_native", ["port/src/gevr_house.c", "port/tests/house_native.c"], [temp]),
        ("house_nav_native", ["port/src/gevr_house.c", "port/src/gevr_house_nav.c", "port/tests/house_nav_native.c"],
         [os.environ["GEVR_HOUSE_PRIVATE"]] if os.environ.get("GEVR_HOUSE_PRIVATE") else []),
        ("house_tiles_native", ["port/src/gevr_house.c", "port/src/gevr_house_nav.c", "port/src/gevr_house_tiles.c",
                                "port/tests/house_tiles_native.c"],
         [os.environ["GEVR_HOUSE_PRIVATE"]] if os.environ.get("GEVR_HOUSE_PRIVATE") else []),
    ):
        exe = Path(temp) / name
        subprocess.run([cc, *flags, *[str(ROOT / s) for s in sources], "-lm", "-o", str(exe)], check=True)
        subprocess.run([str(exe), *args], check=True, timeout=120)
