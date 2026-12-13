"""Compile the achievement rules (port/src/gevr_achievements.c) and run their checks
(port/tests/achievements_native.c): the list, the campaign, multiplayer, the ini and
its merge, the toasts. docs/achievements.md."""
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parent))
from gevr_testcc import sanitize  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]

with tempfile.TemporaryDirectory(prefix="gevr-achievements-") as temp:
    exe = Path(temp) / "achievements.exe"
    subprocess.run([shutil.which("gcc") or "gcc", "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
                    "-D_POSIX_C_SOURCE=200809L", *sanitize("-fsanitize=address,undefined"),
                    "-I" + str(ROOT / "port/include"),
                    str(ROOT / "port/tests/achievements_native.c"), str(ROOT / "port/src/gevr_achievements.c"),
                    str(ROOT / "port/src/gevr_achievements_card.c"),
                    "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)

    # the Achievements page at the in-game panel's size (port/vr/gevr_achievements_ui.h)
    ui = Path(temp) / "achievements_ui.exe"
    objs = []
    for c in ("gevr_achievements.c", "gevr_achievements_card.c"):
        objs.append(str(Path(temp) / (c + ".o")))
        subprocess.run([shutil.which("gcc") or "gcc", "-std=c11", "-O1", "-Iport/include", "-c", "port/src/" + c,
                        "-o", objs[-1]], cwd=ROOT, check=True)
    subprocess.run([shutil.which("g++") or "g++", "-std=c++17", "-O1", "-Iport/vr", "-Iport/include",
                    "port/tests/achievements_ui_native.cpp", *objs,
                    *["port/vr/imgui/" + s for s in ("imgui.cpp", "imgui_draw.cpp", "imgui_tables.cpp", "imgui_widgets.cpp")],
                    "-o", str(ui)], cwd=ROOT, check=True)
    subprocess.run([str(ui)], cwd=ROOT, check=True)
