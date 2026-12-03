"""The scanned home's model and its text form (port/src/gevr_house.c, docs/house-mixed-reality.md)."""
from pathlib import Path
import shutil
import subprocess
import tempfile
from gevr_testcc import sanitize

ROOT = Path(__file__).resolve().parents[2]
with tempfile.TemporaryDirectory(prefix="gevr-house-") as temp:
    exe = Path(temp) / "house_native"
    cc = shutil.which("gcc") or "gcc"
    args = [cc, "-std=c11", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + str(ROOT / "port/include")]
    args += sanitize("-fsanitize=address,undefined", "-fno-sanitize-recover=all")
    args += [str(ROOT / "port/src/gevr_house.c"), str(ROOT / "port/tests/house_native.c"), "-lm", "-o", str(exe)]
    subprocess.run(args, check=True)
    subprocess.run([str(exe), temp], check=True, timeout=60)
