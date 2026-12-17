"""Run python port/tests/test_rommeasure.py. Optional parity checks use
GEVR_GE_ROM, GEVR_HACK_DIR and GEVR_XENIAS_PATCH (zip or loose patch).
"""
import ctypes as ct
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import gevr_romhack as rh  # noqa: E402


def build(folder):
    lib = folder / ("measure.dll" if os.name == "nt" else "measure.so")
    subprocess.run([shutil.which("gcc") or "cc", "-std=c11", "-O2", "-Wall", "-Wextra",
                    "-Werror", "-shared", "-fPIC", "-Iport/include", "port/src/gevr_rommeasure.c",
                    "port/src/gevr_sha256.c", "-lz", "-o", str(lib)], cwd=ROOT, check=True)
    # MinGW's zlib DLL is on PATH alongside gcc.
    dll = ct.CDLL(str(lib), **({"winmode": 0} if os.name == "nt" else {}))
    measure = dll.gevrRomMeasure
    measure.argtypes = [ct.c_char_p, ct.c_size_t] * 4
    measure.restype = ct.c_int
    return dll, measure


def run(measure, base, target, cap=8192, error=None):
    out = ct.create_string_buffer(cap)
    why = ct.create_string_buffer(256)
    rc = measure(base, len(base), target, len(target), out, cap, why, len(why))
    if error:
        assert rc and not out.value and error in why.value.decode(), (rc, why.value, out.value)
        return
    assert not rc and not why.value, why.value
    return json.loads(b"{" + out.value + b"}")


def write(buf, off, *words):
    struct.pack_into(">%dI" % len(words), buf, off, *words)


def fixture():
    """Tiny synthetic tables in a zero-filled cartridge. No game assets required."""
    rom = bytearray(0xc00000)
    write(rom, 0, 0x80371240)
    data = bytearray(0x30000)
    write(data, 0x80049300 - rh.DATA_VRAM, 16, 0, 0xffff)
    for va in (0x8003de10, 0x8003a228):
        write(data, va - rh.DATA_VRAM, 1)
    packed = zlib.compress(data)[2:-4]
    rom[rh.DATA_ROM + 2:rh.DATA_ROM + 2 + len(packed)] = packed
    # One bank, instrument, sound and wave, plus one music track.
    for at in (0x3b4450, 0x2ebde0):
        write(rom, at, 0x42310001, 8, 0x10000, 0, 0, 24)
        write(rom, at + 36, 1, 44)
        write(rom, at + 52, 56, 0, 16)
    write(rom, 0x419790, 0x10000, 12, 4)
    write(rom, rh.GAME_ROM, 0x27bdfff0, 0x3c080200, 0x25091400, 0x01281023,
          0x3c0a002a, 0x254ad160)
    write(rom, rh.GAME_ROM + 0x8e18, 0x3c08002b, 0, 0, 0x25080000)
    write(rom, rh.GAME_ROM + 0x215c8, 0x2841002a, 0, 0x28410046)
    write(rom, rh.GAME_ROM + 0x11d50, 0x24010001)
    # Return the item number in the delay slot. Store both outfit values.
    write(rom, rh.GAME_ROM + 0x9b244, 0x03e00008, 0x24820000)
    write(rom, rh.GAME_ROM + 0x79d94, 0xafa00044, 0xafa00040)
    return bytes(rom)


def synthetic(measure):
    base = fixture()
    got = run(measure, base, base)
    assert got["numimages"] == got["numprops"] == got["numchrs"] == 1
    assert got["raw"][3][1] == got["raw"][4][1] == got["raw"][6][1] == 16
    run(measure, base, base, cap=8, error="buffer")
    run(measure, base, base[:64], error="cartridge")
    for at, value, error in [(rh.DATA_ROM + 2, 0xffffffff, "compressed"),
                             (0x3b4454, 0xfffffffc, "audio"),
                             (0x419794, 0xffffffff, "audio"),
                             (rh.GAME_ROM + 0x9b244, 0x1000ffff, "held prop")]:
        hack = bytearray(base)
        write(hack, at, value)
        run(measure, base, bytes(hack), error=error)
    hack = bytearray(base)
    write(hack, rh.GAME_ROM + 0x9b248, 0x24820001)
    assert run(measure, base, bytes(hack))["heldprops"] == list(range(1, 33))
    print("PASS synthetic tables, delay slots and malformed inputs")


def parity(measure):
    if not os.environ.get("GEVR_GE_ROM"):
        print("SKIP real ROM comparisons (set GEVR_GE_ROM)")
        return
    path = Path(os.environ["GEVR_GE_ROM"])
    base = rh.normalise_rom_order(path.read_bytes())[0]

    def compare(label, hack):
        expected = rh.derive_layout(base, hack, rh.audit_rom_bytes(base, hack))[1]
        got = run(measure, base, hack)
        assert got == expected, (label, got, expected)
        print("PASS", label)

    compare("retail", base)
    patch = os.environ.get("GEVR_XENIAS_PATCH")
    if patch:
        payload, name = rh.read_patch(patch, base)
        compare("Enemy Xenias", rh.apply_patch_bytes(base, payload, name)[0])
    folder = Path(os.environ.get("GEVR_HACK_DIR", path.parent))
    for name in ("goldfinger64", "mario", "mirror", "tnd64"):
        rom = folder / (name + ".z64")
        if rom.is_file():
            compare(name, rh.normalise_rom_order(rom.read_bytes())[0])


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as temp:
        dll, fn = build(Path(temp))
        try:
            synthetic(fn)
            parity(fn)
        finally:
            if os.name == "nt":
                import _ctypes
                _ctypes.FreeLibrary(dll._handle)
