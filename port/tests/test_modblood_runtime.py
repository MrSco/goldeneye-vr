"""Desktop run of a pack's blood with the Blood patch: one set of stains.

A campaign pack turns its blood on at mission_start (mod.effect.blood); the
Blood patch is on. On Dam, guards spawn in front of a rock wall and the
player shoots them (the hidden PC build, its own folder, as
test_packoptic_runtime). Checked:
- the pack's spray takes the hits, and its drops land as the Blood patch's
  splats (gevr_blood.c gevrBloodStamp), on walls and floors;
- a shot the pack sprays makes no Blood patch splats of its own;
- the splats draw in the pack's sheets: its splat sheet is pure green, so
  green shows on the wall behind the guards, where the Blood patch alone
  draws its own red splat.

Needs GEVR_PACKMESH_EXE (the PC game) and GEVR_GE_ROM, as the pack optic
test does.
"""
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import tempfile
import time
import zlib

from test_packoptic_runtime import sample_pixels

NAMES = ("spray", "stream", "splat", "ribbon", "mist", "pool", "drop")
GREEN = (0, 255, 0, 255)
CLEAR = (0, 0, 0, 0)


def png(rgba, width=1024, height=128):
    """A 1024 by 128 RGBA sheet of one colour."""
    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xffffffff)
    row = b"\0" + bytes(rgba) * width
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(row * height)) + chunk(b"IEND", b""))


def green_pixels(path):
    """The pack's splat sheet: strongly green, nothing else in Dam is."""
    def region(w, h):
        return range(0, w), range(0, h)
    return sum(g > 150 and r < 90 and b < 90 for b, g, r in sample_pixels(path, region))


def wait_for(log_path, pattern, deadline):
    while time.time() < deadline:
        if log_path.exists() and re.search(pattern, log_path.read_text(errors="replace")):
            return True
        time.sleep(0.25)
    return False


def main():
    exe = os.environ.get("GEVR_PACKMESH_EXE")
    rom = os.environ.get("GEVR_GE_ROM")
    if not (exe and rom):
        print("SKIP: set GEVR_PACKMESH_EXE and GEVR_GE_ROM for the desktop pack blood integration test")
        return
    exe = Path(exe).resolve(strict=True)
    rom = Path(rom).resolve(strict=True)

    with tempfile.TemporaryDirectory(prefix="gevr-modblood-") as temp:
        root = Path(temp)
        runner = root / exe.name
        shutil.copy2(exe, runner)
        for pattern in ("*.dll", "*.so*", "*.dylib", "gevr_*.rgba"):
            for dependency in exe.parent.glob(pattern):
                shutil.copy2(dependency, root / dependency.name)
        pack = root / "texture-packs/mods/blood-test"
        (pack / "scripts").mkdir(parents=True)
        effects = pack / "assets/effects"
        effects.mkdir(parents=True)
        (pack / "mod.json").write_text(json.dumps({
            "format": 1, "id": "blood-test", "title": "Blood Test", "by": "Tests",
            "version": "1.0.0", "api": 1, "kind": "campaign", "base": "ge", "coop": False,
        }), encoding="ascii")
        for name in NAMES:
            # Only the stains show: what flies is clear, so green is the splats
            (effects / f"blood-{name}.png").write_bytes(png(GREEN if name in ("splat", "pool") else CLEAR))
        (pack / "scripts/main.lua").write_text(
            'mod.on("mission_start", function() print("blood-test on", mod.effect.blood({ headBurst = 0 })) end)\n',
            encoding="ascii")
        (pack / "files.sha256").write_text("".join(
            f"{hashlib.sha256(file.read_bytes()).hexdigest()}  {file.relative_to(pack).as_posix()}\n"
            for file in sorted(pack.rglob("*")) if file.is_file()), encoding="ascii")
        (root / "goldeneye-vr.ini").write_text(
            "[VR]\nPlayMode=1\nXblaVisualsMode=0\nCampaign=0\nCampaignMod=blood-test\nBloodPatch=1\n",
            encoding="ascii")
        shutil.copyfile(rom, root / "ge.z64")
        # Past the intro (one Return: a second opens the pause watch), then fire
        # in bursts while the guards stand there. The Python side warps Bond
        # and spawns them once the pack's blood is on.
        clicks = "".join(f"{ms} click 90\n" for ms in range(16000, 30000, 350))
        (root / "input.txt").write_text(
            "1000 key Return 200\n14000 shot before\n" + clicks + "31500 shot after\n33000 quit\n", encoding="ascii")
        env = dict(os.environ)
        for key in ("GEVR_FRIENDS_URL", "GEVR_UPDATES_URL", "GEVR_REPORTS_URL"):
            env.setdefault(key, "http://127.0.0.1:9/")
        env.setdefault("GEVR_TEST_LOOPBACK", "1")
        log_path = root / "gevr.log"
        console = open(root / "console.txt", "wb")   # never a pipe: nobody reads it while the game runs
        proc = subprocess.Popen(
            [str(runner), "--no-launcher", "--boot-stage", "33", "--input-script", "input.txt", "--hidden", "--blood-probe"],
            cwd=root, env=env, stdout=console, stderr=subprocess.STDOUT)
        try:
            # A first run in a fresh folder spends about 40 s preparing the ROM
            on = wait_for(log_path, r"blood-test on true", time.time() + 150)
            if on:
                # Dam's start, facing the rock wall; three guards spawn between
                (root / "gevr_warp.txt").write_text("at 20167 60 16893 180\n", encoding="ascii")
                # the guards spawn ahead of where Bond stands: only once he's there
                # (both files read in one frame spawned them at the old spot)
                wait_for(log_path, r"warphook: ", time.time() + 20)
                (root / "gevr_cheat.txt").write_text("invincible infammo spawn3\n", encoding="ascii")
            proc.wait(timeout=240)
        finally:
            if proc.poll() is None:
                proc.kill()
                proc.wait()
            console.close()
        out = (root / "console.txt").read_bytes()
        log = log_path.read_text(errors="replace") if log_path.exists() else ""
        if evidence := os.environ.get("GEVR_BLOOD_EVIDENCE"):
            output = Path(evidence)
            output.mkdir(parents=True, exist_ok=True)
            (output / "gevr.log").write_text(log, encoding="utf-8")
            for image in (root / "shots").glob("*"):
                shutil.copy2(image, output / image.name)

        def lines(pattern):
            return [line for line in log.splitlines() if re.search(pattern, line)]

        tail = "\n".join(lines(r"mods?:|blood|input script:|cheat|warp")[-60:])
        assert on, ("the pack's blood never came on", tail, out[-2000:] if out else b"")
        assert proc.returncode == 0, (proc.returncode, tail)
        assert lines(r"mods: loaded 7 blood atlases"), tail
        sprays = lines(r"mods: blood spray at")
        landed = lines(r"mods: blood drop landed on a (wall|floor)")
        stamped = lines(r"blood: a pack's drop made a (wall|floor) splat in room \d+")
        own = lines(r"blood: a shot's spray made \d+ splats")
        assert sprays, ("no shot hit a guard", tail)
        assert landed and stamped, ("the pack's drops left no Blood patch splats", tail)
        assert not lines(r"blood: pulse part="), ("stock spurts ran alongside the pack", tail)
        assert not own, ("a shot the pack sprayed made Blood patch splats of its own too", own[:5])
        before, after = (green_pixels(root / "shots" / f"{name}.bmp") for name in ("before", "after"))
        assert before == 0 and after > 200, ("the splats don't draw in the pack's sheet", before, after)
        print(f"PASS: pack blood: {len(sprays)} sprays, {len(landed)} drops landed, {len(stamped)} Blood patch "
              f"splats in the pack's art ({after} green pixels), none of the Blood patch's own spray")


if __name__ == "__main__":
    main()
