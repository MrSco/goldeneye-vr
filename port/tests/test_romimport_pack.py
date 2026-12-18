# gevr_run_tests: hosts on the game's port
"""Check the game's picker with real patches, normalized cartridges and ZIPs."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import zipfile
import test_romcampaign

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
import gevr_romhack as rh


def main(play=False):
    if not all(os.getenv(k) for k in ("GEVR_GE_ROM", "GEVR_XENIAS_PATCH")):
        print("SKIP: needs GoldenEye and Enemy Xenias")
        return
    exe = test_romcampaign.build("port/tests/romimport_pack_native.c",
        extra=("port/src/gevr_modpack.c", "port/src/gevr_sha256.c", "port/src/gevr_patch.c",
               "port/vr/miniz/miniz.c", "port/tests/rompack_stubs.c", "port/src/gevr_romhack.c",
               "port/src/gevr_rommeasure.c"), defines=("GEVR_TEST_ROMPACK=1",))
    with tempfile.TemporaryDirectory() as td:
        root = Path(td)
        def run(name, ok=True):
            result = subprocess.run([exe, name], cwd=root, capture_output=True, text=True)
            print(name, result.stdout.strip(), result.stderr.strip())
            assert result.returncode == (0 if ok else 1), result

        base, _ = rh.normalise_rom_order(Path(os.environ["GEVR_GE_ROM"]).read_bytes())
        patch, name = rh.read_patch(os.environ["GEVR_XENIAS_PATCH"])
        target, _, _ = rh.apply_patch_bytes(base, patch, label=name)
        (root / "patch.xdelta").write_bytes(patch)
        run("patch.xdelta", False)
        (root / "ge.z64").write_bytes(base)
        run("ge.z64", False)
        run("patch.xdelta")
        folder = root / "$S/texture-packs/mods" / ("rom-" + hashlib.sha256(target).hexdigest()[:28])
        hashes = (folder / "files.sha256").read_bytes()
        assert rh.apply_patch_bytes(base, (folder / "rom/patch.bps").read_bytes(), label="patch.bps")[0] == target
        (root / "different-name.z64").write_bytes(target)
        run("different-name.z64")
        assert (folder / "local-title.txt").read_text() == "different-name"
        assert (folder / "files.sha256").read_bytes() == hashes
        with zipfile.ZipFile(root / "one.zip", "w") as z:
            z.writestr("nested/hack.xdelta", patch)
        run("one.zip")
        assert (folder / "files.sha256").read_bytes() == hashes
        with zipfile.ZipFile(root / "two.zip", "w") as z:
            z.writestr("a.ips", patch)
            z.writestr("b.ips", patch)
        run("two.zip", False)
        with zipfile.ZipFile(root / "pack.zip", "w") as z:
            for p in folder.rglob("*"):
                if p.is_file() and p.name != "local-title.txt":
                    z.write(p, p.relative_to(folder))
        run("pack.zip")
        assert (folder / "files.sha256").read_bytes() == hashes
        assert json.loads((folder / "mod.json").read_text())["kind"] == "rom"
        assert (root / "ge.z64").read_bytes() == base
        if not play:
            def check_builtin(var, staged):
                if not os.getenv(var):
                    return
                rom, _ = rh.normalise_rom_order(Path(os.environ[var]).read_bytes())
                (root / "legacy.z64").write_bytes(rom)
                run("legacy.z64")
                assert (root / staged).read_bytes() == rom
                (root / staged).unlink()
                download = os.getenv(var.replace("_ROM", "_PATCH"))
                if download:
                    payload, filename = rh.read_patch(download, base)
                    (root / "legacy.patch").write_bytes(payload)
                    run("legacy.patch")
                    assert (root / staged).read_bytes() == rom, filename
                    (root / staged).unlink()
            check_builtin("GEVR_GF64_ROM", "picked-goldfinger.z64")
            check_builtin("GEVR_TND64_ROM", "picked-tnd.z64")
            check_builtin("GEVR_MARIO_ROM", "picked-mario.z64")
            check_builtin("GEVR_MIRROR_ROM", "picked-mirror.z64")
            if os.getenv("GEVR_MIRRORMULTI_PATCH"):
                payload, filename = rh.read_patch(os.environ["GEVR_MIRRORMULTI_PATCH"], base)
                (root / "multi.xdelta").write_bytes(payload)
                run("multi.xdelta")
        if play:
            subprocess.run([sys.executable, str(test_romcampaign.ROOT / "tools/gevr_coop_playtest.py"),
                            os.environ["GEVR_PC_EXE_DIR"], "--rom", str(root / "ge.z64"),
                            "--rom-pack", str(folder), "--scenario", "probe"], check=True)
    shutil.rmtree(exe.parent)


if __name__ == "__main__":
    main()
