"""Unit tests for floating remote VR arms (#423): gestures, selection, cuff, rig arm hiding."""
from pathlib import Path
import subprocess
import tempfile
from gevr_testcc import sanitize

ROOT = Path(__file__).resolve().parents[2]

if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="gevr-remote-arms-") as temp:
        binary = Path(temp) / "remote_arms"
        flags = [
            "-std=c11", "-D_XOPEN_SOURCE=700", "-fms-extensions", "-include", "stddef.h",
            "-Wno-builtin-declaration-mismatch", "-g", "-O1",
            *sanitize("-fsanitize=address,undefined"), "-fno-omit-frame-pointer",
            "-DGEVR=1", "-DPLATFORM_64BIT=1", "-D_LANGUAGE_C=1", "-DVERSION_US=1",
            "-DGEVR_REMOTE_ARMS_LOGIC_ONLY=1",
        ]
        for inc in (".", "port/include", "include", "src", "src/game", "port/src", "port/src/net"):
            flags.append("-I" + str(ROOT / inc))
        sources = [
            ROOT / "port/tests/remote_arms_native.c",
            ROOT / "port/src/gevr_remote_arms.c",
            ROOT / "port/src/gevr_avatar_math.c",
        ]
        subprocess.run(["gcc", *flags, *map(str, sources), "-lm", "-o", str(binary)], check=True)
        subprocess.run([str(binary)], check=True)
