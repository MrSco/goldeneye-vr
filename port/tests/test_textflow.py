"""Run the top message's hanging-indent wrap (#392) over the cartridge's dialogue at many widths."""
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
with tempfile.TemporaryDirectory(prefix="gevr-textflow-") as temp:
    exe = Path(temp) / "textflow"
    subprocess.run([shutil.which("gcc") or "gcc", "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-fstack-protector-all",
                    "-I" + str(ROOT / "src/game"),
                    str(ROOT / "port/tests/textflow_native.c"), str(ROOT / "src/game/gevr_textflow.c"),
                    "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
