"""A "rom" mod pack in the real game (docs/rom-hack-converter.md): Enemy Xenias.

tools/gevr_romhack.py convert makes the pack from the hack's patch; it is
installed as the Mods page leaves one (texture-packs/mods/<id>/) and chosen
as the campaign (CampaignMod=). The PC game then builds the cartridge from
ge.z64 and the patch, binds it by the pack's layout, and plays Dam for ten
seconds. The log must show the cartridge built and bound, the pack playing,
and no fallback to GoldenEye; then a pack whose patch was changed after
install must fall back with the launcher's note.

GEVR_PC_EXE_DIR names the PC build folder, GEVR_GE_ROM the USA ROM,
GEVR_XENIAS_PATCH the hack (its .xdelta or n64vault's zip). Windows only.
The patched cartridge exists only in the game's memory.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import gevr_romhack as rh  # noqa: E402


def play(root, exe):
    (root / "input.txt").write_text("10000 quit\n")
    result = subprocess.run([str(root / exe.name), "--no-launcher", "--boot-stage", "33", "--input-script",
                             "input.txt"], cwd=root, timeout=120, capture_output=True, text=True, errors="replace")
    log = (root / "gevr.log").read_text(errors="replace") if (root / "gevr.log").exists() else ""
    return result, log


def main():
    exe_dir, rom, patch = (os.environ.get(v) for v in ("GEVR_PC_EXE_DIR", "GEVR_GE_ROM", "GEVR_XENIAS_PATCH"))
    if not (exe_dir and rom and patch) or os.name != "nt":
        print("SKIP: set GEVR_PC_EXE_DIR, GEVR_GE_ROM and GEVR_XENIAS_PATCH (Windows) to play a rom pack")
        return
    exe = Path(exe_dir) / "GoldenEyeVR.exe"
    base, _ = rh.normalise_rom_order(Path(rom).read_bytes())
    data, name = rh.read_patch(patch)
    files, rep = rh.build_pack(base, data, name, {"id": "enemy-xenias", "title": "Enemy Xenias",
                                                  "by": "Johnny Thunder", "version": "1.0"})
    assert rep["tier"] == "Full", rep["tier"]
    with tempfile.TemporaryDirectory(prefix="gevr-rompack-") as temp:
        root = Path(temp)
        # the game changes directory to the executable's: a copy, with its libraries, in the run folder
        shutil.copy2(exe, root / exe.name)
        for pattern in ("*.dll", "gevr_*.rgba"):
            for dependency in exe.parent.glob(pattern):
                shutil.copy2(dependency, root / dependency.name)
        pack = root / "texture-packs/mods/enemy-xenias"
        for path, body in files.items():
            (pack / path).parent.mkdir(parents=True, exist_ok=True)
            (pack / path).write_bytes(body)
        (root / "goldeneye-vr.ini").write_text("[VR]\nPlayMode=1\nCampaign=0\nCampaignMod=enemy-xenias\n")
        shutil.copyfile(rom, root / "ge.z64")

        result, log = play(root, exe)
        assert result.returncode == 0, (result.returncode, result.stderr[-2000:], log[-4000:])
        lines = "\n".join(l for l in log.splitlines() if re.search(r"\bmods?:|\brom:|did not", l))
        for pattern in (r"mods: playing enemy-xenias 1\.0 by Johnny Thunder",
                        r"mods: built enemy-xenias's cartridge \(16777216 bytes\) from rom/patch\.xdelta",
                        r"rom: rom images 2698, bank \d+ bytes", r"rom: rom characters 80", r"rom: rom props 340",
                        r"rom: Enemy Xenias ready \(16777216 bytes\)"):
            assert re.search(pattern, log), (pattern, lines)
        assert "did not start" not in log and "did not bind" not in log, lines
        assert not (root / "gevr_campaign_failed.txt").exists(), (root / "gevr_campaign_failed.txt").read_text()
        print("Enemy Xenias played Dam from its pack:\n" + lines)

        # a patch changed after install: GoldenEye starts, and the launcher says why
        (pack / "rom/patch.xdelta").write_bytes(data[:-16] + bytes(16))
        result, log = play(root, exe)
        assert result.returncode == 0, (result.returncode, result.stderr[-2000:], log[-4000:])
        note = (root / "gevr_campaign_failed.txt").read_text() if (root / "gevr_campaign_failed.txt").exists() else ""
        assert note.startswith("Enemy Xenias did not start: ") and note.endswith("GoldenEye started instead."), note
        assert re.search(r"rom: loaded ge\.z64", log), log[-3000:]
        print("A changed patch: " + note)
    print("PASS: a converted rom pack (Enemy Xenias) builds its cartridge from ge.z64, binds by its layout and "
          "plays; a changed patch falls back to GoldenEye with the launcher's note")


if __name__ == "__main__":
    main()
