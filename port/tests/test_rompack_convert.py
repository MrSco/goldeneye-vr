"""Every ROM hack the tests have, made into a "rom" mod pack from both forms players have it in
(docs/rom-hack-converter.md): the download's patch (n64vault's zip, newest release) and the
patched ROM. tools/gevr_romhack.py convert must make the same pack from each, the game's own
patch applier (gevr_patch.c) must build that ROM from the pack, and the pack's layout must
bind the cartridge as the built-in campaign for that hack does: its rom/layout.json is
g_Layouts' hand-measured row, field for field, but for the differences listed in ROW_DIFFS.

Assets (nothing is shipped; patched cartridges live only in a temporary folder):
GEVR_GE_ROM, and per hack its ROM and/or download: GEVR_GF64_ROM / GEVR_GF64_PATCH,
GEVR_TND64_ROM / GEVR_TND64_PATCH, GEVR_MARIO_ROM / GEVR_MARIO_PATCH, GEVR_MIRROR_ROM,
GEVR_XENIAS_PATCH, GEVR_MIRRORMULTI_PATCH. A hack with one form gets the other made: its
ROM from the patch, or a patch from the ROM.
"""
import hashlib
import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
sys.path.insert(0, str(ROOT / "port/tests"))
import gevr_romhack as rh  # noqa: E402
import gevr_romhack_measure as measure  # noqa: E402
import test_patch  # noqa: E402
import test_romcampaign  # noqa: E402

# tag (g_Layouts row, or None), campaign id, ROM variable, download variable
HACKS = (
    ("gf64", 1, "GEVR_GF64_ROM", "GEVR_GF64_PATCH"),
    ("tnd64", 2, "GEVR_TND64_ROM", "GEVR_TND64_PATCH"),
    ("mirror", 3, "GEVR_MIRROR_ROM", None),
    ("mario", 4, "GEVR_MARIO_ROM", "GEVR_MARIO_PATCH"),
    (None, None, None, "GEVR_XENIAS_PATCH"),
    (None, None, None, "GEVR_MIRRORMULTI_PATCH"),
)
META = {"id": "hack", "title": "Hack", "by": "Someone", "version": "1"}
NAMES = ("name", "tag", "title", "code", "crc", "variant")


def _pieces(got, row):
    """convert writes what the loader copies; the rows run each piece to the next one (0xFF)"""
    return len(got) == len(row) and all(g[:2] == r[:2] and g[2] <= r[2] for g, r in zip(got, row))


def _bank7(got, row, tolerance):
    return all(g == r for g, r in zip(got[:7], row[:7])) and got[7][0] == row[7][0] and \
        abs(got[7][1] - row[7][1]) <= tolerance


# Where convert's layout and the hand-made row differ, and why it's right or harmless.
ROW_DIFFS = {
    "gf64": {
        "pieces": _pieces,
        # the gunbarrel: the code's DMA length (rounded up to 16) reads 10 bytes of padding more
        "raw": lambda got, row: _bank7(got, row, 16),
        # the folder cuff: Goldfinger's code (7F079E54) wears body 37 when the folder's Bond is
        # Brosnan, as fileGetBondForFolder always says; the row has the other Bonds' 5
        "bond": lambda got, row: got[:8] == row[:8] and got[8] == [37, row[8][1]],
        # chrpropAddBulletHit tests weapon != a && weapon != b: the order doesn't matter
        "glasspen": lambda got, row: sorted(got) == sorted(row),
    },
    "mario": {"pieces": _pieces},
    "tnd64": {
        # its code loads 107712 bytes of GoldenEye's gunbarrel; the row reads the whole file
        "raw": lambda got, row: _bank7(got, row, 200),
        # TND64 carries the Footsteps patch Mario Characters has (43 boot and 40 game words, the
        # same); the built-in campaign predates the port's Footsteps interpreter and plays only
        # its AI hooks, a pack plays the whole patch
        "footsteps": lambda got, row: (got, row) == (1, 0),
        "aihooks": lambda got, row: (got, row) == (0, 1),
    },
}


def fail(bad):
    print("\n".join(bad))
    print("FAIL: rom packs converted from patches and ROMs")
    sys.exit(1)


def pack_from(base, path):
    chosen = []
    patch, name = rh.read_patch(path, base, chosen=chosen)
    files, rep = rh.build_pack(base, patch, name, META)
    return files, rep, (chosen[0] if chosen else Path(path).name)


def layout_of(files):
    return json.loads(files["rom/layout.json"])


def num(v):
    """a layout.json value as the C rows hold it: "0x..." strings are numbers"""
    if isinstance(v, list):
        return [num(x) for x in v]
    return int(v, 16) if isinstance(v, str) and v.startswith("0x") else v


def row_check(tag, layout, rows, bad):
    """convert's layout over GoldenEye's row against the hack's own row"""
    got = dict(rows["ge"])
    got.update({k: num(v) for k, v in layout.items() if k in rows["ge"] and k not in NAMES})
    allowed = ROW_DIFFS.get(tag, {})
    seen = []
    for key, want in rows[tag].items():
        if key in NAMES:
            continue
        g = got[key]
        w = measure.shaped(want, g) if isinstance(g, list) else want
        if g == w:
            continue
        if key in allowed and allowed[key](g, w):
            seen.append(key)
            continue
        bad.append("%s: %s is %s, its row %s" % (tag, key, g, w))
    for key in allowed:
        if key not in seen:
            bad.append("%s: %s matches its row now: drop it from ROW_DIFFS" % (tag, key))


def binds(exe, rom_path, layout_path, campaign):
    """romcampaign_native's report on the cartridge, as the pack binds it and (campaign) as the
    built-in campaign does; their log lines name the row, so they're compared apart"""
    run = lambda *a: subprocess.run([str(exe), str(rom_path), *a], capture_output=True, text=True,
                                    check=True).stdout.splitlines()
    pack = run("0", str(layout_path))
    own = run(str(campaign)) if campaign is not None else None
    return pack, own


def releases():
    """A download holding several releases (n64vault's TND64 and Mario Characters zips): convert
    takes the newest current one, by version where every name gives one, else by date."""
    import zipfile

    def zi(name, year):
        return zipfile.ZipInfo(name, (year, 1, 1, 0, 0, 0))

    def took(members, pick=None):
        try:
            return rh.choose_release(members, pick).filename
        except rh.ConvertError as e:
            return "error: %s" % e

    tnd = [zi("expanded/archived_releases/TND64_Expanded_05-22.xdelta", 2022), zi("original/TND64_V4.xdelta", 2021),
           zi("expanded/TND64_Expanded_06-22.xdelta", 2022), zi("original/archived_releases/TND64_V3.xdelta", 2023)]
    mario = [zi("M V1/GoldenEye With Mario Characters.xdelta", 2024), zi("M v2.001/MarioV2.001_Castle.xdelta", 2021),
             zi("M v2.001/MarioV2.001_Egypt.xdelta", 2021), zi("M V3.17/MarioCharactersV3.05.xdelta", 2022),
             zi("M V3.17/MarioCharactersV3.17.xdelta", 2022), zi("M V3.17/MarioCharactersV3.1.xdelta", 2022)]
    cases = (
        (tnd, None, "expanded/TND64_Expanded_06-22.xdelta"),     # no version in one name: the newest date
        (tnd, "V4", "original/TND64_V4.xdelta"),
        (mario, None, "M V3.17/MarioCharactersV3.17.xdelta"),     # 3.17 > 3.1 > 3.05, the folder's V1 too
        (mario, "castle", "M v2.001/MarioV2.001_Castle.xdelta"),
        (mario[1:3], None, "error: it holds 2 releases that are equally new"),
        (mario, "2.001", "error: --pick '2.001' matches 2"),
    )
    bad = ["choose_release(%s, %r) took %r, not %r" % ([m.filename for m in members][:2], pick, got, want)
           for members, pick, want in cases for got in [took(members, pick)] if not got.startswith(want)]
    if bad:
        fail(bad)


def main():
    releases()
    base_path = os.environ.get("GEVR_GE_ROM")
    have = [h for h in HACKS if (h[2] and os.environ.get(h[2])) or (h[3] and os.environ.get(h[3]))]
    if not base_path or not have:
        print("SKIP: set GEVR_GE_ROM and the hacks' ROMs or downloads (GEVR_GF64_ROM, GEVR_GF64_PATCH, ...) "
              "to convert them")
        return
    base, _ = rh.normalise_rom_order(Path(base_path).read_bytes())
    rows = measure.layout_rows()
    bad = []
    done = []
    with tempfile.TemporaryDirectory(prefix="gevr-rompack-convert-") as td:
        temp = Path(td)
        applier = test_patch.build(temp)
        binder = test_romcampaign.build(extra=("port/src/gevr_modpack.c", "port/src/gevr_sha256.c",
                                               "port/src/gevr_patch.c", "port/vr/miniz/miniz.c",
                                               "port/tests/rompack_stubs.c"), defines=("GEVR_TEST_ROMPACK=1",))
        for tag, campaign, rom_var, patch_var in have:
            rom_path = os.environ.get(rom_var) if rom_var else None
            download = os.environ.get(patch_var) if patch_var else None
            if download:
                first, rep, took = pack_from(base, download)
                label = tag or Path(download).stem
                if not rom_path:
                    # the patched ROM, as a player who patched it would have it
                    rom = rh.apply_patch_bytes(base, rh.read_patch(download)[0])[0]
                    rom_path = temp / (label + ".z64")
                    rom_path.write_bytes(rom)
                second, _, _ = pack_from(base, rom_path)
            else:
                label = tag
                first, rep, took = pack_from(base, rom_path)
                made = temp / (label + ".bps")
                made.write_bytes(first["rom/patch.bps"])
                second, _, _ = pack_from(base, made)
            rom, _ = rh.normalise_rom_order(Path(rom_path).read_bytes())
            a, b = layout_of(first), layout_of(second)
            if a.pop("patch") is None or b.pop("patch") is None or a != b:
                bad.append("%s: the patch and the ROM make different layouts" % label)
            for name in ("mod.json", "rom/features.json"):
                if first[name] != second[name]:
                    bad.append("%s: the patch and the ROM make different %s" % (label, name))
            for files in (first, second):
                if layout_of(files)["targetSha256"] != hashlib.sha256(rom).hexdigest():
                    bad.append("%s: the pack's targetSha256 isn't the ROM's" % label)
                stored = [k for k in files if k.startswith("rom/patch.")]
                built, why = test_patch.run(applier, temp, base, files[stored[0]])
                if built != rom:
                    bad.append("%s: the game's applier built a different cartridge from %s: %s"
                               % (label, stored[0], why))
            if tag:
                row_check(tag, a | {"patch": "x"}, rows, bad)
            layout_path = temp / (label + ".json")
            layout_path.write_bytes(first["rom/layout.json"])
            pack, own = binds(binder, rom_path, layout_path, campaign)
            if pack[:1] != ["pack 0 ok"] or "match yes" not in pack or "apply 1" not in pack \
                    or "rebind 1" not in pack:
                bad.append("%s: the pack doesn't bind: %s" % (label, [l for l in pack if not l.startswith(
                    ("chr", "prop", "file", "level", "hat", "blast", "item", "setup", "fog", "music", "pick"))][:12]))
            elif own is not None:
                strip = lambda lines: [l for l in lines if not l.startswith(("log ", "pack "))]
                if strip(pack) != strip(own):
                    diff = [l for l in set(strip(pack)) ^ set(strip(own))][:6]
                    bad.append("%s: the pack binds its cartridge unlike the built-in campaign: %s" % (label, diff))
            done.append("%s (%s, tier %s%s)" % (label, took, rep["tier"],
                                               ", unread " + "/".join(rep["unread"]) if rep["unread"] else ""))
    if bad:
        fail(bad)
    missing = [h[2] or h[3] for h in HACKS if h not in have]
    print("PASS: rom packs from patch and ROM alike, built by the game's applier, binding as the built-in "
          "campaigns do: %s" % "; ".join(done))
    if missing:
        print("SKIP: no %s" % ", ".join(missing))


if __name__ == "__main__":
    main()
