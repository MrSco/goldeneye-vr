# gevr_run_tests: hosts on the game's port
"""Check the game's picker with real patches, normalized cartridges and ZIPs."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import struct
import zlib
import subprocess
import sys
import tempfile
import zipfile
import test_romcampaign

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
import gevr_romhack as rh


def rar4(files):
    """Generate stored RAR members without distributing any game data."""
    def header(kind, flags, body):
        data = struct.pack("<BHH", kind, flags, 7 + len(body)) + body
        return struct.pack("<H", zlib.crc32(data) & 65535) + data
    out = b"Rar!\x1a\x07\x00" + header(0x73, 0, bytes(6))
    for name, data in files:
        body = struct.pack("<IIBIIBBHI", len(data), len(data), 2, zlib.crc32(data),
                           0, 20, 0x30, len(name), 32)
        out += header(0x74, 0x8000, body + name.encode()) + data
    return out + header(0x7b, 0, b"")


def rar5(files):
    def vint(n):
        return bytes([n]) if n < 128 else bytes([128 | (n & 127)]) + vint(n >> 7)
    def header(body):
        block = vint(len(body)) + body
        return struct.pack("<I", zlib.crc32(block)) + block
    out = b"Rar!\x1a\x07\x01\x00" + header(bytes([1, 0, 0]))
    for name, data in files:
        size = vint(len(data))
        out += header(bytes([2, 2]) + size + bytes([4]) + size + vint(0o100644) +
                      struct.pack("<I", zlib.crc32(data)) + bytes([0, 1]) + vint(len(name)) + name.encode())
        out += data
    return out + header(bytes([5, 0, 0]))


def main(play=False):
    if not all(os.getenv(k) for k in ("GEVR_GE_ROM", "GEVR_XENIAS_PATCH")):
        print("SKIP: needs GoldenEye and Enemy Xenias")
        return
    # Optional native archive library for this standalone gcc fixture.
    archive_flags = []
    deps = Path(os.getenv("GEVR_PC_BUILD", ".")) / "_deps"
    archive = deps / "libarchive-build/libarchive/libarchive.a"
    lzma = deps / "xz-build/liblzma.a"
    if archive.is_file() and lzma.is_file() and not os.getenv("GEVR_TEST_ARCHIVE_LIB"):
        os.environ["GEVR_TEST_ARCHIVE_INCLUDE"] = str(deps / "libarchive-src/libarchive")
        os.environ["GEVR_TEST_ARCHIVE_LIB"] = str(archive)
        os.environ["GEVR_TEST_LZMA_LIB"] = str(lzma)
    if os.getenv("GEVR_TEST_ARCHIVE_LIB"):
        archive_flags = ["-DLIBARCHIVE_STATIC", "-I" + os.environ["GEVR_TEST_ARCHIVE_INCLUDE"], os.environ["GEVR_TEST_ARCHIVE_LIB"]]
        if os.getenv("GEVR_TEST_LZMA_LIB"):
            archive_flags.append(os.environ["GEVR_TEST_LZMA_LIB"])
        if os.name == "nt":
            archive_flags.extend(["-lbcrypt", "-lmsvcrt-os"])
    exe = test_romcampaign.build("port/tests/romimport_pack_native.c",
        extra=("port/src/gevr_modpack.c", "port/src/gevr_sha256.c", "port/src/gevr_patch.c",
               "port/vr/miniz/miniz.c", "port/tests/rompack_stubs.c", "port/src/gevr_romhack.c",
               "port/src/gevr_rommeasure.c"), defines=("GEVR_TEST_ROMPACK=1",), archive_flags=archive_flags)
    with tempfile.TemporaryDirectory() as td:
        root = Path(td)
        def run(name, ok=True, choice=None):
            result = subprocess.run([exe, name] + ([] if choice is None else [str(choice)]), cwd=root, capture_output=True, text=True)
            print(name, result.stdout.strip(), result.stderr.strip())
            assert result.returncode == (0 if ok else 1), result
            return result.stdout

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
        files = [("README.txt", b"ignore"), ("A/game.ips", b"bad"), ("B/game.ips", patch)]
        with zipfile.ZipFile(root / "two.zip", "w") as z:
            for member, data in files:
                z.writestr(member, data)
        archives = ["two.zip"]
        if archive_flags:
            (root / "two.rar").write_bytes(rar4(files))
            (root / "single.rar").write_bytes(rar4(files[2:]))
            run("single.rar")
            archives.append("two.rar")
            (root / "five.rar").write_bytes(rar5(files))
            archives.append("five.rar")
            seven = os.getenv("GEVR_TEST_7Z") or shutil.which("7z")
            if not seven and os.name == "nt":
                bundled = Path(os.environ["ProgramFiles"]) / "7-Zip/7z.exe"
                if bundled.is_file():
                    seven = str(bundled)
            if seven:
                for member, data in files:
                    (root / member).parent.mkdir(exist_ok=True)
                    (root / member).write_bytes(data)
                subprocess.run([seven, "a", "-t7z", "-m0=lzma2", "two.7z",
                                *[f for f, _ in files]], cwd=root, check=True)
                archives.append("two.7z")
        for archive in archives:
            names = run(archive, False).replace(chr(92), "/").splitlines()
            assert "A/game.ips" in names and "B/game.ips" in names and "README.txt" not in names, names
            run(archive, False, 99)
            run(archive, False, names.index("A/game.ips"))
            run(archive, True, names.index("B/game.ips"))
            assert (folder / "files.sha256").read_bytes() == hashes
            assert (folder / "local-title.txt").read_text() == "game"
        for name, data in [("bad.rar", b"Rar!bad"), ("bad.7z", bytes.fromhex("377abcaf0102"))]:
            (root / name).write_bytes(data)
            run(name, False)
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
