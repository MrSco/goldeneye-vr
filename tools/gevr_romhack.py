#!/usr/bin/env python3
"""
Audit N64 GoldenEye 007 (USA) ROM hacks for GoldenEye VR.

Compares a patched ROM (or a patch applied to the retail USA ROM) against the
retail GoldenEye 007 (USA / NGEE, 12 MiB) cartridge, decodes every changed
32-bit word in the boot and game code segments, and classifies each change as:

  (a) known_patch  - matches a known community patch (GoldenEye Editor set,
                     Expansion Pak loader, Carnivorous' Footsteps, Goldfinger
                     head pools)
  (b) relocation   - lui+lo16 pair whose retail value pointed at a known bank
                     or table from g_Layouts[0] (or a PTR_ANIM_* offset)
  (c) hook         - j/jal targeting code outside retail's boot/game ranges
  (d) unknown      - anything else

Usage
-----
    python tools/gevr_romhack.py audit <base.z64> <patch_or_rom> [--json]
    python tools/gevr_romhack.py audit <base.z64> --batch <dir> [--json]
    python tools/gevr_romhack.py convert <base.z64> <patch_or_zip> -o <pack.zip>

audit reads the supplied ROMs/patches in memory and writes nothing unless -o
is given. convert writes a "rom" mod pack: the patch and the layout the game
plays it by, never a ROM.
"""

import argparse
import hashlib
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import zipfile
import zlib
from collections import defaultdict
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parent

# Reuse VCDIFF applier from tools/gex/vcdiff_apply.py
sys.path.insert(0, str(HERE / "gex"))
import vcdiff_apply  # noqa: E402


# ------------------------------------------------------------------ constants

Z64_MAGIC = b"\x80\x37\x12\x40"
V64_MAGIC = b"\x37\x80\x40\x12"
N64_MAGIC = b"\x40\x12\x37\x80"

RETAIL_SIZE = 0xC00000
RETAIL_TITLE = "GOLDENEYE"
RETAIL_CODE = "NGEE"
RETAIL_CRC = "dcbc50d109fd1aa3"

# Cartridge map (retail USA GoldenEye 007)
HEADER_ROM = 0x000000
HEADER_END = 0x001000

BOOT_ROM = 0x001000
BOOT_END = 0x021990
BOOT_VA = 0x80000400

DATA_ROM = 0x021990
DATA_END = 0x034B30
DATA_VRAM = 0x80020D90
FILES_AT = 0x252C4

GAME_ROM = 0x034B30
GAME_END = 0x117880          # ends right before GEVR_SEG_FONTDL (0x117880)
GAME_VA = 0x7F000000

BANKS_ROM = 0x117880

# Retail code virtual-address ranges (boot is reachable via both KSEG0 0x8000xxxx
# and KUSEG TLB mirror 0x7000xxxx when called from 0x7F0xxxxx game code).
RETAIL_BOOT_VA_MIN = BOOT_VA
RETAIL_BOOT_VA_MAX = BOOT_VA + (BOOT_END - BOOT_ROM)
RETAIL_BOOT_TLB_MIN = 0x70000400
RETAIL_BOOT_TLB_MAX = 0x70000400 + (BOOT_END - BOOT_ROM)
RETAIL_GAME_VA_MIN = GAME_VA
RETAIL_GAME_VA_MAX = GAME_VA + (GAME_END - GAME_ROM)

# Fallback retail layout values (also parsed dynamically from port/src/gevr_romlayout.c)
DEFAULT_RETAIL_TARGETS = {
    0x0028E980: ("animdata", 0),
    0x0029D160: ("globalimages", 0),
    0x0029E560: ("rarelogo", 0),
    0x002A4D50: ("raw[7].rom", 0),   # gunbarrel
    0x002E63F0: ("raw[0].rom", 0),   # fontbankgothic
    0x002E88A0: ("raw[1].rom", 0),   # fontzurichbold
    0x002EBDE0: ("raw[5].rom", 0),   # sfx ctl
    0x002F19A0: ("raw[6].rom", 0),   # sfx tbl
    0x003B4450: ("raw[2].rom", 0),   # inst ctl
    0x003B87F0: ("raw[3].rom", 0),   # inst tbl
    0x00419790: ("raw[4].rom", 0),   # music
    0x008F7DF0: ("imagesrom", 0),
    0x80049300: ("images", 0),
    0x8003DE10: ("chrs", 20),
    0x8003A228: ("props", 12),
    0x8003B224: ("explosions", 14),
    0x8003E464: ("hats", 0),
    0x80029D6C: ("animtable1", 0),
    0x8002A04C: ("animtable2", 0),
    0x800241BC: ("memstrings", 0),
    0x8002B198: ("mpchars", 12),
}

# Verified retail function entry VAs documented in port/include/gevr_romlayout.h
# and docs/*.md, combined with NTSC annotations scraped from src/game/*.c.
KNOWN_FUNC_ENTRIES = {
    0x80006A40: "audioInit",
    0x7F000BD0: "image_entries_load",
    0x7F008B40: "rarewarelogo_load",
    0x7F0235AC: "bodyChooseHead",
    0x7F076D68: "texSelect",
    0x7F0BB630: "check_if_imageID_is_light",
    0x7F0C15E0: "langGetLangBankIndexFromStagenum",
}


# --------------------------------------------------------- signature registry

# (a.1) Exact instruction-word signatures: VA -> (patch_name, set_of_accepted_new_words).
# Seeded from words identical across Goldfinger 64, Tomorrow Never Dies 64,
# Mirror Mode, and Mario Characters, plus the verified texSelect NUM_TEXTURES
# check in src/game/othermodemicrocode.c (0x7F076E48) and tex.c (0x7F0CBE98).
KNOWN_PATCH_WORDS = {
    # GoldenEye Editor: 4-byte image_entries rows with lamp flag in bit 23
    # (initimages.c, bg/chr stride shifts, check_if_imageID_is_light, texLoad)
    0x7F000BDC: ("ge_editor_image_row_4byte", {0x3C01007F}),
    0x7F000C00: ("ge_editor_image_row_4byte", {0x3C01007F}),
    0x7F000C0C: ("ge_editor_image_row_4byte", {0x3C01007F}),
    0x7F000C1C: ("ge_editor_image_row_4byte", {0x00084A40}),
    0x7F000C20: ("ge_editor_image_row_4byte", {0x00095242}),
    0x7F000C28: ("ge_editor_image_row_4byte", {0x8C450004}),
    0x7F000C3C: ("ge_editor_image_row_4byte", {0x24420004}),
    0x7F000C44: ("ge_editor_image_row_4byte", {0x3C01007F}),
    0x7F03B7B8: ("ge_editor_image_row_4byte", {0x000B6080}),
    0x7F03B8E4: ("ge_editor_image_row_4byte", {0x000D7080}),
    0x7F04ECA4: ("ge_editor_image_row_4byte", {0x0002C880}),
    0x7F064690: ("ge_editor_image_row_4byte", {0x000C7880}),
    0x7F0648A4: ("ge_editor_image_row_4byte", {0x000B7080}),
    0x7F0BB630: ("ge_editor_image_row_4byte", {0x00040880}),
    0x7F0BB634: ("ge_editor_image_row_4byte", {0x3C028005}),
    0x7F0BB638: ("ge_editor_image_row_4byte", {0x00411021}),
    0x7F0BB63C: ("ge_editor_image_row_4byte", {0x90429301}),
    0x7F0BB640: ("ge_editor_image_row_4byte", {0x03E00008}),
    0x7F0BB644: ("ge_editor_image_row_4byte", {0x000211C2}),
    0x7F0CBC90: ("ge_editor_image_row_4byte", {0x00095080}),
    0x7F0CBC9C: ("ge_editor_image_row_4byte", {0x8C470004}),
    0x7F0CBCA0: ("ge_editor_image_row_4byte", {0x3C01007F}),

    # GoldenEye Editor: raise texture count limit from 0xBB8/0xBB9 (3000/3001) to 0xFFF/0x1000
    0x7F011CC0: ("ge_editor_texture_limit_4096", {0x2CC10FFF}),
    0x7F011CE0: ("ge_editor_texture_limit_4096", {0x2C610FFF}),
    0x7F011D00: ("ge_editor_texture_limit_4096", {0x2C610FFF}),
    0x7F011D20: ("ge_editor_texture_limit_4096", {0x2C610FFF}),
    0x7F076E48: ("ge_editor_texture_limit_4096", {0x2C410FFF, 0x2C411000}),
    0x7F0CBE98: ("ge_editor_texture_limit_4096", {0x29C10FFF, 0x29C11000}),

    # GoldenEye Editor: remove infinite hang in langGetLangBankIndexFromStagenum default case
    0x7F0C16DC: ("ge_editor_lang_default_fix", {0x2402001E}),

    # GoldenEye Editor: hardcode relocated SFX/Instrument ctl bank sizes in boot audioInit
    0x80006AA4: ("ge_editor_audio_bank_sizes", {0x34025BC0}),
    0x80006B08: ("ge_editor_audio_bank_sizes", {0x340243A0}),

    # GoldenEye Editor: split 2-byte texture metadata table at 0x7F0E0D50 (over tail of spectrum.c)
    0x7F0CCC70: ("ge_editor_image_split_meta_table", {0x3C197F0E}),
    0x7F0CCC7C: ("ge_editor_image_split_meta_table", {0x000FC040, 0x000FC080}),
    0x7F0CCC80: ("ge_editor_image_split_meta_table", {0x37390D50}),
    0x7F0CCD18: ("ge_editor_image_split_meta_table", {0x920C0000}),
    0x7F0CCD1C: ("ge_editor_image_split_meta_table", {0x860A0000}),
    0x7F0CCD2C: ("ge_editor_image_split_meta_table", {0x000A5B02}),
    0x7F0CCD5C: ("ge_editor_image_split_meta_table", {0x92190001}),
    0x7F0CCD74: ("ge_editor_image_split_meta_table", {0x960C0000}),
    0x7F0CCDB4: ("ge_editor_image_split_meta_table", {0x920A0000}),
    0x7F0CCDD0: ("ge_editor_image_split_meta_table", {0x86080000}),
    0x7F0CCDE0: ("ge_editor_image_split_meta_table", {0x00084B02}),
    0x7F0CCE24: ("ge_editor_image_split_meta_table", {0x96180000}),
    0x7F0CCE48: ("ge_editor_image_split_meta_table", {0x920F0001}),

    # Widen chrRender() hat-wearing range from heads 42..69 to 0..125 (Goldfinger / Mario)
    0x7F0215C8: ("hat_range_all_chrs", {0x28410000}),
    0x7F0215D0: ("hat_range_all_chrs", {0x2841007E}),
    0x7F021614: ("hat_range_all_chrs", {0x0000FFD6}),
}

SPLIT_META_TABLE_VA_START = 0x7F0E0D50
SPLIT_META_TABLE_VA_END = 0x7F0E2D50

# (a.2) Larger shared community patches identified by (start_va, word_count, sha256_prefix_16).
# Uses cryptographic digests so no ROM-derived instruction bytes are stored in the repository.
KNOWN_PATCH_BLOCKS = {
    "expansion_pak_boot": [
        (0x80000408, 25, "adffadea6e617fb6"), (0x80000470, 19, "a3eecfc2b269edd7"), (0x8000051C, 1, "c41ade60027159a3"),
        (0x80000524, 30, "51762c8fe6c85581"), (0x800006F0, 3, "b412f8236708b7ba"), (0x80000908, 26, "d3afd6703bc10a8a"),
        (0x80000A00, 1, "f39ab6908dacda41"), (0x80000A0C, 30, "c4e1be9278851fe9"), (0x800017E0, 46, "4be8c92babf0ca87"),
        (0x8000189C, 7, "7d37120c556700b0"), (0x800018BC, 1, "e316935ea70d23fb"), (0x80001A0C, 59, "b0549d1c2ed9536e"),
        (0x80001B10, 18, "834a709ba2534ebe"), (0x80003060, 75, "51205bcdbfb4b37c"), (0x800039F0, 12, "7b9874ccd4330253"),
        (0x80003AB4, 5, "1b29398c0c37b59b"), (0x80003AEC, 1, "cf49233b1efa3b7e"), (0x80004C4C, 2, "afaa52861c2ed66d"),
        (0x80004EE8, 1, "97b054f175bb0d2a"), (0x800051EC, 1, "fc0fc0f1e1379807"), (0x80005420, 80, "65975eb0cab8c281"),
        (0x80005984, 18, "b6153b61ca1245af"), (0x800059FC, 1, "97b054f175bb0d2a"), (0x80005A14, 1, "4b54b1501ba863a4"),
        (0x800062FC, 18, "45d57800ab70be19"),
    ],
    "expansion_pak_game": [
        (0x7F007320, 1, "90f556e4daf04c4f"), (0x7F00732C, 30, "69768baee418d913"), (0x7F00A744, 5, "9d501d72c9d6e93f"),
        (0x7F01A61C, 216, "c3369cfd5d2fd252"), (0x7F01A980, 6, "9d908ecfb6b256de"), (0x7F01A99C, 6, "9d908ecfb6b256de"),
        (0x7F01A9B8, 6, "9d908ecfb6b256de"), (0x7F01A9D4, 6, "9d908ecfb6b256de"), (0x7F01A9F0, 6, "9d908ecfb6b256de"),
        (0x7F01AA0C, 6, "9d908ecfb6b256de"), (0x7F01AA28, 6, "9d908ecfb6b256de"), (0x7F01AA44, 6, "9d908ecfb6b256de"),
        (0x7F01AA60, 25, "cd00e292c5970d3c"), (0x7F01AAC8, 1, "df3f619804a92fdb"), (0x7F01AAD0, 4, "374708fff7719dd5"),
        (0x7F01AAE4, 4, "374708fff7719dd5"), (0x7F01AAF8, 4, "374708fff7719dd5"), (0x7F01AB0C, 4, "374708fff7719dd5"),
        (0x7F01AB20, 4, "374708fff7719dd5"), (0x7F01AB34, 4, "374708fff7719dd5"), (0x7F01AB48, 4, "374708fff7719dd5"),
        (0x7F01AB5C, 4, "374708fff7719dd5"), (0x7F01AB70, 4, "374708fff7719dd5"), (0x7F01AB84, 4, "374708fff7719dd5"),
        (0x7F01AB98, 4, "374708fff7719dd5"), (0x7F01ABAC, 4, "374708fff7719dd5"), (0x7F01ABC0, 4, "374708fff7719dd5"),
        (0x7F01ABD4, 4, "374708fff7719dd5"), (0x7F01ABE8, 4, "374708fff7719dd5"), (0x7F01ABFC, 4, "374708fff7719dd5"),
        (0x7F01AC10, 4, "374708fff7719dd5"), (0x7F01AC24, 4, "374708fff7719dd5"), (0x7F01AC38, 4, "374708fff7719dd5"),
        (0x7F01AC4C, 4, "374708fff7719dd5"), (0x7F01AC60, 4, "374708fff7719dd5"), (0x7F01AC74, 4, "374708fff7719dd5"),
        (0x7F01AC88, 4, "374708fff7719dd5"), (0x7F01AC9C, 4, "374708fff7719dd5"), (0x7F01ACB0, 10, "2c34ce1df23b838c"),
        (0x7F01ACDC, 1, "df3f619804a92fdb"), (0x7F01ACE4, 3, "15ec7bf0b50732b4"), (0x7F01ACF4, 3, "15ec7bf0b50732b4"),
        (0x7F01AD04, 3, "15ec7bf0b50732b4"), (0x7F01AD14, 3, "15ec7bf0b50732b4"), (0x7F01AD24, 3, "15ec7bf0b50732b4"),
        (0x7F01AD34, 3, "15ec7bf0b50732b4"), (0x7F01AD44, 3, "15ec7bf0b50732b4"), (0x7F01AD54, 3, "15ec7bf0b50732b4"),
        (0x7F01AD64, 3, "15ec7bf0b50732b4"), (0x7F01AD74, 3, "15ec7bf0b50732b4"), (0x7F01AD84, 3, "15ec7bf0b50732b4"),
        (0x7F01AD94, 3, "15ec7bf0b50732b4"), (0x7F01ADA4, 3, "15ec7bf0b50732b4"), (0x7F01ADB4, 3, "15ec7bf0b50732b4"),
        (0x7F01ADC4, 3, "15ec7bf0b50732b4"), (0x7F01ADD4, 3, "15ec7bf0b50732b4"), (0x7F01ADE4, 3, "15ec7bf0b50732b4"),
        (0x7F01ADF4, 3, "15ec7bf0b50732b4"), (0x7F01AE04, 3, "15ec7bf0b50732b4"), (0x7F01AE14, 3, "15ec7bf0b50732b4"),
        (0x7F01AE24, 3, "15ec7bf0b50732b4"), (0x7F01AE34, 3, "15ec7bf0b50732b4"), (0x7F01AE44, 3, "15ec7bf0b50732b4"),
        (0x7F01AE54, 3, "15ec7bf0b50732b4"), (0x7F01AE64, 3, "15ec7bf0b50732b4"), (0x7F01AE74, 20, "5b6fb58e61fa4759"),
        (0x7F01AEC8, 12, "17b0761f87b081d5"), (0x7F086FCC, 63, "c3092d7ac73efb4d"), (0x7F0870CC, 18, "9ad2409c2d56a73f"),
        (0x7F087128, 81, "08f5c64d87b6be22"), (0x7F087270, 2, "491051790b97f33c"), (0x7F08727C, 5, "556bbfee5b8714fa"),
        (0x7F087294, 7, "cb8945745628e2bd"), (0x7F0872B4, 49, "5ab1774db20fbd87"), (0x7F08737C, 50, "760352c145b41a2f"),
        (0x7F087448, 15, "edbb4b04ae95ad31"), (0x7F087488, 36, "b03efe660b076a5a"), (0x7F08751C, 20, "11492e4795a16e82"),
        (0x7F087570, 7, "880313ad304f7c59"), (0x7F087590, 1, "df3f619804a92fdb"), (0x7F087598, 4, "374708fff7719dd5"),
        (0x7F0875AC, 1, "df3f619804a92fdb"), (0x7F0875B4, 1, "df3f619804a92fdb"), (0x7F0875BC, 1, "df3f619804a92fdb"),
        (0x7F0875C4, 7, "3addfb141cd7c9c4"), (0x7F09B350, 1, "c83345c3ce60cdaf"), (0x7F09B358, 1, "3476f4b762e1116b"),
        (0x7F0A3B14, 2, "774570585792f116"), (0x7F0A6C84, 1, "c8b69c852d47439b"), (0x7F0A70C8, 2, "9724d0c5a595fb46"),
        (0x7F0A70D4, 1, "63a91caf848114ad"), (0x7F0A7110, 3, "58dff08a9858c9ab"), (0x7F0A7128, 3, "d38a18b4a5a2e410"),
        (0x7F0A7140, 1, "321bd95bf518ea0a"), (0x7F0A8D94, 4, "270ca6370a011007"), (0x7F0BD48C, 1, "44beb485240e0fad"),
        (0x7F0BD494, 120, "86005bf32e3e932b"), (0x7F0C183C, 2, "efdb0bee629fb83d"),
    ],
    "footsteps_boot": [
        (0x80004A30, 24, "6e909fd72cb2a398"), (0x80005D78, 1, "df3f619804a92fdb"), (0x80008C98, 2, "cb54b4b9926c1016"),
        (0x8000AD38, 14, "1ba2098462cd2cfc"), (0x80018B84, 2, "0be9893733cbdab3"),
    ],
    "footsteps_game": [
        (0x7F0192D4, 2, "6b624908e75b19d9"), (0x7F023908, 2, "3a313283ef1f0d96"), (0x7F034250, 2, "abaf5ee81a8d94ea"),
        (0x7F0360A0, 1, "6f2664f645d56a28"), (0x7F038C48, 1, "bae2d5a644032346"), (0x7F086C78, 2, "9edbacac6a5bcc38"),
        (0x7F086D94, 2, "9edbacac6a5bcc38"), (0x7F086EF8, 2, "9edbacac6a5bcc38"), (0x7F087278, 1, "798bc884c123c03d"),
        (0x7F0897C0, 1, "78c7e9cb64305564"), (0x7F08A328, 1, "b547b8b16f4327ec"), (0x7F0A4A84, 2, "4d39fabe78954899"),
        (0x7F0C14FC, 21, "b9c5c9d3fe962f63"),
    ],
    "goldfinger_head_pools": [
        (0x7F000F94, 27, "35ddad724cf090d1"), (0x7F0235AC, 3, "9a9d3144ddc70a3d"), (0x7F0235C8, 11, "e503079c36de52c3"),
        (0x7F0235FC, 23, "d135c7d5856caf8c"), (0x7F02365C, 3, "90c6694cf796880e"), (0x7F0236F4, 5, "de47c9b27eb8d300"),
        (0x7F0237B8, 2, "5e284f591ab6ad58"), (0x7F0237C8, 1, "90d2738b720470c5"), (0x7F034184, 2, "85895ff1aa00618e"),
    ],
}


# ----------------------------------------------------------- ROM byte order

def normalise_rom_order(data):
    """Return (z64_bytes, order_label) or raise ValueError if not an N64 ROM."""
    if len(data) < 0x1000:
        raise ValueError("file is too small to be an N64 ROM (%d bytes)" % len(data))
    head = data[:4]
    if head == Z64_MAGIC:
        return bytes(data), "z64"
    if head == V64_MAGIC:
        if len(data) % 2:
            raise ValueError("v64 ROM has odd length (%d bytes)" % len(data))
        swapped = bytearray(data)
        swapped[0::2], swapped[1::2] = data[1::2], data[0::2]
        return bytes(swapped), "v64"
    if head == N64_MAGIC:
        if len(data) % 4:
            raise ValueError("n64 ROM length is not a multiple of 4 (%d bytes)" % len(data))
        out = bytearray(len(data))
        out[0::4], out[1::4], out[2::4], out[3::4] = data[3::4], data[2::4], data[1::4], data[0::4]
        return bytes(out), "n64"
    raise ValueError("not an N64 ROM (magic %s)" % head.hex())


def to_rom_order(z64_bytes, order):
    """Convert big-endian z64 bytes to v64 or n64 byte order."""
    if order == "z64":
        return z64_bytes
    if order == "v64":
        swapped = bytearray(z64_bytes)
        swapped[0::2], swapped[1::2] = z64_bytes[1::2], z64_bytes[0::2]
        return bytes(swapped)
    if order == "n64":
        out = bytearray(len(z64_bytes))
        out[0::4], out[1::4], out[2::4], out[3::4] = (
            z64_bytes[3::4], z64_bytes[2::4], z64_bytes[1::4], z64_bytes[0::4]
        )
        return bytes(out)
    raise ValueError("unknown ROM byte order: %s" % order)


def parse_header(rom):
    return {
        "size": len(rom),
        "title": rom[0x20:0x34].decode("ascii", "replace").rstrip("\x00 "),
        "code": rom[0x3B:0x3F].decode("ascii", "replace"),
        "crc": rom[0x10:0x18].hex(),
        "sha256": hashlib.sha256(rom).hexdigest(),
    }


def is_retail_us_goldeneye(hdr):
    return (
        hdr["size"] == RETAIL_SIZE
        and hdr["title"].startswith(RETAIL_TITLE)
        and hdr["code"] == RETAIL_CODE
        and hdr["crc"] == RETAIL_CRC
    )


# ------------------------------------------------------------ patch appliers

def apply_bps(source, patch):
    """Apply a Beat Patch System (BPS1) patch in pure Python."""
    if len(patch) < 16 or patch[:4] != b"BPS1":
        raise ValueError("not a BPS1 patch")

    patch_crc = struct.unpack_from("<I", patch, len(patch) - 4)[0]
    calc_patch_crc = zlib.crc32(patch[:-4]) & 0xFFFFFFFF
    if calc_patch_crc != patch_crc:
        raise ValueError("BPS patch CRC32 mismatch (got %08x, expected %08x)" % (calc_patch_crc, patch_crc))

    source_crc = struct.unpack_from("<I", patch, len(patch) - 12)[0]
    target_crc = struct.unpack_from("<I", patch, len(patch) - 8)[0]
    calc_src_crc = zlib.crc32(source) & 0xFFFFFFFF
    if calc_src_crc != source_crc:
        raise ValueError("BPS source CRC32 mismatch (got %08x, expected %08x)" % (calc_src_crc, source_crc))

    pos = 4
    end = len(patch) - 12

    def read_varint():
        nonlocal pos
        data = 0
        shift = 1
        while True:
            if pos >= end:
                raise ValueError("BPS truncated varint")
            x = patch[pos]
            pos += 1
            data += (x & 0x7F) * shift
            if x & 0x80:
                return data
            shift <<= 7
            data += shift

    src_size = read_varint()
    if src_size != len(source):
        raise ValueError("BPS source size mismatch (%d != %d)" % (len(source), src_size))
    dst_size = read_varint()
    meta_size = read_varint()
    pos += meta_size
    if pos > end:
        raise ValueError("BPS metadata extends past end of patch")

    out = bytearray(dst_size)
    out_pos = 0
    src_rel = 0
    dst_rel = 0

    while pos < end:
        token = read_varint()
        cmd = token & 3
        length = (token >> 2) + 1
        if out_pos + length > dst_size:
            raise ValueError("BPS output overflow at offset %d" % out_pos)
        if cmd == 0:  # SourceRead
            if out_pos + length > len(source):
                raise ValueError("BPS SourceRead past source EOF")
            out[out_pos:out_pos + length] = source[out_pos:out_pos + length]
            out_pos += length
        elif cmd == 1:  # TargetRead
            if pos + length > end:
                raise ValueError("BPS TargetRead past patch EOF")
            out[out_pos:out_pos + length] = patch[pos:pos + length]
            pos += length
            out_pos += length
        elif cmd == 2:  # SourceCopy
            d = read_varint()
            src_rel += -(d >> 1) if (d & 1) else (d >> 1)
            if src_rel < 0 or src_rel + length > len(source):
                raise ValueError("BPS SourceCopy out of range (%d + %d)" % (src_rel, length))
            out[out_pos:out_pos + length] = source[src_rel:src_rel + length]
            src_rel += length
            out_pos += length
        else:  # TargetCopy
            d = read_varint()
            dst_rel += -(d >> 1) if (d & 1) else (d >> 1)
            if dst_rel < 0 or dst_rel >= out_pos:
                raise ValueError("BPS TargetCopy out of range (%d)" % dst_rel)
            # a copy that overlaps what it writes repeats the last (out_pos - dst_rel) bytes
            span = bytes(out[dst_rel:min(out_pos, dst_rel + length)])
            out[out_pos:out_pos + length] = (span * (length // len(span) + 1))[:length]
            out_pos += length
            dst_rel += length

    if out_pos != dst_size:
        raise ValueError("BPS output length mismatch (%d != %d)" % (out_pos, dst_size))
    result = bytes(out)
    calc_dst_crc = zlib.crc32(result) & 0xFFFFFFFF
    if calc_dst_crc != target_crc:
        raise ValueError("BPS target CRC32 mismatch (got %08x, expected %08x)" % (calc_dst_crc, target_crc))
    return result


def _bps_number(n):
    out = bytearray()
    while True:
        x = n & 0x7F
        n >>= 7
        if not n:
            out.append(0x80 | x)
            return bytes(out)
        out.append(x)
        n -= 1


def _same_for(a, ai, b, bi, limit):
    """How many bytes a[ai:] and b[bi:] share, up to limit: whole chunks first, then smaller ones."""
    n = 0
    for step in (65536, 4096, 256, 16, 1):
        while n + step <= limit and a[ai + n:ai + n + step] == b[bi + n:bi + n + step]:
            n += step
    return n


def make_bps(source, target, block=32):
    """A BPS1 patch that turns source into target: what convert carries for a hack given as its
    patched ROM. Unchanged bytes are SourceRead, data the hack moved SourceCopy (found by source
    blocks of 32 bytes), byte runs (an expanded cartridge's padding) TargetCopy, the rest literal."""
    src, dst = memoryview(source), memoryview(target)
    index = {}
    for at in range(len(source) - block, -1, -block):
        index[bytes(src[at:at + block])] = at
    out = bytearray(b"BPS1" + _bps_number(len(source)) + _bps_number(len(target)) + _bps_number(0))
    state = {"src": 0, "dst": 0}
    pos, lit = 0, 0

    def action(mode, length):
        out.extend(_bps_number(((length - 1) << 2) | mode))

    def offset(key, at):
        d = at - state[key]
        out.extend(_bps_number(abs(d) << 1 | (d < 0)))

    def flush(upto):
        if upto > lit:
            action(1, upto - lit)
            out.extend(dst[lit:upto])

    while pos < len(target):
        rest = len(target) - pos
        same = _same_for(src, pos, dst, pos, min(rest, len(source) - pos)) if pos < len(source) else 0
        if same >= 8:
            flush(pos)
            action(0, same)
            pos = lit = pos + same
            continue
        if pos > 0 and rest >= 32 and dst[pos:pos + 32] == dst[pos - 1:pos + 31]:
            run = 32 + _same_for(dst, pos + 32, dst, pos + 31, rest - 32)
            flush(pos)
            action(3, run)
            offset("dst", pos - 1)
            state["dst"] = pos - 1 + run
            pos = lit = pos + run
            continue
        at = index.get(bytes(dst[pos:pos + block])) if rest >= block else None
        if at is not None:
            length = block + _same_for(src, at + block, dst, pos + block,
                                       min(rest, len(source) - at) - block)
            back = 0
            while pos - back > lit and at - back > 0 and src[at - back - 1] == dst[pos - back - 1]:
                back += 1
            flush(pos - back)
            action(2, length + back)
            offset("src", at - back)
            state["src"] = at + length
            pos = lit = pos + length
            continue
        pos += 1
    flush(pos)
    out.extend(struct.pack("<I", zlib.crc32(source) & 0xFFFFFFFF))
    out.extend(struct.pack("<I", zlib.crc32(target) & 0xFFFFFFFF))
    out.extend(struct.pack("<I", zlib.crc32(out) & 0xFFFFFFFF))
    return bytes(out)


def apply_ips(source, patch):
    """Apply an IPS (PATCH ... EOF [+ optional 3-byte truncation]) patch."""
    if len(patch) < 8 or patch[:5] != b"PATCH":
        raise ValueError("not an IPS patch")
    out = bytearray(source)
    pos = 5
    while pos + 3 <= len(patch):
        if patch[pos:pos + 3] == b"EOF":
            pos += 3
            if pos + 3 == len(patch):
                trunc = int.from_bytes(patch[pos:pos + 3], "big")
                if trunc < len(out):
                    del out[trunc:]
            return bytes(out)
        if pos + 5 > len(patch):
            raise ValueError("IPS truncated record header")
        offset = int.from_bytes(patch[pos:pos + 3], "big")
        size = int.from_bytes(patch[pos + 3:pos + 5], "big")
        pos += 5
        if size == 0:
            if pos + 3 > len(patch):
                raise ValueError("IPS truncated RLE record")
            rle_len = int.from_bytes(patch[pos:pos + 2], "big")
            val = patch[pos + 2]
            pos += 3
            end = offset + rle_len
            if end > len(out):
                out.extend(b"\x00" * (end - len(out)))
            out[offset:end] = bytes([val]) * rle_len
        else:
            if pos + size > len(patch):
                raise ValueError("IPS truncated data record")
            end = offset + size
            if end > len(out):
                out.extend(b"\x00" * (end - len(out)))
            out[offset:end] = patch[pos:pos + size]
            pos += size
    raise ValueError("IPS missing EOF marker")


def apply_vcdiff_with_fallback(source_z64, patch_bytes):
    """Apply a VCDIFF (.xdelta) patch using vcdiff_apply.py, falling back to
    byte-swapped base orders or an external xdelta3 binary when needed."""
    last_err = None
    for order in ("z64", "v64", "n64"):
        src = to_rom_order(source_z64, order)
        try:
            out, _wins = vcdiff_apply.apply(src, patch_bytes)
            return out, "xdelta (base=%s)" % order
        except ValueError as e:
            last_err = e
            if "secondary compression" in str(e) or "compressed sections" in str(e):
                break
    # Optional fallback to external xdelta3 if installed (handles secondary compression)
    xdelta_bin = shutil.which("xdelta3")
    if xdelta_bin:
        with tempfile.TemporaryDirectory(prefix="gevr-xdelta-") as td:
            p_path = os.path.join(td, "patch.xdelta")
            o_path = os.path.join(td, "out.rom")
            Path(p_path).write_bytes(patch_bytes)
            for order in ("z64", "v64", "n64"):
                s_path = os.path.join(td, "src.%s" % order)
                Path(s_path).write_bytes(to_rom_order(source_z64, order))
                r = subprocess.run([xdelta_bin, "-d", "-f", "-s", s_path, p_path, o_path],
                                   capture_output=True)
                if r.returncode == 0 and os.path.exists(o_path):
                    return Path(o_path).read_bytes(), "xdelta3 (base=%s)" % order
    raise ValueError("VCDIFF apply failed: %s" % last_err)


def apply_patch_bytes(base_z64, payload, label=""):
    """Given raw bytes of a patch (.xdelta/.bps/.ips) or a patched ROM,
    return (target_z64_bytes, input_kind, target_order)."""
    if len(payload) >= 4 and payload[:4] in (Z64_MAGIC, V64_MAGIC, N64_MAGIC):
        rom, order = normalise_rom_order(payload)
        return rom, "rom", order
    if payload[:4] == b"\xd6\xc3\xc4\x00":
        raw, kind = apply_vcdiff_with_fallback(base_z64, payload)
        rom, order = normalise_rom_order(raw)
        return rom, kind, order
    if payload[:4] == b"BPS1":
        last_err = None
        for order in ("z64", "v64", "n64"):
            try:
                raw = apply_bps(to_rom_order(base_z64, order), payload)
                rom, out_order = normalise_rom_order(raw)
                return rom, "bps (base=%s)" % order, out_order
            except ValueError as e:
                last_err = e
        raise ValueError("BPS apply failed: %s" % last_err)
    if payload[:5] == b"PATCH":
        raw = apply_ips(base_z64, payload)
        rom, order = normalise_rom_order(raw)
        return rom, "ips", order
    raise ValueError("unrecognised patch or ROM format for %s (magic %s)" % (label or "<input>", payload[:4].hex()))


# --------------------------------------------------------- MIPS disassembler

MIPS_REGS = (
    "zero", "at", "v0", "v1", "a0", "a1", "a2", "a3",
    "t0", "t1", "t2", "t3", "t4", "t5", "t6", "t7",
    "s0", "s1", "s2", "s3", "s4", "s5", "s6", "s7",
    "t8", "t9", "k0", "k1", "gp", "sp", "fp", "ra",
)


def decode_mips(word, va=0):
    """Simple MIPS I/III decode covering lui/addiu/ori/slti/sltiu/j/jal and common ops."""
    if word == 0:
        return "nop"
    op = (word >> 26) & 0x3F
    rs = (word >> 21) & 0x1F
    rt = (word >> 16) & 0x1F
    rd = (word >> 11) & 0x1F
    sh = (word >> 6) & 0x1F
    fn = word & 0x3F
    imm = word & 0xFFFF
    simm = imm - 0x10000 if (imm & 0x8000) else imm

    if op == 0x00:
        if fn == 0x00:
            return "sll $%s, $%s, %d" % (MIPS_REGS[rd], MIPS_REGS[rt], sh)
        if fn == 0x02:
            return "srl $%s, $%s, %d" % (MIPS_REGS[rd], MIPS_REGS[rt], sh)
        if fn == 0x03:
            return "sra $%s, $%s, %d" % (MIPS_REGS[rd], MIPS_REGS[rt], sh)
        if fn == 0x08:
            return "jr $%s" % MIPS_REGS[rs]
        if fn == 0x09:
            return "jalr $%s, $%s" % (MIPS_REGS[rd], MIPS_REGS[rs])
        if fn == 0x21:
            return "addu $%s, $%s, $%s" % (MIPS_REGS[rd], MIPS_REGS[rs], MIPS_REGS[rt])
        if fn == 0x23:
            return "subu $%s, $%s, $%s" % (MIPS_REGS[rd], MIPS_REGS[rs], MIPS_REGS[rt])
        if fn == 0x24:
            return "and $%s, $%s, $%s" % (MIPS_REGS[rd], MIPS_REGS[rs], MIPS_REGS[rt])
        if fn == 0x25:
            if rt == 0:
                return "move $%s, $%s" % (MIPS_REGS[rd], MIPS_REGS[rs])
            return "or $%s, $%s, $%s" % (MIPS_REGS[rd], MIPS_REGS[rs], MIPS_REGS[rt])
        return "special(0x%02x)" % fn
    if op == 0x02:
        target = (va & 0xF0000000) | ((word & 0x03FFFFFF) << 2)
        return "j 0x%08X" % target
    if op == 0x03:
        target = (va & 0xF0000000) | ((word & 0x03FFFFFF) << 2)
        return "jal 0x%08X" % target
    if op == 0x04:
        target = (va + 4 + (simm << 2)) & 0xFFFFFFFF
        if rs == 0 and rt == 0:
            return "b 0x%08X" % target
        return "beq $%s, $%s, 0x%08X" % (MIPS_REGS[rs], MIPS_REGS[rt], target)
    if op == 0x05:
        target = (va + 4 + (simm << 2)) & 0xFFFFFFFF
        return "bne $%s, $%s, 0x%08X" % (MIPS_REGS[rs], MIPS_REGS[rt], target)
    if op == 0x09:
        if rs == 0:
            return "li $%s, 0x%X" % (MIPS_REGS[rt], imm if simm >= 0 else simm)
        sign = "-" if simm < 0 else ""
        return "addiu $%s, $%s, %s0x%X" % (MIPS_REGS[rt], MIPS_REGS[rs], sign, abs(simm))
    if op == 0x0A:
        return "slti $%s, $%s, 0x%X" % (MIPS_REGS[rt], MIPS_REGS[rs], imm)
    if op == 0x0B:
        return "sltiu $%s, $%s, 0x%X" % (MIPS_REGS[rt], MIPS_REGS[rs], imm)
    if op == 0x0C:
        return "andi $%s, $%s, 0x%04X" % (MIPS_REGS[rt], MIPS_REGS[rs], imm)
    if op == 0x0D:
        return "ori $%s, $%s, 0x%04X" % (MIPS_REGS[rt], MIPS_REGS[rs], imm)
    if op == 0x0F:
        return "lui $%s, 0x%04X" % (MIPS_REGS[rt], imm)
    mem_ops = {
        0x20: "lb", 0x21: "lh", 0x23: "lw", 0x24: "lbu", 0x25: "lhu",
        0x28: "sb", 0x29: "sh", 0x2B: "sw",
    }
    if op in mem_ops:
        sign = "-" if simm < 0 else ""
        return "%s $%s, %s0x%X($%s)" % (mem_ops[op], MIPS_REGS[rt], sign, abs(simm), MIPS_REGS[rs])
    if op == 0x31:
        sign = "-" if simm < 0 else ""
        return "lwc1 $f%d, %s0x%X($%s)" % (rt, sign, abs(simm), MIPS_REGS[rs])
    return "op(0x%02x) 0x%08X" % (op, word)


# ----------------------------------------- parse repo tables & symbol hints

def _strip_c_comments(text):
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    text = re.sub(r"//[^\n]*", "", text)
    return text


def _split_top_level(body):
    items = []
    depth = 0
    in_str = False
    start = 0
    for i, ch in enumerate(body):
        if ch == '"' and (i == 0 or body[i - 1] != "\\"):
            in_str = not in_str
        elif not in_str:
            if ch == "{":
                depth += 1
            elif ch == "}":
                depth -= 1
            elif ch == "," and depth == 0:
                tok = body[start:i].strip()
                if tok:
                    items.append(tok)
                start = i + 1
    tail = body[start:].strip()
    if tail:
        items.append(tail)
    return items


def parse_g_layouts(layout_c_path=None):
    """Parse g_Layouts rows from port/src/gevr_romlayout.c into a dict keyed by tag."""
    path = Path(layout_c_path) if layout_c_path else (REPO / "port" / "src" / "gevr_romlayout.c")
    if not path.is_file():
        return {}
    src = _strip_c_comments(path.read_text(encoding="utf-8", errors="replace"))
    m = re.search(r"g_Layouts\s*\[[^\]]*\]\s*=\s*\{", src)
    if not m:
        return {}
    # Find matching closing brace for g_Layouts
    idx = m.end() - 1
    depth = 0
    end = idx
    for i in range(idx, len(src)):
        if src[i] == "{":
            depth += 1
        elif src[i] == "}":
            depth -= 1
            if depth == 0:
                end = i
                break
    rows_body = src[idx + 1:end]
    row_strs = _split_top_level(rows_body)
    layouts = {}
    for rs in row_strs:
        rs = rs.strip()
        if not (rs.startswith("{") and rs.endswith("}")):
            continue
        fields = _split_top_level(rs[1:-1])
        if len(fields) < 40:
            continue
        def unq(s):
            return s.strip().strip('"')
        def u32(s):
            return int(s.strip().rstrip("uU"), 0)
        def parse_pairs(s):
            s = s.strip()
            if s.startswith("{") and s.endswith("}"):
                s = s[1:-1]
            out = []
            for p in _split_top_level(s):
                p = p.strip()
                if p.startswith("{") and p.endswith("}"):
                    vals = [int(x.strip().rstrip("uU"), 0) for x in _split_top_level(p[1:-1])]
                    out.append(vals)
            return out

        tag = unq(fields[1])
        raw_banks = parse_pairs(fields[15])
        layouts[tag] = {
            "name": unq(fields[0]),
            "tag": tag,
            "title": unq(fields[2]),
            "code": unq(fields[3]),
            "romsize": u32(fields[5]),
            "images": u32(fields[7]),
            "imagesrom": u32(fields[8]),
            "numimages": u32(fields[9]),
            "imagestride": u32(fields[10]),
            "imagemask": u32(fields[11]),
            "chrs": u32(fields[12]),
            "numchrs": u32(fields[13]),
            "raw": raw_banks,
            "animdata": u32(fields[18]),
            "globalimages": u32(fields[19]),
            "globalbytes": u32(fields[20]),
            "props": u32(fields[28]),
            "numprops": u32(fields[29]),
            "explosions": u32(fields[30]),
            "hats": u32(fields[32]),
            "rarelogo": u32(fields[48]) if len(fields) > 48 else 0,
            "animtable1": u32(fields[49]) if len(fields) > 49 else 0,
            "animtable2": u32(fields[50]) if len(fields) > 50 else 0,
            "memstrings": u32(fields[51]) if len(fields) > 51 else 0,
            "randomtracks": u32(fields[52]) if len(fields) > 52 else 0,
            "mpchars": u32(fields[56]) if len(fields) > 56 else 0,
        }
    return layouts


def build_retail_targets(layouts=None):
    """Build addr -> (field_name, field_offset) from retail g_Layouts[0] + defaults."""
    base_targets = dict(DEFAULT_RETAIL_TARGETS)
    ge = (layouts or {}).get("ge")
    if ge:
        base_targets[ge["images"]] = ("images", 0)
        base_targets[ge["imagesrom"]] = ("imagesrom", 0)
        base_targets[ge["chrs"]] = ("chrs", 20)
        base_targets[ge["props"]] = ("props", 12)
        base_targets[ge["explosions"]] = ("explosions", 14)
        base_targets[ge["hats"]] = ("hats", 0)
        for i, pair in enumerate(ge["raw"]):
            if pair and pair[0]:
                base_targets[pair[0]] = ("raw[%d].rom" % i, 0)

    expanded = {}
    for addr, (field, stride) in base_targets.items():
        expanded[addr] = (field, 0)
        for d in range(1, stride):
            expanded[addr + d] = (field, d)
    return expanded


def load_anim_offsets():
    """Parse PTR_ANIM_* constants from assets/animationtable_data.h."""
    path = REPO / "assets" / "animationtable_data.h"
    out = {}
    if not path.is_file():
        return out
    src = path.read_text(encoding="utf-8", errors="replace")
    for m in re.finditer(r"#define\s+(PTR_ANIM_\w+)\s+(0x[0-9A-Fa-f]+|\d+)", src):
        out[int(m.group(2), 0)] = m.group(1)
    return out


def load_symbol_table(base_rom, symbols_path=None):
    """Load function (start_va, end_va, name) ranges.

    If --symbols <map> is supplied, parse `0xXXXXXXXX name` or `name = 0xXXXXXXXX`
    lines from it. Otherwise scrape sparse `NTSC address 0x...` comments from
    src/game/*.c plus KNOWN_FUNC_ENTRIES and bound each function using retail
    stack-frame prologues so VAs outside known functions are never misattributed.
    """
    entries = {}
    source_note = "none in repo (sparse NTSC annotations from src/game/*.c; unmapped VAs reported as VA only)"
    full_map = False

    if symbols_path:
        full_map = True
        source_note = "symbol map: %s" % symbols_path
        text = Path(symbols_path).read_text(encoding="utf-8", errors="replace")
        for line in text.splitlines():
            m = re.search(r"(?:0x)?([0-9A-Fa-f]{8})\s+([A-Za-z_][A-Za-z0-9_]*)", line)
            if m:
                entries[int(m.group(1), 16)] = m.group(2)
                continue
            m = re.search(r"([A-Za-z_][A-Za-z0-9_]*)\s*=\s*0x([0-9A-Fa-f]{8})", line)
            if m:
                entries[int(m.group(2), 16)] = m.group(1)
    else:
        entries.update(KNOWN_FUNC_ENTRIES)
        src_game = REPO / "src" / "game"
        if src_game.is_dir():
            ntsc_re = re.compile(
                r"NTSC address\s+0x([0-9A-Fa-f]{8}).*?\*/\s*(?:[A-Za-z0-9_*\s]+?)\b([A-Za-z_][A-Za-z0-9_]*)\s*\(",
                re.S,
            )
            for cfile in src_game.glob("*.c"):
                txt = cfile.read_text(encoding="utf-8", errors="replace")
                for m in ntsc_re.finditer(txt):
                    va = int(m.group(1), 16)
                    name = m.group(2)
                    if name not in ("if", "for", "while", "switch", "return"):
                        entries.setdefault(va, name)

    sorted_vas = sorted(entries.keys())
    ranges = []
    for i, start_va in enumerate(sorted_vas):
        name = entries[start_va]
        if full_map:
            if i + 1 < len(sorted_vas):
                end_va = sorted_vas[i + 1]
            else:
                end_va = RETAIL_GAME_VA_MAX if start_va >= GAME_VA else RETAIL_BOOT_VA_MAX
            ranges.append((start_va, end_va, name))
            continue

        # Without a full map, strictly bound each known function by scanning retail
        # instructions until the next stack prologue (addiu $sp, $sp, -N) or max 4 KiB.
        if RETAIL_GAME_VA_MIN <= start_va < RETAIL_GAME_VA_MAX:
            base_off = GAME_ROM + (start_va - GAME_VA)
            limit = min(GAME_END, base_off + 0x1000)
        elif RETAIL_BOOT_VA_MIN <= start_va < RETAIL_BOOT_VA_MAX:
            base_off = BOOT_ROM + (start_va - BOOT_VA)
            limit = min(BOOT_END, base_off + 0x1000)
        else:
            continue
        end_off = limit
        for off in range(base_off + 4, limit, 4):
            w = struct.unpack_from(">I", base_rom, off)[0]
            if (w >> 16) == 0x27BD and (w & 0x8000):  # addiu $sp, $sp, -N
                end_off = off
                break
        ranges.append((start_va, start_va + (end_off - base_off), name))

    return ranges, source_note


def lookup_function(ranges, va):
    for start_va, end_va, name in ranges:
        if start_va <= va < end_va:
            return name
    return None


# ----------------------------------------------------------- core classifier

def _va_to_rom(va):
    if RETAIL_BOOT_VA_MIN <= va < RETAIL_BOOT_VA_MAX:
        return BOOT_ROM + (va - BOOT_VA)
    if RETAIL_GAME_VA_MIN <= va < RETAIL_GAME_VA_MAX:
        return GAME_ROM + (va - GAME_VA)
    return None


def _is_retail_code_va(va):
    return (
        (RETAIL_BOOT_VA_MIN <= va < RETAIL_BOOT_VA_MAX)
        or (RETAIL_BOOT_TLB_MIN <= va < RETAIL_BOOT_TLB_MAX)
        or (RETAIL_GAME_VA_MIN <= va < RETAIL_GAME_VA_MAX)
    )


def _find_lui_lo16_relocations(base_rom, target_rom, retail_targets, anim_offsets):
    """Detect lui+lo16 relocations and PTR_ANIM_* offset shifts.

    Returns:
      reloc_by_va: dict[va] -> {field, retail_addr, new_addr, pair_va, struct_offset}
      derived_fields: dict[field] -> {retail_addr, values: [hex...], sites: int, consistent: bool}
    """
    reloc_by_va = {}
    field_values = defaultdict(list)
    field_retail = {}

    lo_ops = (0x09, 0x0D, 0x20, 0x21, 0x23, 0x24, 0x25, 0x28, 0x29, 0x2B, 0x31)

    for rstart, rend, vbase in ((BOOT_ROM, BOOT_END, BOOT_VA), (GAME_ROM, GAME_END, GAME_VA)):
        lui_state = {}
        clear_next = False
        for off in range(rstart, rend, 4):
            va = vbase + (off - rstart)
            w0 = struct.unpack_from(">I", base_rom, off)[0]
            op0 = (w0 >> 26) & 0x3F
            rs0 = (w0 >> 21) & 0x1F
            rt0 = (w0 >> 16) & 0x1F
            imm0 = w0 & 0xFFFF
            simm0 = imm0 - 0x10000 if (imm0 & 0x8000) else imm0

            if op0 == 0x0F:  # lui
                lui_state[rt0] = (va, off, imm0)
            elif op0 in lo_ops:
                if rs0 in lui_state:
                    lva, loff, hi0 = lui_state[rs0]
                    if va - lva <= 0x80:
                        val0 = ((hi0 << 16) | imm0) if op0 == 0x0D else (((hi0 << 16) + simm0) & 0xFFFFFFFF)
                        # Skip 0x7F0CCC70..0x7F0CCC80 if it is the split metadata table patch
                        is_split_meta = (
                            lva == 0x7F0CCC70
                            and va == 0x7F0CCC80
                            and struct.unpack_from(">I", target_rom, loff)[0] == 0x3C197F0E
                            and struct.unpack_from(">I", target_rom, off)[0] == 0x37390D50
                        )
                        if val0 in retail_targets and not is_split_meta:
                            field, struct_off = retail_targets[val0]
                            w_hi = struct.unpack_from(">I", target_rom, loff)[0]
                            w_lo = struct.unpack_from(">I", target_rom, off)[0]
                            op_hi = (w_hi >> 26) & 0x3F
                            op_lo = (w_lo >> 26) & 0x3F
                            hi_changed = w_hi != struct.unpack_from(">I", base_rom, loff)[0]
                            lo_changed = w_lo != w0
                            if (hi_changed or lo_changed) and op_hi == 0x0F and op_lo in lo_ops:
                                hi1 = w_hi & 0xFFFF
                                lo1 = w_lo & 0xFFFF
                                slo1 = lo1 - 0x10000 if (lo1 & 0x8000) else lo1
                                val1 = ((hi1 << 16) | lo1) if op_lo == 0x0D else (((hi1 << 16) + slo1) & 0xFFFFFFFF)
                                base_retail = (val0 - struct_off) & 0xFFFFFFFF
                                base_new = (val1 - struct_off) & 0xFFFFFFFF
                                info = {
                                    "field": field,
                                    "retail_addr": base_retail,
                                    "new_addr": base_new,
                                    "struct_offset": struct_off,
                                    "lui_va": lva,
                                    "lo_va": va,
                                }
                                if hi_changed:
                                    reloc_by_va[lva] = info
                                if lo_changed:
                                    reloc_by_va[va] = info
                                field_values[field].append(base_new)
                                field_retail[field] = base_retail
                if op0 in (0x09, 0x0D, 0x20, 0x21, 0x23, 0x24, 0x25) and rt0 in lui_state:
                    del lui_state[rt0]
            elif op0 == 0x00:
                rd0 = (w0 >> 11) & 0x1F
                fn0 = w0 & 0x3F
                # Preserve base register across array-index addition: addu $base, $base, $idx
                if fn0 == 0x21 and (rd0 == rs0 or rd0 == rt0) and (rd0 in lui_state):
                    pass
                elif rd0 in lui_state:
                    del lui_state[rd0]

            if clear_next:
                lui_state.clear()
                clear_next = False
            elif op0 in (0x02, 0x03):
                clear_next = True

    # Detect PTR_ANIM_* offset shifts in game code (addiu with same rs/rt whose retail
    # value matches a PTR_ANIM_* constant from assets/animationtable_data.h).
    if anim_offsets:
        for off in range(GAME_ROM, GAME_END, 4):
            va = GAME_VA + (off - GAME_ROM)
            if va in reloc_by_va:
                continue
            w0 = struct.unpack_from(">I", base_rom, off)[0]
            w1 = struct.unpack_from(">I", target_rom, off)[0]
            if w0 == w1:
                continue
            if ((w0 >> 26) & 0x3F) == 0x09 and ((w1 >> 26) & 0x3F) == 0x09 and (w0 >> 16) == (w1 >> 16):
                rs = (w0 >> 21) & 0x1F
                hi = 0
                for back in range(4, 0x40, 4):
                    if off - back < GAME_ROM:
                        break
                    pw = struct.unpack_from(">I", base_rom, off - back)[0]
                    if ((pw >> 26) & 0x3F) == 0x0F and ((pw >> 16) & 0x1F) == rs:
                        hi = pw & 0xFFFF
                        break
                lo0 = w0 & 0xFFFF
                slo0 = lo0 - 0x10000 if (lo0 & 0x8000) else lo0
                lo1 = w1 & 0xFFFF
                slo1 = lo1 - 0x10000 if (lo1 & 0x8000) else lo1
                v0 = ((hi << 16) + slo0) & 0xFFFFFFFF
                v1 = ((hi << 16) + slo1) & 0xFFFFFFFF
                if v0 in anim_offsets and abs(v1 - v0) <= 0x2000:
                    reloc_by_va[va] = {
                        "field": "anim_offset:%s" % anim_offsets[v0],
                        "retail_addr": v0,
                        "new_addr": v1,
                        "struct_offset": 0,
                        "lui_va": None,
                        "lo_va": va,
                    }

    derived_fields = {}
    for field, vals in sorted(field_values.items()):
        uniq = sorted(set(vals))
        derived_fields[field] = {
            "retail": "0x%08X" % field_retail[field],
            "new": "0x%08X" % uniq[0] if len(uniq) == 1 else ["0x%08X" % v for v in uniq],
            "new_int": uniq[0] if len(uniq) == 1 else uniq,
            "sites": len(vals),
            "consistent": len(uniq) == 1,
        }
    return reloc_by_va, derived_fields


def _match_known_patches(base_rom, target_rom, reloc_by_va):
    """Match exact word signatures and SHA-256 block digests against target_rom."""
    matched = {}  # va -> patch_name

    # 1. Exact word signatures
    for va, (patch_name, allowed_words) in KNOWN_PATCH_WORDS.items():
        off = _va_to_rom(va)
        if off is None:
            continue
        w0 = struct.unpack_from(">I", base_rom, off)[0]
        w1 = struct.unpack_from(">I", target_rom, off)[0]
        if w1 != w0 and w1 in allowed_words:
            matched[va] = patch_name

    # 2. Structural match for the 8 KiB split texture metadata table at 0x7F0E0D50..0x7F0E2D50
    split_code_hits = sum(
        1 for va, name in matched.items() if name == "ge_editor_image_split_meta_table"
    )
    if split_code_hits >= 10:
        for va in range(SPLIT_META_TABLE_VA_START, SPLIT_META_TABLE_VA_END, 4):
            off = _va_to_rom(va)
            if target_rom[off:off + 4] != base_rom[off:off + 4]:
                matched[va] = "ge_editor_image_split_meta_table"

    # 3. SHA-256 contiguous block signatures
    for patch_name, blocks in KNOWN_PATCH_BLOCKS.items():
        for start_va, word_count, digest in blocks:
            off = _va_to_rom(start_va)
            if off is None:
                continue
            chunk = target_rom[off:off + 4 * word_count]
            if hashlib.sha256(chunk).hexdigest()[:16] == digest:
                for i in range(word_count):
                    va = start_va + 4 * i
                    if va not in reloc_by_va and va not in matched:
                        if target_rom[off + 4 * i:off + 4 * i + 4] != base_rom[off + 4 * i:off + 4 * i + 4]:
                            matched[va] = patch_name

    return matched


def _check_data_segment(rom):
    """Verify the rzip-compressed data segment inflates and contains file_resource_table."""
    if len(rom) < DATA_END:
        return {"ok": False, "error": "ROM shorter than data segment"}
    try:
        data = zlib.decompressobj(-15).decompress(rom[DATA_ROM + 2:])
    except zlib.error as e:
        return {"ok": False, "error": "rzip inflate failed: %s" % e}
    rows = 0
    while FILES_AT + 12 * (rows + 1) <= len(data):
        idx = struct.unpack_from(">I", data, FILES_AT + 12 * rows)[0]
        if idx != rows:
            break
        rows += 1
        if rows > 4096:
            break
    if rows < 3:
        return {"ok": False, "inflated_bytes": len(data), "error": "file_resource_table not found at 0x252C4"}
    return {"ok": True, "inflated_bytes": len(data), "file_count": rows - 2}


def _count_changed_bytes(a, b, start, end):
    end_a = min(len(a), end)
    end_b = min(len(b), end)
    common = min(end_a, end_b)
    diff = 0
    if common > start:
        mv_a = memoryview(a)[start:common]
        mv_b = memoryview(b)[start:common]
        # Fast C-level byte diff in 64 KiB chunks via big-int XOR + bytes.count(0)
        for pos in range(0, common - start, 65536):
            sa = mv_a[pos:pos + 65536]
            sb = mv_b[pos:pos + 65536]
            if sa != sb:
                n = len(sa)
                xor_bytes = (int.from_bytes(sa, "little") ^ int.from_bytes(sb, "little")).to_bytes(n, "little")
                diff += n - xor_bytes.count(0)
    diff += abs(end_a - end_b)
    return diff


def audit_rom_bytes(base_z64, target_z64, name="", input_kind="rom", target_order="z64",
                    layouts=None, anim_offsets=None, symbols_path=None):
    """Run a complete audit of target_z64 against retail base_z64."""
    base_hdr = parse_header(base_z64)
    target_hdr = parse_header(target_z64)

    reasons = []
    if not is_retail_us_goldeneye(base_hdr):
        reasons.append(
            "base ROM is not retail GoldenEye 007 (USA / NGEE, 12 MiB, CRC %s)" % RETAIL_CRC
        )

    data_check = _check_data_segment(target_z64)
    if not data_check["ok"]:
        reasons.append("target data segment invalid: %s" % data_check["error"])

    if len(target_z64) < BANKS_ROM:
        reasons.append("target ROM is smaller than GoldenEye's code/data segments (%d bytes)" % len(target_z64))

    max_len = max(len(base_z64), len(target_z64))
    regions = {
        "header": {
            "rom_start": "0x%06X" % HEADER_ROM,
            "rom_end": "0x%06X" % HEADER_END,
            "bytes_changed": _count_changed_bytes(base_z64, target_z64, HEADER_ROM, HEADER_END),
        },
        "boot_code": {
            "rom_start": "0x%06X" % BOOT_ROM,
            "rom_end": "0x%06X" % BOOT_END,
            "bytes_changed": _count_changed_bytes(base_z64, target_z64, BOOT_ROM, BOOT_END),
        },
        "data_segment": {
            "rom_start": "0x%06X" % DATA_ROM,
            "rom_end": "0x%06X" % DATA_END,
            "bytes_changed": _count_changed_bytes(base_z64, target_z64, DATA_ROM, DATA_END),
        },
        "game_code": {
            "rom_start": "0x%06X" % GAME_ROM,
            "rom_end": "0x%06X" % GAME_END,
            "bytes_changed": _count_changed_bytes(base_z64, target_z64, GAME_ROM, GAME_END),
        },
        "file_banks_and_tail": {
            "rom_start": "0x%06X" % BANKS_ROM,
            "rom_end": "0x%06X" % max_len,
            "bytes_changed": _count_changed_bytes(base_z64, target_z64, BANKS_ROM, max_len),
        },
    }

    if reasons:
        return {
            "name": name,
            "input_kind": input_kind,
            "target_order": target_order,
            "tier": "Unsupported",
            "reasons": reasons,
            "base": base_hdr,
            "target": target_hdr,
            "data_segment_check": data_check,
            "regions": regions,
            "symbols_source": None,
            "counts": {
                "boot_words": 0, "game_words": 0, "total_words": 0,
                "known_patch": 0, "relocation": 0, "hook": 0, "unknown": 0,
            },
            "known_patches": {},
            "relocations": {},
            "hooks": [],
            "words": [],
        }

    if layouts is None:
        layouts = parse_g_layouts()
    if anim_offsets is None:
        anim_offsets = load_anim_offsets()
    retail_targets = build_retail_targets(layouts)
    sym_ranges, sym_source = load_symbol_table(base_z64, symbols_path=symbols_path)

    reloc_by_va, derived_fields = _find_lui_lo16_relocations(
        base_z64, target_z64, retail_targets, anim_offsets
    )
    known_by_va = _match_known_patches(base_z64, target_z64, reloc_by_va)

    words = []
    hooks = []
    known_counts = defaultdict(int)
    cat_counts = {"known_patch": 0, "relocation": 0, "hook": 0, "unknown": 0}
    boot_words = 0
    game_words = 0

    for region_name, rstart, rend, vbase in (
        ("boot", BOOT_ROM, BOOT_END, BOOT_VA),
        ("game", GAME_ROM, GAME_END, GAME_VA),
    ):
        for off in range(rstart, rend, 4):
            w0 = struct.unpack_from(">I", base_z64, off)[0]
            w1 = struct.unpack_from(">I", target_z64, off)[0]
            if w0 == w1:
                continue
            va = vbase + (off - rstart)
            if region_name == "boot":
                boot_words += 1
            else:
                game_words += 1

            old_asm = decode_mips(w0, va)
            new_asm = decode_mips(w1, va)
            fn_name = lookup_function(sym_ranges, va)

            # Check if this word is an external j/jal hook
            op1 = (w1 >> 26) & 0x3F
            ext_target = None
            if op1 in (0x02, 0x03):
                tgt = (va & 0xF0000000) | ((w1 & 0x03FFFFFF) << 2)
                if not _is_retail_code_va(tgt):
                    ext_target = tgt

            if va in reloc_by_va:
                category = "relocation"
                rinfo = reloc_by_va[va]
                detail = "%s: 0x%08X -> 0x%08X" % (
                    rinfo["field"], rinfo["retail_addr"], rinfo["new_addr"]
                )
            elif va in known_by_va:
                category = "known_patch"
                detail = known_by_va[va]
                known_counts[detail] += 1
            elif ext_target is not None:
                category = "hook"
                detail = "%s 0x%08X" % ("j" if op1 == 0x02 else "jal", ext_target)
            else:
                category = "unknown"
                detail = ""

            if ext_target is not None:
                hooks.append({
                    "region": region_name,
                    "va": "0x%08X" % va,
                    "rom_offset": "0x%06X" % off,
                    "mnemonic": "j" if op1 == 0x02 else "jal",
                    "target": "0x%08X" % ext_target,
                    "known_patch": known_by_va.get(va),
                    "function": fn_name,
                })

            cat_counts[category] += 1
            words.append({
                "region": region_name,
                "rom_offset": "0x%06X" % off,
                "va": "0x%08X" % va,
                "old": "0x%08X" % w0,
                "new": "0x%08X" % w1,
                "old_asm": old_asm,
                "new_asm": new_asm,
                "category": category,
                "detail": detail,
                "function": fn_name,
            })

    if cat_counts["unknown"] == 0 and cat_counts["hook"] == 0:
        tier = "Full"
        tier_notes = ["All boot and game code changes are known patches or layout relocations."]
    else:
        tier = "Playable"
        tier_notes = []
        if cat_counts["hook"]:
            tier_notes.append("%d unrecognised external j/jal hook(s) present." % cat_counts["hook"])
        if cat_counts["unknown"]:
            tier_notes.append("%d unrecognised boot/game code word(s) present." % cat_counts["unknown"])

    # Also report the <0x100000 breakdown explicitly for quick comparison with legacy scans
    game_below_1m = [w for w in words if w["region"] == "game" and int(w["rom_offset"], 16) < 0x100000]

    return {
        "name": name,
        "input_kind": input_kind,
        "target_order": target_order,
        "tier": tier,
        "reasons": tier_notes,
        "base": base_hdr,
        "target": target_hdr,
        "data_segment_check": data_check,
        "regions": regions,
        "symbols_source": sym_source,
        "counts": {
            "boot_words": boot_words,
            "game_words": game_words,
            "game_words_below_0x100000": len(game_below_1m),
            "total_words": boot_words + game_words,
            "known_patch": cat_counts["known_patch"],
            "relocation": cat_counts["relocation"],
            "hook": cat_counts["hook"],
            "unknown": cat_counts["unknown"],
            "external_hooks_total": len(hooks),
        },
        "known_patches": dict(sorted(known_counts.items())),
        "relocations": derived_fields,
        "hooks": hooks,
        "words": words,
    }


def audit_file(base_z64, target_path, layouts=None, anim_offsets=None, symbols_path=None):
    """Audit a single ROM, patch (.xdelta/.bps/.ips), or zip archive.
    Returns a list of report dicts (one per patch inside a zip, or one for a file)."""
    p = Path(target_path)
    raw = p.read_bytes()

    if raw[:4] == b"PK\x03\x04":
        reports = []
        with zipfile.ZipFile(p, "r") as zf:
            patch_exts = (".xdelta", ".vcdiff", ".bps", ".ips", ".z64", ".v64", ".n64")
            members = [
                m for m in zf.namelist()
                if not m.endswith("/") and m.lower().endswith(patch_exts)
            ]
            if not members:
                return [{
                    "name": p.name,
                    "input_kind": "zip",
                    "tier": "Unsupported",
                    "reasons": ["zip archive contains no .xdelta/.bps/.ips or N64 ROM files"],
                    "counts": {"boot_words": 0, "game_words": 0, "total_words": 0,
                               "known_patch": 0, "relocation": 0, "hook": 0, "unknown": 0},
                }]
            for member in members:
                label = "%s::%s" % (p.name, member)
                try:
                    target_z64, kind, order = apply_patch_bytes(base_z64, zf.read(member), label=label)
                    reports.append(audit_rom_bytes(
                        base_z64, target_z64, name=label, input_kind="zip/%s" % kind,
                        target_order=order, layouts=layouts, anim_offsets=anim_offsets,
                        symbols_path=symbols_path,
                    ))
                except Exception as e:
                    reports.append({
                        "name": label,
                        "input_kind": "zip",
                        "tier": "Unsupported",
                        "reasons": [str(e)],
                        "counts": {"boot_words": 0, "game_words": 0, "total_words": 0,
                                   "known_patch": 0, "relocation": 0, "hook": 0, "unknown": 0},
                    })
        return reports

    try:
        target_z64, kind, order = apply_patch_bytes(base_z64, raw, label=p.name)
    except Exception as e:
        return [{
            "name": p.name,
            "input_kind": "error",
            "tier": "Unsupported",
            "reasons": [str(e)],
            "counts": {"boot_words": 0, "game_words": 0, "total_words": 0,
                       "known_patch": 0, "relocation": 0, "hook": 0, "unknown": 0},
        }]

    return [audit_rom_bytes(
        base_z64, target_z64, name=p.name, input_kind=kind, target_order=order,
        layouts=layouts, anim_offsets=anim_offsets, symbols_path=symbols_path,
    )]


# ------------------------------------------------------------------ convert
#
# A "rom" mod pack (docs/rom-hack-converter.md): mod.json, the hack's patch,
# and rom/layout.json, the layout the game plays the patched cartridge by:
# GoldenEye's own row (g_Layouts[0]) with the fields this hack moved. The
# game builds the cartridge from the player's ge.z64 and checks it against
# the SHA-256s here. No ROM bytes go in a pack: report.json keeps the
# audit's counts and addresses, not its changed words.

class ConvertError(ValueError):
    pass


# Tables convert follows when the code moved them: it measures each one's
# size or row count from the hack's own bytes (tools/gevr_romhack_measure.py).
CONVERT_RELOCATIONS = {
    "imagesrom", "images", "rarelogo", "animdata", "globalimages", "memstrings", "animtable1", "animtable2",
    "chrs", "props", "explosions", "hats", "mpchars",
} | {"raw[%d].rom" % i for i in range(8)}

# GoldenEye's segments by ROM address and size (port/src/gevr_rom_manifest.c)
RETAIL_ANIMDATA = 0x0028E980
RETAIL_GLOBALIMAGES = (0x0029D160, 2760)

LAYOUT_FORMAT = 1


def inflate_data_segment(rom):
    try:
        return zlib.decompressobj(-15).decompress(rom[DATA_ROM + 2:])
    except zlib.error as e:
        raise ConvertError("the data segment doesn't inflate: %s" % e)


def count_images(data, images_vram, stride, mask):
    """Rows up to the 0xFFFF size that ends GoldenEye's image table (initimages.c)."""
    off = images_vram - DATA_VRAM
    if off < 0:
        raise ConvertError("the image table at 0x%08X is outside the data segment" % images_vram)
    for n in range(4097):
        if off + 4 > len(data):
            break
        if struct.unpack_from(">I", data, off)[0] & mask == 0xFFFF:
            return n
        off += stride
    raise ConvertError("the image table at 0x%08X has no end within 4096 rows" % images_vram)


def image_bank_bytes(data, images_vram, stride, mask, count):
    off = images_vram - DATA_VRAM
    return sum(struct.unpack_from(">I", data, off + stride * i)[0] & mask for i in range(count))


def albank_samples_end(ctl):
    """How far into its sample bank a libultra ALBankFile's wave tables reach."""
    def u32(o):
        if o < 0 or o + 4 > len(ctl):
            raise ConvertError("a sound bank reads past its end")
        return struct.unpack_from(">I", ctl, o)[0]

    def s16(o):
        if o < 0 or o + 2 > len(ctl):
            raise ConvertError("a sound bank reads past its end")
        return struct.unpack_from(">h", ctl, o)[0]

    if s16(0) != 0x4231:
        raise ConvertError("a sound bank isn't a libultra bank file ('B1')")
    end = 0
    for b in range(s16(2)):
        bank = u32(4 + 4 * b)
        insts = [u32(bank + 12 + 4 * i) for i in range(s16(bank))] + [u32(bank + 8)]
        for inst in insts:
            if not inst:
                continue
            for s in range(s16(inst + 14)):
                wave = u32(u32(inst + 16 + 4 * s) + 8)
                end = max(end, u32(wave) + u32(wave + 4))
    return end


def music_end(sbk):
    if len(sbk) < 4:
        raise ConvertError("the music table is empty")
    count = struct.unpack_from(">H", sbk, 0)[0]
    if 4 + 8 * count > len(sbk):
        raise ConvertError("the music table reads past its end")
    return max([struct.unpack_from(">I", sbk, 4 + 8 * i)[0] + struct.unpack_from(">H", sbk, 4 + 8 * i + 6)[0]
                for i in range(count)] or [0])


# measured per hack from its tables (measure_tables) and its code (measure_code)
TABLE_FIELDS = ("chrs", "numchrs", "props", "numprops", "explosions", "hats", "hatfirst", "hatcount",
                "mpchars", "mpcharcount", "headpools", "headmask", "headwomen", "footsteps", "aihooks",
                "randomtracks", "memstrings", "animtable1", "animtable2", "rarelogo", "animdata",
                "globalimages", "globalbytes")
CODE_FIELDS = ("bond", "heldprops", "nummissions", "creditsafter", "advancebelow", "watchtint", "maleheads",
               "nolaser", "titlebody", "titlehead", "itemas", "bgcradle", "bgdam", "gadgetuse", "autogunmask",
               "glasspen", "timedcase", "caseammo", "buttmelee", "cars", "bonusmissions")
_BASE_CODE = {}


def _has_none(v):
    return v is None or isinstance(v, list) and any(_has_none(x) for x in v)


def derive_layout(base, target, rep, layouts=None):
    """The fields of rom/layout.json, as ({title, code, crc}, {key: value}, notes): every field the
    hack changed from GoldenEye's row, measured from its bytes. notes: fields convert couldn't read,
    which play as GoldenEye's. ConvertError when the hack can't be described at all."""
    import gevr_romhack_measure as measure

    layouts = layouts or parse_g_layouts()
    ge = layouts.get("ge")
    if not ge:
        raise ConvertError("couldn't read GoldenEye's row from port/src/gevr_romlayout.c")
    rows = measure.layout_rows()
    ge_row = rows["ge"]
    moved = {}
    for field, info in rep["relocations"].items():
        if not info.get("consistent", False):
            raise ConvertError("its code moves %s to more than one place" % field)
        if field not in CONVERT_RELOCATIONS:
            raise ConvertError("it moves %s, which convert can't follow yet" % field)
        moved[field] = info["new_int"]
    notes = []

    hdr = parse_header(target)
    romsize = len(target)
    out = {"romsize": romsize}
    four = "ge_editor_image_row_4byte" in rep["known_patches"]
    stride, mask = (4, 0x7FFFFF) if four else (8, 0xFFFFFF)
    images = moved.get("images", ge["images"])
    imagesrom = moved.get("imagesrom", ge["imagesrom"])
    data = inflate_data_segment(target)
    try:
        tables = measure.measure_tables(base, target, data, rep)
    except (measure.MeasureError, AssertionError) as e:
        raise ConvertError("its tables don't read: %s" % e)
    numimages = count_images(data, images, stride, mask)
    bank = image_bank_bytes(data, images, stride, mask, numimages)
    if not numimages or imagesrom + bank > romsize:
        raise ConvertError("its images (%d, %d bytes from 0x%X) don't fit the cartridge" % (numimages, bank, imagesrom))
    if images != ge["images"]:
        out["images"] = images
    out.update(imagesrom=imagesrom, numimages=numimages, imagestride=stride, imagemask=mask)

    # the banks: where the code says, as big as their own headers say (16-byte
    # rounding, never into the next bank: the rows measured by hand agree)
    starts = [moved.get("raw[%d].rom" % i, ge["raw"][i][0]) for i in range(8)]
    fences = sorted(set(starts + [imagesrom, romsize]
                        + [moved[f] for f in ("animdata", "globalimages", "rarelogo") if f in moved]
                        + [p[1] for p in tables["pieces"]]))

    def fence(at):
        return min(f for f in fences if f > at)

    raw = []
    for i in range(8):
        at, size = starts[i], ge["raw"][i][1]
        raw.append([at, min(size, fence(at) - at)])
    # the gunbarrel: as long as the code's load says (its DMA length, rounded up to 16:
    # Goldfinger's reads 10 bytes of padding), never past GoldenEye's file where it kept that
    gb_at, gb_size = ge["raw"][7]
    barrel = measure.gunbarrel_bytes(base, target, raw[7][0])
    if barrel is None:
        raise ConvertError("its gunbarrel load (7F008E18) isn't GoldenEye's code")
    if target[raw[7][0]:raw[7][0] + gb_size] == base[gb_at:gb_at + gb_size]:
        barrel = min(barrel, gb_size)
    raw[7][1] = min(barrel, romsize - raw[7][0])
    for ctl, tbl in ((2, 3), (5, 6)):
        need = albank_samples_end(target[raw[ctl][0]:raw[ctl][0] + raw[ctl][1]])
        raw[tbl][1] = min((need + 15) & ~15, fence(raw[tbl][0]) - raw[tbl][0])
        if raw[tbl][1] < need:
            raise ConvertError("sound bank %d's samples run into the next bank" % tbl)
    need = music_end(target[raw[4][0]:raw[4][0] + fence(raw[4][0]) - raw[4][0]])
    raw[4][1] = min((need + 15) & ~15, fence(raw[4][0]) - raw[4][0])
    if raw[4][1] < need:
        raise ConvertError("the music runs into the next bank")
    if raw != [list(p) for p in ge["raw"]]:
        out["raw"] = raw

    # the tables and segments the binder reads, then what the port takes from the hack's code
    if tables["pieces"]:
        out["pieces"] = tables["pieces"]
    for field in TABLE_FIELDS:
        v = tables[field]
        if v is None:
            raise ConvertError("its %s table doesn't read" % field)
        if v != measure.shaped(ge_row[field], v):
            out[field] = v
    if out.get("numchrs", ge_row["numchrs"]) == 0 or out.get("numprops", ge_row["numprops"]) == 0:
        raise ConvertError("its character or prop table is empty")
    key = hashlib.sha256(base).digest()
    if key not in _BASE_CODE:
        _BASE_CODE[key] = measure.measure_code(base, base)
    retail = _BASE_CODE[key]
    try:
        code = measure.measure_code(base, target, data)
    except Exception as e:  # the interpreter gives up on code it can't follow
        raise ConvertError("its code doesn't read: %s" % e)
    for field in CODE_FIELDS:
        v = code[field]
        if _has_none(v):
            notes.append(field)
        elif v != retail[field]:
            out[field] = v
    head = {"title": hdr["title"], "code": hdr["code"], "crc": hdr["crc"]}
    return head, out, notes


# addresses and sizes read best in hex, as the C rows write them; counts, item and body
# numbers in decimal
HEX_FIELDS = {"romsize", "images", "imagesrom", "imagemask", "chrs", "props", "explosions", "hats", "mpchars",
              "headpools", "randomtracks", "memstrings", "animtable1", "animtable2", "rarelogo", "animdata",
              "globalimages", "globalbytes", "raw", "pieces"}


def _hexed(key, value):
    if isinstance(value, list):
        return [_hexed(key, v) for v in value]
    return "0x%x" % value if key in HEX_FIELDS else value


def _layout_json(layout):
    text = json.dumps(layout, indent=2)
    # a bank, piece or row of numbers to a line
    return re.sub(r'\[\s+((?:"0x[0-9a-f]+"|-?\d+)(?:,\s+(?:"0x[0-9a-f]+"|-?\d+))*)\s+\]',
                  lambda m: "[" + re.sub(r",\s+", ", ", m.group(1)) + "]", text) + "\n"


def _slug(text):
    s = re.sub(r"[^a-z0-9]+", "-", text.lower()).strip("-")
    return s[:GEVR_MOD_ID_MAX].strip("-") or "rom-hack"


GEVR_MOD_ID_MAX = 32
PATCH_EXTS = (".xdelta", ".vcdiff", ".bps", ".ips")


ROM_EXTS = (".z64", ".v64", ".n64")


def _release_version(path):
    """The version a release's file or folder name gives ("MarioCharactersV3.17", "TND64_V4",
    "GE with Mario Characters v2.001/..."): a tuple to compare, None when it names none. After
    the first dot, digits are a decimal fraction (3.05 < 3.1 < 3.17)."""
    for part in reversed(Path(path).parts):
        m = re.search(r"[vV](\d+)((?:\.\d+)*)", Path(part).stem if part == Path(path).name else part)
        if m:
            return (int(m.group(1)),) + tuple(float("0." + x) for x in m.group(2).split(".")[1:])
    return None


def choose_release(members, pick=None):
    """The one patch or ROM convert takes from a download holding several (n64vault's TND64 zip
    has eleven, Mario Characters' nine): pick (a part of its path) when given, else the newest
    release outside an archived_releases folder, newest by the versions in the names when every
    one gives one, else by the zip's dates. ConvertError listing them when that's a tie."""
    if pick:
        chosen = [m for m in members if pick.lower() in m.filename.lower()]
        if len(chosen) != 1:
            raise ConvertError("--pick %r matches %d of: %s" % (pick, len(chosen), ", ".join(m.filename for m in members)))
        return chosen[0]
    current = [m for m in members if "archive" not in m.filename.lower()] or members
    if len(current) == 1:
        return current[0]
    versions = [_release_version(m.filename) for m in current]
    keys = versions if None not in versions else [m.date_time for m in current]
    best = max(keys)
    newest = [m for m, k in zip(current, keys) if k == best]
    if len(newest) != 1:
        raise ConvertError("it holds %d releases that are equally new (%s); choose one with --pick"
                           % (len(newest), ", ".join(m.filename for m in newest)))
    return newest[0]


def read_patch(path, base_z64=None, pick=None, chosen=None):
    """The hack's patch and its file name, from a loose patch or ROM, or one of them in a zip
    (choose_release). A patched ROM becomes a BPS patch made against base_z64 (the player's
    retail ROM): a pack carries only a patch, never cartridge bytes. chosen, a list, gets the
    zip member's path and the others it could have taken."""
    p = Path(path)
    raw = p.read_bytes()
    name = p.name
    if raw[:4] == b"PK\x03\x04":
        with zipfile.ZipFile(p) as z:
            members = [m for m in z.infolist() if m.filename.lower().endswith(PATCH_EXTS + ROM_EXTS)]
            if not members:
                raise ConvertError("%s holds no .xdelta, .bps or .ips patch, or N64 ROM" % p.name)
            member = choose_release(members, pick)
            if chosen is not None:
                chosen.extend([member.filename] + [m.filename for m in members if m is not member])
            raw, name = z.read(member), Path(member.filename).name
    if payload_is_rom(raw):
        if base_z64 is None:
            raise ConvertError("%s is a cartridge; convert needs the retail ROM to make its patch" % name)
        target, _ = normalise_rom_order(raw)
        if target == base_z64:
            raise ConvertError("%s is the retail ROM itself, not a hack" % name)
        return make_bps(base_z64, target), Path(name).stem + ".bps"
    if not name.lower().endswith(PATCH_EXTS):
        raise ConvertError("%s isn't a .xdelta, .bps or .ips patch, or a .z64/.v64/.n64 ROM" % name)
    return raw, name


def build_pack(base_z64, patch, patch_name, meta, layouts=None):
    """{path: bytes} for the pack, and the audit report (its "unread": layout fields convert couldn't
    read, which play as GoldenEye's). ConvertError when it can't be a pack. A Playable hack makes
    one too: the port plays its data with GoldenEye's code, and the report says what of its own
    code won't run."""
    base_hdr = parse_header(base_z64)
    if not is_retail_us_goldeneye(base_hdr):
        raise ConvertError("the base isn't the retail USA GoldenEye 007 (12 MB, CRC %s)" % RETAIL_CRC)
    if payload_is_rom(patch):
        raise ConvertError("that's a cartridge, not a patch: a pack carries only the patch")
    target, kind, order = apply_patch_bytes(base_z64, patch, label=patch_name)
    if "base=z64" not in kind and kind != "ips" or order != "z64":
        raise ConvertError("the patch was made against a byte-swapped ROM (%s), which packs don't take yet" % kind)
    rep = audit_rom_bytes(base_z64, target, name=patch_name, input_kind=kind, target_order=order,
                          layouts=layouts, anim_offsets=load_anim_offsets())
    if rep["tier"] == "Unsupported":
        raise ConvertError("; ".join(rep.get("reasons") or ["unsupported"]))
    head, fields, unread = derive_layout(base_z64, target, rep, layouts)
    rep["unread"] = unread
    ext = Path(patch_name).suffix.lower()
    stored = "patch" + (".xdelta" if ext == ".vcdiff" else ext)
    layout = {
        "format": LAYOUT_FORMAT,
        "name": meta["title"],
        "patch": stored,
        "sourceSha256": base_hdr["sha256"],
        "targetSha256": hashlib.sha256(target).hexdigest(),
        "title": head["title"],
        "code": head["code"],
        "crc": head["crc"],
    }
    layout.update({k: _hexed(k, v) for k, v in fields.items()})
    layout["_converter"] = "tools/gevr_romhack.py convert"
    layout["_tier"] = rep["tier"]
    manifest = {
        "format": 1,
        "id": meta["id"],
        "title": meta["title"],
        "by": meta["by"],
        "version": meta["version"],
        "api": 1,
        "kind": "rom",
        "base": "ge",
        "coop": True,
    }
    if meta.get("site"):
        manifest["site"] = meta["site"]
    report = {k: rep[k] for k in ("tier", "reasons", "counts", "known_patches", "relocations", "hooks", "unread")}
    report["patch"] = {"file": patch_name, "applied_as": kind}
    features = {"known_patches": sorted(rep["known_patches"]), "imagerows": fields["imagestride"]}
    files = {
        "mod.json": (json.dumps(manifest, indent=2) + "\n").encode(),
        "rom/layout.json": _layout_json(layout).encode(),
        "rom/" + stored: patch,
        "rom/report.json": (json.dumps(report, indent=2) + "\n").encode(),
        "rom/features.json": (json.dumps(features, indent=2) + "\n").encode(),
    }
    listing = "".join("%s  %s\n" % (hashlib.sha256(files[k]).hexdigest(), k) for k in sorted(files))
    files["files.sha256"] = listing.encode()
    return files, rep


def payload_is_rom(data):
    return data[:4] in (Z64_MAGIC, V64_MAGIC, N64_MAGIC)


def cmd_convert(args):
    base_z64, _ = normalise_rom_order(Path(args.base).read_bytes())
    try:
        chosen = []
        patch, name = read_patch(args.patch, base_z64, pick=args.pick, chosen=chosen)
        if len(chosen) > 1:
            print("%s: took %s; --pick chooses another of: %s" % (Path(args.patch).name, chosen[0],
                                                                   ", ".join(chosen[1:])))
        title = args.title or Path(name).stem
        meta = {"id": args.id or _slug(title), "title": title, "by": args.by, "version": args.version,
                "site": args.site}
        if not re.fullmatch(r"[a-z0-9](?:[a-z0-9-]{0,30}[a-z0-9])?", meta["id"]):
            raise ConvertError("--id must be lower-case letters, digits and '-', up to 32")
        for key in ("title", "by"):
            if not meta[key] or len(meta[key]) > 48 or not all(0x20 <= ord(c) < 0x7F for c in meta[key]):
                raise ConvertError("--%s must be 1 to 48 plain ASCII characters" % key)
        if meta["site"] and not meta["site"].startswith("https://"):
            raise ConvertError("--site must be an https:// address")
        files, rep = build_pack(base_z64, patch, name, meta)
    except ConvertError as e:
        print("convert: %s" % e, file=sys.stderr)
        return 1
    out = Path(args.out)
    if out.suffix.lower() == ".zip":
        with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
            for k in sorted(files):
                z.writestr(k, files[k])
    else:
        for k, v in files.items():
            (out / k).parent.mkdir(parents=True, exist_ok=True)
            (out / k).write_bytes(v)
    print("%s: tier %s, pack %s (%s)" % (name, rep["tier"], meta["id"], out))
    if rep["tier"] != "Full":
        print("  some of its own code won't run: the port plays a hack's levels, models and tables with "
              "GoldenEye's code and the hack patches it knows (%s)" % " ".join(rep["reasons"]))
    if rep["unread"]:
        print("  couldn't read %s; those play as GoldenEye's" % ", ".join(rep["unread"]))
    return 0


# ------------------------------------------------------------ text formatting

def format_report_text(rep, all_words=False):
    lines = []
    lines.append("=== ROM Hack Audit: %s ===" % rep.get("name", "<unnamed>"))
    lines.append("Tier         : %s" % rep["tier"])
    for r in rep.get("reasons", []):
        lines.append("  note       : %s" % r)
    if "target" not in rep:
        return "\n".join(lines)

    b = rep["base"]
    t = rep["target"]
    lines.append("Input        : %s (target byte order: %s)" % (rep["input_kind"], rep["target_order"]))
    lines.append("Base ROM     : %d bytes (%.1f MiB), title=%r, code=%r, crc=%s" % (
        b["size"], b["size"] / 1048576.0, b["title"], b["code"], b["crc"]
    ))
    lines.append("Target ROM   : %d bytes (%.1f MiB), title=%r, code=%r, crc=%s" % (
        t["size"], t["size"] / 1048576.0, t["title"], t["code"], t["crc"]
    ))
    dc = rep["data_segment_check"]
    if dc["ok"]:
        lines.append("Data segment : OK (inflated %d bytes, %d files in file_resource_table)" % (
            dc["inflated_bytes"], dc["file_count"]
        ))
    else:
        lines.append("Data segment : INVALID (%s)" % dc.get("error", ""))
    lines.append("Symbols      : %s" % rep.get("symbols_source"))

    lines.append("")
    lines.append("Bytes changed by region:")
    for rname, rinfo in rep["regions"].items():
        lines.append("  %-20s %s..%s : %10d bytes" % (
            rname, rinfo["rom_start"], rinfo["rom_end"], rinfo["bytes_changed"]
        ))

    c = rep["counts"]
    lines.append("")
    lines.append("Code word classification (boot=%d, game=%d, total=%d):" % (
        c["boot_words"], c["game_words"], c["total_words"]
    ))
    lines.append("  (a) known_patch : %d" % c["known_patch"])
    lines.append("  (b) relocation  : %d" % c["relocation"])
    lines.append("  (c) hook        : %d (external j/jal total incl. known patches: %d)" % (
        c["hook"], c.get("external_hooks_total", c["hook"])
    ))
    lines.append("  (d) unknown     : %d" % c["unknown"])

    if rep["known_patches"]:
        lines.append("")
        lines.append("Known patches detected:")
        for pname, cnt in rep["known_patches"].items():
            lines.append("  %-34s : %d words" % (pname, cnt))

    if rep["relocations"]:
        lines.append("")
        lines.append("Derived layout relocations:")
        for field, info in rep["relocations"].items():
            status = "" if info["consistent"] else " [CONFLICT]"
            lines.append("  %-16s : %s -> %s (%d site%s)%s" % (
                field, info["retail"], info["new"], info["sites"],
                "" if info["sites"] == 1 else "s", status
            ))

    if rep["hooks"]:
        lines.append("")
        lines.append("External hooks (j/jal outside retail boot/game ranges):")
        for h in rep["hooks"]:
            fn = " [%s]" % h["function"] if h["function"] else ""
            kp = " (known: %s)" % h["known_patch"] if h["known_patch"] else ""
            lines.append("  %s %s (rom %s): %-3s %s%s%s" % (
                h["region"], h["va"], h["rom_offset"], h["mnemonic"], h["target"], fn, kp
            ))

    words = rep["words"]
    if words:
        lines.append("")
        lines.append("Changed code words:")
        split_table_skipped = 0
        non_table_count = sum(
            1 for w in words
            if not (w["category"] == "known_patch"
                    and w["detail"] == "ge_editor_image_split_meta_table"
                    and SPLIT_META_TABLE_VA_START <= int(w["va"], 16) < SPLIT_META_TABLE_VA_END)
        )
        omit_known = (not all_words) and (non_table_count > 250)
        known_skipped = 0
        for w in words:
            va_int = int(w["va"], 16)
            if (not all_words
                    and w["category"] == "known_patch"
                    and w["detail"] == "ge_editor_image_split_meta_table"
                    and SPLIT_META_TABLE_VA_START <= va_int < SPLIT_META_TABLE_VA_END):
                split_table_skipped += 1
                continue
            if omit_known and w["category"] == "known_patch":
                known_skipped += 1
                continue
            fn = " [%s]" % w["function"] if w["function"] else ""
            det = " (%s)" % w["detail"] if w["detail"] else ""
            lines.append("  %-4s %s: %s -> %s  %-26s -> %-26s  %-11s%s%s" % (
                w["region"], w["va"], w["old"], w["new"],
                w["old_asm"], w["new_asm"], w["category"], det, fn
            ))
        if split_table_skipped:
            lines.append("  ... (%d split texture metadata table words at 0x%08X..0x%08X omitted; use --all-words or --json)" % (
                split_table_skipped, SPLIT_META_TABLE_VA_START, SPLIT_META_TABLE_VA_END
            ))
        if known_skipped:
            lines.append("  ... (%d known_patch words omitted from text table; use --all-words or --json)" % known_skipped)

    return "\n".join(lines)


def format_batch_table(reports):
    lines = []
    hdr = "%-40s %-11s %6s %6s %6s %6s %6s %6s" % (
        "Input", "Tier", "Boot", "Game", "Known", "Reloc", "Hook", "Unk"
    )
    lines.append(hdr)
    lines.append("-" * len(hdr))
    for rep in reports:
        c = rep.get("counts", {})
        name = rep.get("name", "")
        if len(name) > 40:
            name = "..." + name[-37:]
        lines.append("%-40s %-11s %6d %6d %6d %6d %6d %6d" % (
            name,
            rep.get("tier", "Unsupported"),
            c.get("boot_words", 0),
            c.get("game_words", 0),
            c.get("known_patch", 0),
            c.get("relocation", 0),
            c.get("hook", 0),
            c.get("unknown", 0),
        ))
    return "\n".join(lines)


# ----------------------------------------------------------------------- CLI

def cmd_audit(args):
    base_raw = Path(args.base).read_bytes()
    try:
        base_z64, _order = normalise_rom_order(base_raw)
    except ValueError as e:
        rep = {
            "name": Path(args.base).name,
            "tier": "Unsupported",
            "reasons": ["base ROM invalid: %s" % e],
            "counts": {"boot_words": 0, "game_words": 0, "total_words": 0,
                       "known_patch": 0, "relocation": 0, "hook": 0, "unknown": 0},
        }
        out = json.dumps(rep, indent=2) if args.json else format_report_text(rep)
        print(out)
        return 1

    layouts = parse_g_layouts()
    anim_offsets = load_anim_offsets()

    if args.batch:
        batch_dir = Path(args.batch)
        if not batch_dir.is_dir():
            raise SystemExit("error: --batch path is not a directory: %s" % batch_dir)
        base_resolved = Path(args.base).resolve()
        exts = {".xdelta", ".vcdiff", ".bps", ".ips", ".zip", ".z64", ".v64", ".n64"}
        candidates = sorted(
            p for p in batch_dir.rglob("*")
            if p.is_file() and p.suffix.lower() in exts and p.resolve() != base_resolved
        )
        all_reports = []
        for cand in candidates:
            all_reports.extend(audit_file(
                base_z64, cand, layouts=layouts, anim_offsets=anim_offsets,
                symbols_path=args.symbols,
            ))
        out = json.dumps(all_reports, indent=2) if args.json else format_batch_table(all_reports)
    else:
        if not args.target:
            raise SystemExit("error: supply a patch/ROM path or --batch <dir>")
        reports = audit_file(
            base_z64, args.target, layouts=layouts, anim_offsets=anim_offsets,
            symbols_path=args.symbols,
        )
        if args.json:
            payload = reports[0] if len(reports) == 1 else reports
            out = json.dumps(payload, indent=2)
        else:
            out = "\n\n".join(format_report_text(r, all_words=args.all_words) for r in reports)

    if args.out:
        Path(args.out).write_text(out + "\n", encoding="utf-8")
    else:
        print(out)
    return 0


def main(argv=None):
    ap = argparse.ArgumentParser(description="GoldenEye VR N64 ROM hack audit tool")
    sub = ap.add_subparsers(dest="command", required=True)

    ap_audit = sub.add_parser("audit", help="audit a ROM hack patch or patched ROM against retail USA GoldenEye")
    ap_audit.add_argument("base", help="path to retail GoldenEye 007 (USA / NGEE) ROM (.z64/.v64/.n64)")
    ap_audit.add_argument("target", nargs="?", default=None,
                          help="path to patch (.xdelta/.bps/.ips/.zip) or patched ROM (.z64/.v64/.n64)")
    ap_audit.add_argument("--batch", default=None, help="audit every patch/zip/ROM in this directory")
    ap_audit.add_argument("--json", action="store_true", help="emit JSON report")
    ap_audit.add_argument("--all-words", action="store_true", help="include all known_patch words in text output")
    ap_audit.add_argument("--symbols", default=None, help="optional retail linker/symbol map file")
    ap_audit.add_argument("-o", "--out", default=None, help="write report to this file instead of stdout")
    ap_audit.set_defaults(func=cmd_audit)

    ap_conv = sub.add_parser("convert", help="make a \"rom\" mod pack from a hack's patch or patched ROM "
                             "(docs/rom-hack-converter.md)")
    ap_conv.add_argument("base", help="path to retail GoldenEye 007 (USA / NGEE) ROM (.z64/.v64/.n64)")
    ap_conv.add_argument("patch", help="the hack: its .xdelta/.bps/.ips, its patched .z64/.v64/.n64 (convert makes "
                         "a .bps from it), or a zip holding one")
    ap_conv.add_argument("-o", "--out", required=True, help="the pack: a .zip, or a folder")
    ap_conv.add_argument("--id", default=None, help="the mod's id (default: from the title)")
    ap_conv.add_argument("--title", default=None, help="the name players see (default: the patch's name)")
    ap_conv.add_argument("--by", default="Unknown", help="the hack's author")
    ap_conv.add_argument("--version", default="1.0", help="the hack's version")
    ap_conv.add_argument("--site", default=None, help="the hack's page (https://)")
    ap_conv.add_argument("--pick", default=None,
                         help="in a zip holding several releases, the one to take (part of its path); "
                              "default: the newest")
    ap_conv.set_defaults(func=cmd_convert)

    args = ap.parse_args(argv)
    return args.func(args)


if __name__ == "__main__":
    sys.exit(main())
