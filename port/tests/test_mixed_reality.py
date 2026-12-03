"""Native unit tests for Mixed Reality mode (port/vr/vr_mr.cpp)."""
from pathlib import Path
import shutil, subprocess, tempfile

root = Path(__file__).resolve().parents[2]
with tempfile.TemporaryDirectory(prefix="gevr-mr-") as temp:
    exe = Path(temp) / "mixed_reality_native.exe"
    cxx = shutil.which("g++") or "g++"
    subprocess.run(
        [
            cxx,
            "-std=c++17",
            "-O1",
            "-Wall",
            "-Wextra",
            "-DGEVR_MR_NO_GL=1",
            "-Iport/vr",
            "-Iport/include",
            "port/vr/vr_mr.cpp",
            "port/tests/mixed_reality_native.cpp",
            "-o",
            str(exe),
        ],
        cwd=root,
        check=True,
    )
    subprocess.run([str(exe)], cwd=root, check=True)
