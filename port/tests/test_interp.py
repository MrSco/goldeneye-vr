"""Frames between game ticks (port/src/gevr_interp.c, docs/high-refresh.md):
tags, slot keys, the blend and the timeline, compiled and run natively."""
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
CC = shutil.which("gcc") or "gcc"
FLAGS = ["-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-I" + str(ROOT / "port/include")]

with tempfile.TemporaryDirectory(prefix="gevr-interp-") as temp:
    exe = Path(temp) / "interp.exe"
    subprocess.run([CC, *FLAGS, str(ROOT / "port/tests/interp_native.c"),
                    str(ROOT / "port/src/gevr_interp.c"), str(ROOT / "port/src/gevr_locomotion.c"),
                    "-o", str(exe), "-lm"], check=True)
    subprocess.run([str(exe)], check=True)
