"""Tests for tools/gevr_romhack.py `audit`.

Unit tests (byte-order normalisation, BPS/IPS appliers, MIPS decoder,
g_Layouts parser, Unsupported-base rejection) run without any ROM files.

Real-ROM checks follow the env-var pattern of port/tests/test_romcampaign.py
and print SKIP when the player's ROMs are not supplied:
  GEVR_GE_ROM       retail GoldenEye 007 (USA / NGEE) .z64
  GEVR_HACK_DIR     folder with mirror.z64, goldfinger64.z64, tnd64.z64, mario.z64
                    (or set GEVR_MIRROR_ROM / GEVR_GF64_ROM / GEVR_TND64_ROM / GEVR_MARIO_ROM)
  GEVR_XENIAS_PATCH path to GoldenEye Enemy Xenias.xdelta, zip, or patched .z64
"""

import json
import os
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import gevr_romhack as rh  # noqa: E402


# --------------------------------------------------------------- BPS builder

def _bps_varint(n):
    out = bytearray()
    while True:
        x = n & 0x7F
        n >>= 7
        if n == 0:
            out.append(0x80 | x)
            return bytes(out)
        out.append(x)
        n -= 1


def _build_bps(source, target, actions):
    """Build a valid BPS1 patch for testing apply_bps."""
    body = bytearray(b"BPS1")
    body += _bps_varint(len(source))
    body += _bps_varint(len(target))
    body += _bps_varint(0)  # empty metadata
    for kind, arg in actions:
        if kind == "source_read":
            body += _bps_varint(((arg - 1) << 2) | 0)
        elif kind == "target_read":
            body += _bps_varint(((len(arg) - 1) << 2) | 1)
            body += arg
        elif kind == "source_copy":
            length, rel = arg
            body += _bps_varint(((length - 1) << 2) | 2)
            body += _bps_varint((abs(rel) << 1) | (1 if rel < 0 else 0))
        elif kind == "target_copy":
            length, rel = arg
            body += _bps_varint(((length - 1) << 2) | 3)
            body += _bps_varint((abs(rel) << 1) | (1 if rel < 0 else 0))
    body += struct.pack("<II", zlib.crc32(source) & 0xFFFFFFFF, zlib.crc32(target) & 0xFFFFFFFF)
    body += struct.pack("<I", zlib.crc32(body) & 0xFFFFFFFF)
    return bytes(body)


# ---------------------------------------------------------------- unit tests

def test_byte_order():
    z64 = rh.Z64_MAGIC + bytes(range(256)) * 16
    assert len(z64) >= 0x1000
    for order in ("z64", "v64", "n64"):
        converted = rh.to_rom_order(z64, order)
        back, detected = rh.normalise_rom_order(converted)
        assert detected == order, (order, detected)
        assert back == z64
    try:
        rh.normalise_rom_order(b"NOT_A_ROM" * 600)
        assert False, "expected ValueError for bad magic"
    except ValueError:
        pass
    print("PASS: byte-order normalisation (.z64/.v64/.n64)")


def test_ips_applier():
    src = b"ABCDEFGHIJKLMNOP"
    # Patch offset 2 with "xy", RLE offset 6 with 4 x 'Z', append at 16 with "!!"
    patch = (
        b"PATCH"
        + (2).to_bytes(3, "big") + (2).to_bytes(2, "big") + b"xy"
        + (6).to_bytes(3, "big") + (0).to_bytes(2, "big") + (4).to_bytes(2, "big") + b"Z"
        + (16).to_bytes(3, "big") + (2).to_bytes(2, "big") + b"!!"
        + b"EOF"
    )
    out = rh.apply_ips(src, patch)
    assert out == b"ABxyEFZZZZKLMNOP!!", out
    # Lunar IPS truncation extension
    patch_trunc = patch + (10).to_bytes(3, "big")
    assert rh.apply_ips(src, patch_trunc) == b"ABxyEFZZZZ"
    print("PASS: IPS applier (data, RLE, grow, truncation)")


def test_bps_applier():
    src = b"0123456789ABCDEF"
    # Build target: SourceRead(4)="0123", TargetRead("XX"), SourceCopy(4, rel=+10)="ABCD", TargetCopy(6, rel=-2)="CDCDCD"
    target = b"0123XXABCDCDCDCD"
    patch = _build_bps(src, target, [
        ("source_read", 4),
        ("target_read", b"XX"),
        ("source_copy", (4, 10)),
        ("target_copy", (6, 8)),  # dst_rel starts at 0; +8 points at "CD" inside out[8:10]
    ])
    out = rh.apply_bps(src, patch)
    assert out == target, (out, target)
    # Corrupted CRC32 must fail
    bad = patch[:-1] + bytes([patch[-1] ^ 0xFF])
    try:
        rh.apply_bps(src, bad)
        assert False, "expected ValueError on bad BPS CRC32"
    except ValueError:
        pass
    print("PASS: BPS applier (all 4 commands, overlapping TargetCopy, CRC32 check)")


def test_mips_decode():
    assert rh.decode_mips(0x3C0F008F, 0x7F0CBCBC) == "lui $t7, 0x008F"
    assert rh.decode_mips(0x25EF7DF0, 0x7F0CBCC0) == "addiu $t7, $t7, 0x7DF0"
    assert rh.decode_mips(0x35EF3B94, 0x7F0CBCC0) == "ori $t7, $t7, 0x3B94"
    assert rh.decode_mips(0x2C411000, 0x7F076E48) == "sltiu $at, $v0, 0x1000"
    assert rh.decode_mips(0x0C017094, 0x7F0360A0) == "jal 0x7005C250"
    assert rh.decode_mips(0x08017154, 0x7F082AE8) == "j 0x7005C550"
    print("PASS: MIPS decoder (lui, addiu, ori, sltiu, j, jal)")


def test_parse_g_layouts_and_unsupported():
    layouts = rh.parse_g_layouts()
    assert set(layouts.keys()) >= {"ge", "gf64", "tnd64", "mirror", "mario"}, layouts.keys()
    assert layouts["ge"]["imagesrom"] == 0x8F7DF0
    assert layouts["mirror"]["imagesrom"] == 0x8EDA20
    assert layouts["mirror"]["raw"][2][0] == 0x3B4440
    assert layouts["mario"]["mpchars"] == 0x80028490

    # Non-USA base ROM must be classified as Unsupported
    fake_pal = bytearray(rh.RETAIL_SIZE)
    fake_pal[0:4] = rh.Z64_MAGIC
    fake_pal[0x20:0x29] = b"GOLDENEYE"
    fake_pal[0x3B:0x3F] = b"NGEP"  # PAL, not NGEE
    rep = rh.audit_rom_bytes(bytes(fake_pal), bytes(fake_pal), name="fake_pal.z64")
    assert rep["tier"] == "Unsupported", rep["tier"]
    print("PASS: g_Layouts parser and Unsupported tier check")


# ----------------------------------------------------------- real-ROM checks

def _find_hack(env_name, filename):
    direct = os.environ.get(env_name)
    if direct and Path(direct).is_file():
        return Path(direct)
    hdir = os.environ.get("GEVR_HACK_DIR")
    if hdir:
        cand = Path(hdir) / filename
        if cand.is_file():
            return cand
    return None


def _run_cli_json(base_path, target_path):
    out = subprocess.check_output(
        [sys.executable, str(ROOT / "tools" / "gevr_romhack.py"),
         "audit", str(base_path), str(target_path), "--json"],
        text=True,
    )
    return json.loads(out)


def _check_relocations_match_layout(rep, layout_row, label):
    relocs = rep["relocations"]
    checked = 0
    for i in range(8):
        key = "raw[%d].rom" % i
        if key in relocs:
            got = relocs[key]["new_int"]
            want = layout_row["raw"][i][0]
            assert got == want, "%s %s: got 0x%X, want 0x%X" % (label, key, got, want)
            checked += 1
    for field in ("imagesrom", "globalimages", "rarelogo", "animdata", "chrs", "props",
                  "explosions", "hats", "animtable1", "animtable2", "memstrings", "mpchars"):
        if field in relocs and layout_row.get(field):
            got = relocs[field]["new_int"]
            want = layout_row[field]
            assert got == want, "%s %s: got 0x%X, want 0x%X" % (label, field, got, want)
            checked += 1
    assert checked > 0, "%s: no relocations checked" % label
    return checked


def test_real_roms():
    base_env = os.environ.get("GEVR_GE_ROM")
    if not base_env or not Path(base_env).is_file():
        print("SKIP: set GEVR_GE_ROM to retail GoldenEye 007 (USA) .z64 to run real-ROM audit checks")
        return
    base_path = Path(base_env)
    layouts = rh.parse_g_layouts()

    # 1. Mirror Mode: derived relocations must match mirror row's bank addresses in g_Layouts
    mirror_path = _find_hack("GEVR_MIRROR_ROM", "mirror.z64")
    if mirror_path:
        rep = _run_cli_json(base_path, mirror_path)
        assert rep["target"]["crc"] == "94bd9a934f821ac8"
        assert rep["tier"] == "Playable", rep["tier"]
        checked = _check_relocations_match_layout(rep, layouts["mirror"], "mirror")
        # All 8 raw banks + imagesrom + globalimages + rarelogo = 11 layout fields
        assert checked == 11, "expected 11 Mirror bank relocations matched, got %d" % checked
        assert rep["counts"]["hook"] == 0
        assert rep["counts"]["unknown"] == 2, rep["counts"]
        # Verify .v64 byte-swapped input produces identical classification
        with tempfile.TemporaryDirectory(prefix="gevr-audit-v64-") as td:
            v64_path = Path(td) / "mirror.v64"
            v64_path.write_bytes(rh.to_rom_order(mirror_path.read_bytes(), "v64"))
            rep_v64 = _run_cli_json(base_path, v64_path)
            assert rep_v64["target_order"] == "v64"
            assert rep_v64["counts"] == rep["counts"]
            assert rep_v64["relocations"] == rep["relocations"]
        print("PASS: mirror.z64 audit (11/11 g_Layouts bank relocations match, .v64 order verified)")
    else:
        print("SKIP: set GEVR_MIRROR_ROM or GEVR_HACK_DIR for mirror.z64 relocation check")

    # 2. Enemy Xenias: 24+ known, 14 relocations, <=1 unknown (actually 0 -> Full)
    xenias_env = os.environ.get("GEVR_XENIAS_PATCH") or os.environ.get("GEVR_XENIAS_ROM")
    if xenias_env and Path(xenias_env).is_file():
        rep = _run_cli_json(base_path, Path(xenias_env))
        c = rep["counts"]
        assert rep["target"]["size"] == 0x1000000
        assert rep["target"]["crc"] == "e44e29915dc652fb"
        assert c["known_patch"] >= 24, c
        assert c["relocation"] == 14, c
        assert c["unknown"] <= 1, c
        assert c["hook"] == 0, c
        assert rep["tier"] == "Full", rep["tier"]
        assert rep["relocations"]["raw[2].rom"]["new_int"] == 0x40CE70
        assert rep["relocations"]["raw[3].rom"]["new_int"] == 0x411210
        assert rep["relocations"]["raw[4].rom"]["new_int"] == 0x4721B0
        assert rep["relocations"]["imagesrom"]["new_int"] == 0x963B94
        print("PASS: Enemy Xenias audit (tier=%s, known=%d, relocations=%d, unknown=%d)" % (
            rep["tier"], c["known_patch"], c["relocation"], c["unknown"]
        ))
    else:
        print("SKIP: set GEVR_XENIAS_PATCH to GoldenEye Enemy Xenias.xdelta/.zip/.z64 for Enemy Xenias check")

    # 3. Optional extra checks for Goldfinger 64, Tomorrow Never Dies 64, Mario Characters
    for env_name, fname, tag, min_fields in (
        ("GEVR_GF64_ROM", "goldfinger64.z64", "gf64", 12),
        ("GEVR_TND64_ROM", "tnd64.z64", "tnd64", 14),
        ("GEVR_MARIO_ROM", "mario.z64", "mario", 20),
    ):
        p = _find_hack(env_name, fname)
        if p:
            rep = _run_cli_json(base_path, p)
            checked = _check_relocations_match_layout(rep, layouts[tag], tag)
            assert checked >= min_fields, "%s: matched %d < %d fields" % (tag, checked, min_fields)
            print("PASS: %s audit (tier=%s, %d g_Layouts relocations match, known=%d, unk=%d)" % (
                fname, rep["tier"], checked, rep["counts"]["known_patch"], rep["counts"]["unknown"]
            ))


def main():
    test_byte_order()
    test_ips_applier()
    test_bps_applier()
    test_mips_decode()
    test_parse_g_layouts_and_unsupported()
    test_real_roms()


if __name__ == "__main__":
    main()
