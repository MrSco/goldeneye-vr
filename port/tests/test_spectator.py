"""Native unit tests for watching a match (port/src/gevr_spectator.c, docs/spectator.md)."""
from pathlib import Path
import shutil, subprocess, tempfile

root = Path(__file__).resolve().parents[2]
with tempfile.TemporaryDirectory(prefix="gevr-spectator-") as temp:
    exe = Path(temp) / "spectator_native.exe"
    cc = shutil.which("gcc") or "gcc"
    subprocess.run(
        [
            cc,
            "-std=gnu11",
            "-O1",
            "-Wall",
            "-Werror",
            "-D_LANGUAGE_C=1",
            "-fno-builtin",
            "-Iinclude",
            "-Iinclude/PR",
            "-Iport/include",
            "-Iport/src",
            "-Iport/src/net",
            "port/src/gevr_spectator.c",
            "port/tests/spectator_native.c",
            "-lm",
            "-o",
            str(exe),
        ],
        cwd=root,
        check=True,
    )
    subprocess.run([str(exe)], cwd=root, check=True)
