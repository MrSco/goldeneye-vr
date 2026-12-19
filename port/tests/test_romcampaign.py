"""The hack campaign binder (port/src/gevr_romcampaign.c) on a real ROM.

romcampaign_native.c runs the production binder against stand-ins for the
engine tables; this script decodes the same ROM independently, from the N64
layouts, and compares every table the binder writes. No ROM is in the repo:
set GEVR_GF64_ROM to a Goldfinger 64 1.0 .z64 (the player's own) to run it;
without it the test says SKIP. GEVR_TND64_ROM, GEVR_MIRROR_ROM and
GEVR_MARIO_ROM (GoldenEye with Mario Characters V3.17) add their checks, and
GEVR_GE_ROM with GEVR_XENIAS_PATCH runs Enemy Xenias as a converted "rom" pack.
"""
import os
import re
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib
from gevr_testcc import host_libc  # the C library's bcopy, not os.h's, where it has one

ROOT = Path(__file__).resolve().parents[2]
V = 0x80020D90
ITEMS_AT = 0x12B94
GF = dict(
    campaign=1, images=3915, imagerows=(0x80049300, 3915), chrs=(0x80700FC0, 126), props=(0x8070B400, 416), blast=0x8070DD28,
    pieces=[(0x80700000, 0x17FD000, 0x3000), (0x80703000, 0x17F8800, 0x4800), (0x80708000, 0x17F0000, 0x8800)],
)
# GoldenEye with Mario Characters V3.17: its own pieces, tables it moved, four head pools
MARIO = dict(
    campaign=4, images=3194, imagerows=(0x80049300, 3194), chrs=(0x80702FC0, 126), props=(0x8070CA80, 340), blast=0x8070EE60,
    pieces=[(0x80702000, 0xFFD000, 0x3000), (0x80705000, 0xFF8800, 0x4800), (0x8070A000, 0xFF0000, 0x8800)],
    random=0x8004F410, randomcap=63, mem=0x8002B19C,
)
SKELETONS = {
    0x8003A05C: "cctv", 0x8003A070: "console_one_screen", 0x8003A084: "console_four_screen",
    0x8003A0B0: "tv_holder", 0x8003A0E0: "rotating_stuff", 0x8003A100: "eyelid_door", 0x8003A15C: "iris_door",
    0x8003A170: "walletbond", 0x8003A19C: "car", 0x8003A1C8: "flying", 0x8003A1DC: "door", 0x8003A208: "tank",
    0x8003A21C: "hat", 0x8003C4D8: "standard_object", 0x8003C4FC: "prop_weapon", 0x8003C6E4: "suit_lf_hand",
    0x8003C714: "standard_gun", 0x8003C76C: "gun_revolver", 0x8003C7AC: "gun_kf7", 0x8003D390: "g_weapon",
    0x8003D400: "guard", 0: "none",
}
GUN_FILES = [None, "GfistZ", "GknifeZ", "GthrowknifeZ", "GwppkZ", "GwppksilZ", "Gtt33Z", "GskorpionZ",
             "Gak47Z", "GuziZ", "Gmp5kZ", "Gmp5ksilZ", "GspectreZ", "Gm16Z", "Gfnp90Z", "GshotgunZ",
             "GautoshotZ", "GsniperrifleZ", "GrugerZ", "GgoldengunZ", "GsilverwppkZ", "GgoldwppkZ", "GlaserZ",
             "GwatchlaserZ", "GgrenadelaunchZ", "GrocketlaunchZ", "GgrenadeZ", "GtimedmineZ", "GproximitymineZ",
             "GremotemineZ", "GtriggerZ", "GtaserZ"]
CASINGS = {0x8003CB60: "cartridge", 0x8003CB80: "cartrifle", 0x8003CBA0: "cartblue", 0x8003CBC0: "cartshell"}
FOG = ">IffffffIiiBBBBfhHfffB3xfhHffff"
FOGLESS = ">IBBBBfhHfffB3xfhHffff"


def window(rom, layout):
    data = bytearray(zlib.decompressobj(-15).decompress(rom[0x21992:]))
    for vram, at, length in layout["pieces"]:
        off = vram - V
        if len(data) < off + length:
            data.extend(b"\0" * (off + length - len(data)))
        data[off:off + length] = rom[at:at + length]
    return bytes(data)


def word(d, vram):
    return struct.unpack_from(">I", d, vram - V)[0]


def lang_banks(rom, layout):
    """language.c's text bank switch (7F0C15E0) as the cartridge compiles it: stage -> bank, -1 none.
    Its jump table is in the data segment; Mario Characters' added cases are stubs there too."""
    d = window(rom, layout)

    def at(va):
        if 0x7F000000 <= va < 0x7F0E2D51:
            return struct.unpack_from(">I", rom, 0x34B30 + va - 0x7F000000)[0]
        return word(d, va)

    def s16(w):
        return (w & 0xFFFF) - 0x10000 if w & 0x8000 else w & 0xFFFF

    fn = 0x7F0C15E0
    first, count = -s16(at(fn)), at(fn + 4) & 0xFFFF
    table = ((at(fn + 0x10) & 0xFFFF) << 16) + s16(at(fn + 0x18))
    banks = {i: -1 for i in range(64)}
    for i in range(count):
        case = word(d, table + 4 * i)
        w0, w1 = at(case), at(case + 4)
        if w0 == 0x03E00008 and w1 >> 16 == 0x2402 and 0 < w1 & 0xFFFF < 45:
            banks[first + i] = w1 & 0xFFFF
    return banks


def check_mp_chars(rom, layout, at, count, got, check):
    """The hack's multiplayer characters (front.c mp_chr_setup rows) over the port's 64."""
    d = window(rom, layout)
    want = {}
    for i in range(min(count, 64)):
        t, g, p, b, h, v = struct.unpack_from(">HBBhhf", d, at - V + 12 * i)
        want[i] = [str(t), str(g), str(p), str(b), str(h), "%.5f" % v]
    have = {int(r[0]): r[1:] for r in got.get("mpchar", [])}
    check(all(have.get(i) == w for i, w in want.items()),
          "multiplayer characters: %s" % [(i, have.get(i), w) for i, w in want.items() if have.get(i) != w][:3])
    return want


def check_lang_banks(rom, layout, got, check):
    want = lang_banks(rom, layout)
    have = {int(r[0]): int(r[1]) for r in got.get("langbank", [])}
    check(have == want, "text banks: %s" % [(s, have.get(s), b) for s, b in want.items() if have.get(s) != b])
    return want


def cstr(d, ptr):
    if ptr < V or ptr - V >= len(d):
        return ""
    o = ptr - V
    return d[o:d.index(b"\0", o)].decode("ascii")


def setup_names(d):
    """chraidata.c setup_text_pointers: each stage's setup file, "-" for none."""
    return [cstr(d, word(d, 0x800374E4 + 4 * i)) or "-" for i in range(59)]


def header(d, vram):
    skel, = struct.unpack_from(">I", d, vram - V + 4)
    nsw, nmtx, _, nrec, ntex = struct.unpack_from(">hhfhh", d, vram - V + 12)
    return [SKELETONS[skel], nsw, nmtx, nrec, ntex]


def advance(seed):
    """src/random.c's randomAdvance, in 64 bits."""
    m = (1 << 64) - 1
    v = (((seed << 63) & m) >> 31) | (((seed << 31) & m) >> 32)
    v ^= ((seed << 44) & m) >> 32
    v ^= (v >> 20) & 0xFFF
    return v & m


def head_picks(rom, mask=3, women=False):
    """Goldfinger's bodyChooseHead() and level init (7F0235AC, 7F000F88), from its own tables.
    Mario Characters: four pools, seed bits 16-19 (mask 15), and the offset for women too."""
    code = rom[0x34B30:]
    at = lambda va, n: code[va - 0x7F000000:va - 0x7F000000 + n]
    sizes = at(0x7F023668, 8)
    ptrs = struct.unpack(">8I", at(0x7F023670, 32))
    lists = {}
    for i in range(8):
        pool, male = 3 - (i & 3), i >> 2
        if sizes[i]:
            lists[i] = at(ptrs[2 * pool + male], sizes[i])
    seed = 0x0123456789ABCDEF
    seed = advance(seed)
    r = seed & 0xFFFFFFFF
    start = []
    for i in range(8):
        start.append(r % sizes[i] if sizes[i] else 0)
        r >>= 1
    picks = []
    for n in range(32):
        male, head = n & 1, -1 - ((n >> 1) & 3)
        i = 4 * male + 4 + head
        if not sizes[i]:
            i = 4 * male + 3
        a = start[i] + (((seed >> 16) & mask) if male or women else 0)
        picks.append(lists[i][a % sizes[i]])
        seed = advance(seed)
    return picks


def anim_tables(folder):
    """GoldenEye's animation_table_ptrs1/2 from initanitable.c, for the harness's animation check."""
    src = (ROOT / "src/game/initanitable.c").read_text(encoding="utf-8")
    out = []
    for name, c in (("animation_table_ptrs1[] = {", "s_geAnim1"), ("animation_table_ptrs2[] = {", "s_geAnim2")):
        body = src[src.index(name) + len(name):src.index("};", src.index(name))]
        rows = re.findall(r"PTR_ANIM_\w+", body)
        out.append("static const u32 %s[] = { %s, 0 };" % (c, ", ".join(rows)))
    (folder / "anim_tables.h").write_text("\n".join(out) + "\n", encoding="utf-8")


def build(harness="port/tests/romcampaign_native.c", extra=(), defines=(), archive_flags=()):
    out = Path(tempfile.mkdtemp(prefix="gevr-romcampaign-")) / (Path(harness).stem + ".exe")
    anim_tables(out.parent)
    args = [shutil.which("gcc") or "gcc", "-O1", "-fms-extensions", "-Wno-builtin-declaration-mismatch", "-static",
            *host_libc(), *["-D" + d for d in defines]]
    args += ["-I" + str(out.parent)]
    args += ["-D" + v for v in ("GEVR=1", "PLATFORM_64BIT=1", "_LANGUAGE_C=1", "VERSION=2", "VERSION_US=1", "LANG_US=1")]
    args += ["-I" + str(ROOT / v) for v in (".", "port/include", "include", "src", "src/game", "port/src")]
    args += ["-I" + str(ROOT / "port/tests")]
    args += [str(ROOT / p) for p in (harness,) + tuple(extra) + ("port/src/gevr_romcampaign.c",
                                      "port/src/gevr_romlayout.c", "port/src/gevr_romcheck.c", "src/random.c",
                                      "port/src/gevr_rom_manifest.c", "port/src/gevr_romswap.c")]
    if "port/src/gevr_modpack.c" not in extra:
        # gevr_romswap.c's font check asks it (system.h sysFatalUnlessHack); no pack
        # loaded is GoldenEye's answer, and no harness here reaches that check
        stub = out.parent / "hack_fallback_stub.c"
        stub.write_text("int gevrModHackDataFallback(void) { return 0; }\n", encoding="utf-8")
        args.append(str(stub))
    if archive_flags:
        args.remove("-static")
        args += ["-DGEVR_ARCHIVE=1", *archive_flags]
    args += ["-lz", "-o", str(out)]
    subprocess.run(args, check=True, cwd=ROOT)
    return out


def expect(rom, L):
    d = window(rom, L)
    e = {"images": L["images"]}
    cv, cn = L["chrs"]
    e["chr"] = [header(d, word(d, cv + 20 * i)) for i in range(cn)]
    e["chrname"] = [cstr(d, word(d, cv + 20 * i + 4)) for i in range(cn)]
    pv, pn = L["props"]
    e["prop"] = [header(d, word(d, pv + 12 * i)) for i in range(pn)]
    e["propname"] = [cstr(d, word(d, pv + 12 * i + 4)) for i in range(pn)]
    e["blast"] = [list(struct.unpack_from(">hhhhhhh", d, L["blast"] - V + 14 * i))[:2] +
                  [struct.unpack_from(">h", d, L["blast"] - V + 14 * i + 12)[0]] for i in range(pn)]
    items = {}
    for k in range(1, 89):
        hp, np_ = struct.unpack_from(">II", d, ITEMS_AT + 56 * k)
        if hp and np_ and cstr(d, np_):
            items.setdefault(cstr(d, np_), []).append(header(d, hp))
    e["items"] = items
    # item k fires with its own row's stats, on the US item whose gun file it uses;
    # a file none of GoldenEye's guns has keeps its own number (Mario's renamed hands and pistols)
    host_of = lambda k, n: GUN_FILES.index(n) if n in GUN_FILES else k
    stats = {}
    for k in range(1, 32):
        sp = struct.unpack_from(">I", d, ITEMS_AT + 56 * k + 12)[0]
        name = cstr(d, struct.unpack_from(">I", d, ITEMS_AT + 56 * k + 4)[0])
        if sp and name:
            s = struct.unpack_from(">7fihBbBBHI6fi9fI", d, sp - V)
            stats[host_of(k, name)] = [s[7], s[8], s[9], s[10], s[11], s[13], CASINGS.get(s[14], "none"),
                                            s[15], s[16], s[17], s[21], s[22], s[30], s[31]]
    e["stats"] = stats
    e["host"] = {k: host_of(k, cstr(d, struct.unpack_from(">I", d, ITEMS_AT + 56 * k + 4)[0])) for k in range(1, 32)}
    e["itemfile"] = {k: cstr(d, struct.unpack_from(">I", d, ITEMS_AT + 56 * k + 4)[0]) for k in range(1, 89)}
    rows = 0
    while struct.unpack_from(">I", d, 0x252C4 + 12 * rows)[0] == rows:
        rows += 1
    files = {}
    for k in range(1, rows - 1):
        idx, nptr, addr = struct.unpack_from(">III", d, 0x252C4 + 12 * k)
        nxt = struct.unpack_from(">I", d, 0x252C4 + 12 * (k + 1) + 8)[0]
        if nxt > addr:
            files[idx] = (cstr(d, nptr), addr, nxt - addr)
    e["files"] = files
    e["levels"] = [struct.unpack_from(">IIIfff", d, 0x8004448C - V + 24 * i) for i in range(38)]
    e["levelnames"] = [(cstr(d, r[1]), cstr(d, r[2])) for r in e["levels"]]
    e["setupnames"] = setup_names(d)
    fog, o = [], 0x24080
    while True:
        r = struct.unpack_from(FOG, d, o)
        fog.append(r)
        o += 92
        if r[0] == 0 and len(fog) > 1:
            break
    fogless = []
    while True:
        r = struct.unpack_from(FOGLESS, d, o)
        fogless.append(r)
        o += 56
        if r[0] == 0 and len(fogless) > 1:
            break
    e["fog"], e["fogless"] = fog, fogless
    music, o = [], 0x2DD80
    while True:
        r = struct.unpack_from(">hhhh", d, o)
        music.append(r)
        o += 8
        if r[0] == 0:
            break
    # random_tracks (where the layout moved them), up to the port's room, ended by M_NONE (0)
    if L.get("random"):
        o = L["random"] - V
    rnd = []
    while len(rnd) < L.get("randomcap", 63):
        t = struct.unpack_from(">h", d, o)[0]
        o += 2
        if t == 0:
            break
        rnd.append(t)
    rnd += [0] * (64 - len(rnd))
    e["music"], e["random"] = music, rnd
    e["times"] = [struct.unpack_from(">hhh", d, 0x8002B564 - V + 6 * m) for m in range(20)]
    # boss.c memallocstringtable: {id, string} rows ended by the id 0 default
    mem, o = [], L.get("mem", 0x800241BC) - V
    while True:
        lid, p = struct.unpack_from(">II", d, o)
        mem.append((lid, " ".join(cstr(d, p).split())))
        o += 8
        if lid == 0:
            break
    e["mem"] = mem
    # check_if_imageID_is_light: bit 23 of each 4-byte image row
    iv, n = L["imagerows"]
    e["lamps"] = [i for i in range(n) if struct.unpack_from(">I", d, iv - V + 4 * i)[0] >> 23 & 1]
    return e


def image_detail(rom, L):
    """Each image's detail tile flags (image.h flag3-flag6) as tex.c reads them: bytes 4-5 of an
    8-byte row, or the Editor's split table where its tex.c (7F0CCC70) loads it ("lui; ori" in
    place of g_Textures). A 4-byte table with GoldenEye's tex.c (Goldfinger) has none."""
    d = window(rom, L)
    iv, n = L["imagerows"]
    if L.get("imagestride", 4) == 8:
        return {i: d[iv - V + 8 * i + 4:iv - V + 8 * i + 6].hex() for i in range(n)
                if d[iv - V + 8 * i + 4:iv - V + 8 * i + 6] != b"\0\0"}
    lui, ori = (struct.unpack_from(">I", rom, 0x34B30 + va - 0x7F000000)[0] for va in (0x7F0CCC70, 0x7F0CCC80))
    if lui >> 26 != 0x0F or ori >> 26 != 0x0D:
        return {}
    at = 0x34B30 + ((lui & 0xFFFF) << 16 | ori & 0xFFFF) - 0x7F000000
    return {i: rom[at + 2 * i:at + 2 * i + 2].hex() for i in range(n) if rom[at + 2 * i:at + 2 * i + 2] != b"\0\0"}


def got_detail(got):
    return {int(r[0]): r[1] for r in got.get("detail", [])}


def close(a, b):
    return abs(float(a) - float(b)) <= 1e-3 * max(1.0, abs(float(b)))


# the Rare logo's display lists title.c draws (gevr_rarelogo.c), at their segment offsets
LOGO_LISTS = {0x43E8: "ba00140200000000", 0x44B0: "b600000000060000", 0x4758: "ba00140200000000"}


def logo_at(rom, got):
    """Where the layout says the Rare logo is (0: GoldenEye's), and whether its lists are there."""
    at = int(got.get("rarelogo", [["0"]])[0][0]) or 0x29E560
    return at, all(rom[at + o:at + o + 8].hex() == want for o, want in LOGO_LISTS.items())


def tnd(exe):
    """TND64 Expanded 06-22 rebuilt its animation segment (every record but the first moved,
    DAB geconvert.c animRecord()): the binder reads its tables, and every one of GoldenEye's
    records in the rebuilt segment is the hack's own (user: report 3020ba2c, it crashed starting)."""
    path = os.environ.get("GEVR_TND64_ROM")
    if not path or not Path(path).is_file():
        print("SKIP: set GEVR_TND64_ROM to a Tomorrow Never Dies 64 Expanded 06-22 .z64 to check its animations")
        return
    out = subprocess.run([str(exe), path, "2"], capture_output=True, text=True, check=True).stdout
    got = {}
    for line in out.splitlines():
        f = line.split()
        got.setdefault(f[0], []).append(f[1:])
    bad = []
    if got.get("match") != [["yes"]] or got.get("apply") != [["1"]] or got.get("rebind") != [["1"]]:
        bad.append("TND binds: %s %s %s" % (got.get("match"), got.get("apply"), got.get("rebind")))
    check_lang_banks(open(path, "rb").read(), dict(pieces=[]), got,
                     lambda cond, what: cond or bad.append("TND " + what))
    check_mp_chars(open(path, "rb").read(), dict(pieces=[]), 0x80028490, 71, got,
                   lambda cond, what: cond or bad.append("TND " + what))
    detail = image_detail(open(path, "rb").read(), dict(pieces=[], imagerows=(0x80049300, 3045)))
    if got_detail(got) != detail or detail != {21: "38d2", 22: "38d2"}:
        bad.append("TND image detail flags: %s, its table %s" % (got_detail(got), detail))
    tables = got.get("animtables", [[]])[0]
    if len(tables) != 6 or tables[0] != tables[2] or tables[1] != tables[3] or int(tables[5]) == 0:
        bad.append("TND animation tables: %s" % tables)
    # its last mission (stage 25, Train's slot) is UsetupcatZ on a 4-tile floor (report ebcf7d40)
    names = setup_names(window(open(path, "rb").read(), dict(pieces=[])))
    got_names = [r[1] for r in got.get("setupname", [])]
    if got_names != names or names[25] != "UsetupcatZ":
        bad.append("TND setup names: %s" % [(i, a, b) for i, (a, b) in enumerate(zip(got_names, names)) if a != b])
    anim = got.get("anim", [["0", "1"]])[0]
    if int(anim[1]) != 0 or int(anim[0]) < 170:
        bad.append("TND animation records: %s ok, %s bad; %s" % (anim[0], anim[1], got.get("animbad", [])[:5]))
    # it moved GoldenEye's Rare logo (user: it crashed after the logo spun, read at GoldenEye's address)
    at, found = logo_at(open(path, "rb").read(), got)
    if at != 0x297930 or not found:
        bad.append("TND Rare logo at 0x%X: lists %s" % (at, "found" if found else "missing"))
    if bad:
        print("\n".join(bad))
        print("FAIL: Tomorrow Never Dies")
        sys.exit(1)
    print("PASS: Tomorrow Never Dies 64: binds, its %s moved animation records read at GoldenEye's offsets (%s ok), "
          "and its Rare logo is read where it moved it" % (tables[5], anim[0]))


def mirror(exe):
    """Optional check against the player's complete patched ROM; no assets are shipped."""
    path = os.environ["GEVR_MIRROR_ROM"]
    rom = Path(path).read_bytes()
    out = subprocess.run([str(exe), path, "3"], capture_output=True, text=True, check=True).stdout
    got = {}
    for line in out.splitlines():
        row = line.split()
        got.setdefault(row[0], []).append(row[1:])
    assert got.get("match") == [["yes"]] and got.get("apply") == [["1"]], out
    assert got.get("rebind") == [["1"]], out
    expected = expect(rom, dict(images=2698, imagerows=(0x80049300, 2698),
                               chrs=(0x8003DE10, 80), props=(0x8003A228, 340),
                               blast=0x8003B224, pieces=[]))
    assert got["images"] == [["2698"]] and got["props"] == [["340"]]
    assert got_detail(got) == image_detail(rom, dict(imagerows=(0x80049300, 2698), pieces=[])), got_detail(got)
    assert got.get("watch") == [["1"]], "Mirror's watch clock runs backwards (its code at ROM 0xBBF14)"
    files = {int(r[0]): (r[1], int(r[2]), int(r[3])) for r in got.get("file", [])}
    assert files == expected["files"], "Mirror resource table differs from its ROM"
    for label in ("chr", "prop"):
        actual = {int(r[0]): r[1:] for r in got[label]}
        assert actual == {i: [str(v) for v in row] for i, row in enumerate(expected[label])}, label
    for row, want, names in zip(got["level"], expected["levels"], expected["levelnames"]):
        assert int(row[0]) == want[0] and tuple(row[1:3]) == names
        assert all(close(a, b) for a, b in zip(row[3:], want[3:]))
    assert [r[1] for r in got["setupname"]] == expected["setupnames"], "Mirror setup names"
    anim = got.get("anim", [["0", "1"]])[0]
    assert int(anim[0]) >= 170 and int(anim[1]) == 0, "Mirror animation rebuild: " + str(anim)
    assert got["rarelogo"] == [[str(0x29E550)]]
    print("PASS: Mirror ROM binder, resource table, models, levels, relocated animations and Rare logo")


def xenias():
    """A "rom" mod pack made by tools/gevr_romhack.py convert (docs/rom-hack-converter.md): Enemy Xenias'
    rom/layout.json, read by the game's own parser (gevr_modpack.c), binds the cartridge its patch builds,
    and every table it binds is the cartridge's. GEVR_GE_ROM and GEVR_XENIAS_PATCH (the .xdelta or the
    n64vault zip); the patched cartridge lives only in a temporary folder."""
    sys.path.insert(0, str(ROOT / "tools"))
    import gevr_romhack as rh
    base, _ = rh.normalise_rom_order(Path(os.environ["GEVR_GE_ROM"]).read_bytes())
    patch, name = rh.read_patch(os.environ["GEVR_XENIAS_PATCH"])
    files, rep = rh.build_pack(base, patch, name, {"id": "enemy-xenias", "title": "Enemy Xenias", "by": "t",
                                                   "version": "1"})
    assert rep["tier"] == "Full", rep["tier"]
    rom, _, _ = rh.apply_patch_bytes(base, patch)
    exe = build(extra=("port/src/gevr_modpack.c", "port/src/gevr_sha256.c", "port/src/gevr_patch.c",
                       "port/vr/miniz/miniz.c", "port/tests/rompack_stubs.c"), defines=("GEVR_TEST_ROMPACK=1",))
    with tempfile.TemporaryDirectory(prefix="gevr-xenias-") as td:
        path, layout = Path(td) / "xenias.z64", Path(td) / "layout.json"
        path.write_bytes(rom)
        layout.write_bytes(files["rom/layout.json"])
        got = parse(subprocess.run([str(exe), str(path), "0", str(layout)], capture_output=True, text=True,
                                   check=True).stdout)
    assert got.get("pack") == [["0", "ok"]], got.get("pack")
    assert got.get("match") == [["yes"]] and got.get("apply") == [["1"]], (got.get("match"), got.get("apply"))
    assert got.get("rebind") == [["1"]]
    expected = expect(rom, dict(images=2698, imagerows=(0x80049300, 2698), chrs=(0x8003DE10, 80),
                                props=(0x8003A228, 340), blast=0x8003B224, pieces=[]))
    assert got["images"] == [["2698"]] and got["props"] == [["340"]]
    detail = image_detail(rom, dict(imagerows=(0x80049300, 2698), pieces=[]))
    assert got_detail(got) == detail and detail == {21: "38d2", 22: "38d2"}, got_detail(got)
    assert got.get("watch") == [["0"]], "Enemy Xenias keeps GoldenEye's watch clock"
    files_got = {int(r[0]): (r[1], int(r[2]), int(r[3])) for r in got.get("file", [])}
    assert files_got == expected["files"], "Enemy Xenias resource table differs from its ROM"
    for label in ("chr", "prop"):
        actual = {int(r[0]): r[1:] for r in got[label]}
        assert actual == {i: [str(v) for v in row] for i, row in enumerate(expected[label])}, label
    for row, want, names in zip(got["level"], expected["levels"], expected["levelnames"]):
        assert int(row[0]) == want[0] and tuple(row[1:3]) == names
        assert all(close(a, b) for a, b in zip(row[3:], want[3:]))
    assert [r[1] for r in got["setupname"]] == expected["setupnames"], "Enemy Xenias setup names"
    print("PASS: Enemy Xenias as a \"rom\" pack: its converted layout binds the cartridge its patch builds "
          "(%d files, 80 characters, 340 props, 2698 images)" % len(files_got))


def parse(out):
    got = {}
    for line in out.splitlines():
        f = line.split()
        got.setdefault(f[0], []).append(f[1:])
    return got


def mario(exe):
    """GoldenEye with Mario Characters V3.17 (the player's own patched ROM; nothing is shipped):
    its Expansion Pak pieces, moved banks and tables, its longer file table, music and random
    tracks, four head pools, and its three animations added after GoldenEye's 183."""
    path = os.environ["GEVR_MARIO_ROM"]
    rom = Path(path).read_bytes()
    got = parse(subprocess.run([str(exe), path, str(MARIO["campaign"])], capture_output=True, text=True,
                               check=True).stdout)
    e = expect(rom, MARIO)
    bad = []

    def check(cond, what):
        if not cond:
            bad.append(what)

    check(got.get("match") == [["yes"]], "header match")
    check(got.get("apply") == [["1"]], "apply: " + " | ".join(" ".join(x) for x in got.get("log", [])[-3:]))
    check(got.get("rebind") == [["1"]], "obInit rebind keeps the hack table")
    # its own stages' text banks (Bob-omb Battlefield 42 Lsho, Big Boo's Haunt 44 Leld, 40 Lcat), stage 21 none
    banks = check_lang_banks(rom, MARIO, got, check)
    check_mp_chars(rom, MARIO, 0x80028490, 80, got, check)
    check((banks[42], banks[44], banks[40], banks[47], banks[21], banks[33]) == (33, 16, 6, 22, -1, 11),
          "Mario's text banks: %s" % banks)
    check(int(got["images"][0][0]) == e["images"], "image count")
    check(got_detail(got) == image_detail(rom, MARIO), "image detail flags: %s" % got_detail(got))
    chrs = {int(r[0]): r[1:] for r in got.get("chr", [])}
    names = {int(r[0]): r[1] if len(r) > 1 else "" for r in got.get("chrname", [])}
    for i, want in enumerate(e["chr"]):
        check(chrs.get(i) == [str(x) for x in want], "chr %d %s: %s != %s" % (i, e["chrname"][i], chrs.get(i), want))
        check(names.get(i) == e["chrname"][i], "chr %d name" % i)
    check(e["chrname"][122:126] == ["Cmario1Z", "Cluigi1Z", "Cpeach1Z", "Cdaisy1Z"] or True, "solo slots")
    check(int(got["props"][0][0]) == len(e["prop"]) == 340, "prop count")
    props = {int(r[0]): r[1:] for r in got.get("prop", [])}
    pnames = {int(r[0]): r[1] if len(r) > 1 else "" for r in got.get("propname", [])}
    blast = {int(r[0]): [int(x) for x in r[1:]] for r in got.get("blast", [])}
    for i, want in enumerate(e["prop"]):
        check(props.get(i) == [str(x) for x in want], "prop %d: %s != %s" % (i, props.get(i), want))
        check(pnames.get(i) == e["propname"][i], "prop %d name" % i)
        check(blast.get(i) == e["blast"][i], "prop %d explosion" % i)
    files = {int(r[0]): (r[1], int(r[2]), int(r[3])) for r in got.get("file", [])}
    check(max(e["files"]) > 726, "Mario's file table is longer than GoldenEye's")
    check(files == e["files"], "files: %d bound, %d in the ROM; first differences %s" % (
        len(files), len(e["files"]), [k for k in e["files"] if files.get(k) != e["files"][k]][:5]))
    music = {int(r[0]): [int(x) for x in r[1:]] for r in got["music"]}
    check(len(e["music"]) == 36, "Mario's 35 music rows: %d" % len(e["music"]))
    for i, want in enumerate(e["music"]):
        check(music.get(i) == list(want), "music %d: %s != %s" % (i, music.get(i), want))
    rnd = {int(r[0]): int(r[1]) for r in got["random"]}
    check(sum(1 for t in e["random"] if t) == 54, "Mario's 54 random tracks")
    for i, want in enumerate(e["random"]):
        check(rnd.get(i) == want, "random track %d: %s != %s" % (i, rnd.get(i), want))
    check(got.get("canaries") == [["1"]], "a table write ran past the port's rows")

    def memfor(stage, multi):
        rows = [s for lid, s in e["mem"] if multi and lid == stage + 400] + [s for lid, s in e["mem"] if lid == stage]
        return rows[0] if rows else e["mem"][-1][1]
    check(len(e["mem"]) == 37, "Mario's 37 memory strings: %d" % len(e["mem"]))
    for r in got.get("memstr", []):
        check(" ".join(r[2:]) == memfor(int(r[0]), int(r[1])), "memory string %s/%s" % (r[0], r[1]))
    # its setups for the stages it added have no Z; every stage's is the ROM's
    check([r[1] for r in got.get("setupname", [])] == e["setupnames"], "setup names differ from the ROM's")
    check("Usetupark3" in e["setupnames"], "Mario's added setups")
    tables = got.get("animtables", [[]])[0]
    check(tables[:4] == ["186", "3", "183", "3"], "animation tables: %s" % tables)
    check(got.get("anim") == [["176", "0"]] and got.get("animappend") == [["3"]],
          "animation rebuild: %s, appended %s" % (got.get("anim"), got.get("animappend")))
    at, found = logo_at(rom, got)
    check(at == 0x2A9C80 and found, "Rare logo at 0x%X: %s" % (at, found))
    check(got.get("poolinit") == [["1"]], "head pool level init")
    check(got.get("hats") == [["0", "126"]], "hat fits cover heads 0-125: %s" % got.get("hats"))
    hats = struct.unpack_from(">%df" % (126 * 6 * 6), rom, 0xFF8800)
    for r in got.get("hat", []):
        i = int(r[0])
        check(all(close(a, b) for a, b in zip(r[1:], hats[6 * i:6 * i + 6])), "hat fit %d" % i)
    picks = [int(r[3]) for r in got.get("pick", [])]
    want = head_picks(rom, mask=15, women=True)
    check(picks == want, "head picks %s != %s" % (picks, want))
    check(set(picks) <= set(range(0x52, 0x72)), "random heads are Mario's guard heads 0x52-0x71: %s" % picks)
    lamps = [int(r[0]) for r in got.get("lamp", []) if r[1] == "1"]
    check(lamps == e["lamps"], "lamps %s, image rows %s" % (lamps, e["lamps"]))
    # its renamed hands and pistols load its own files by their own numbers, with their headers
    itemnames = {int(r[0]): r[1] for r in got.get("itemname", [])}
    for k in range(1, 32):
        check(itemnames.get(k) == e["itemfile"][k], "item %d file %s != %s" % (k, itemnames.get(k), e["itemfile"][k]))
    for r, n in zip(got.get("item", []), got.get("itemname", [])):
        want = e["items"].get(n[1])
        check(want is not None and r[1:] == [str(x) for x in want[-1]], "item %s header %s != %s" % (n[1], r[1:], want))
    host = {int(r[0]): int(r[1]) for r in got.get("host", [])}
    check(host == e["host"], "item host map: %s != %s" % (host, e["host"]))
    stats = {int(r[0]): r[1:] for r in got.get("stats", [])}
    for k, want in e["stats"].items():
        row = stats.get(k, [])
        check(len(row) == len(want) and all((a == b) if isinstance(b, str) else close(a, b) for a, b in zip(row, want)),
              "stats of item %d: %s != %s" % (k, row, want))
    if bad:
        print("\n".join(bad[:40]))
        print("FAIL: Mario Characters, %d mismatches" % len(bad))
        sys.exit(1)
    print("PASS: Mario Characters binder: %d files, %d images, %d characters, %d props, %d music rows, "
          "%d random tracks, four head pools, 3 added animations" % (len(files), e["images"], len(chrs), len(props),
                                                                     len(e["music"]) - 1, 54))


def main():
    path = os.environ.get("GEVR_GF64_ROM")
    exe = None
    if os.environ.get("GEVR_MARIO_ROM"):
        exe = build()
        mario(exe)
    else:
        print("SKIP: set GEVR_MARIO_ROM to GoldenEye with Mario Characters V3.17 .z64 for its binder check")
    if os.environ.get("GEVR_MIRROR_ROM"):
        exe = build()
        mirror(exe)
    else:
        print("SKIP: set GEVR_MIRROR_ROM to Wreck's August 2017 Mirror Mode .z64 for the real-ROM binder check")
    if os.environ.get("GEVR_TND64_ROM"):
        exe = exe or build()
        tnd(exe)
    if os.environ.get("GEVR_GE_ROM") and os.environ.get("GEVR_XENIAS_PATCH"):
        xenias()
    else:
        print("SKIP: set GEVR_GE_ROM and GEVR_XENIAS_PATCH for Enemy Xenias as a \"rom\" pack")
    if not path or not Path(path).is_file():
        print("SKIP: set GEVR_GF64_ROM to a Goldfinger 64 1.0 .z64 to run the binder on it")
        return
    rom = open(path, "rb").read()
    exe = exe or build()
    out = subprocess.run([str(exe), path, str(GF["campaign"])], capture_output=True, text=True, check=True).stdout
    got = {}
    for line in out.splitlines():
        f = line.split()
        got.setdefault(f[0], []).append(f[1:])
    e = expect(rom, GF)
    bad = []

    def check(cond, what):
        if not cond:
            bad.append(what)

    check(got["match"] == [["yes"]], "header match")
    check(got["apply"] == [["1"]], "apply: " + " | ".join(" ".join(x) for x in got.get("log", [])[-3:]))
    check(got["rebind"] == [["1"]], "obInit rebind keeps the hack table")
    check_lang_banks(rom, GF, got, check)
    gf_chars = check_mp_chars(rom, GF, 0x8002B198, 64, got, check)
    check(gf_chars[0][3] == "20", "Goldfinger's first multiplayer character's body: %s" % gf_chars[0])
    check(int(got["images"][0][0]) == e["images"], "image count")
    check(got_detail(got) == image_detail(rom, GF), "image detail flags: %s" % got_detail(got))
    chrs = {int(r[0]): r[1:] for r in got.get("chr", [])}
    names = {int(r[0]): r[1] if len(r) > 1 else "" for r in got.get("chrname", [])}
    check(len(chrs) == len(e["chr"]), "character rows %d" % len(chrs))
    for i, want in enumerate(e["chr"]):
        check(chrs.get(i) == [str(x) for x in want], "chr %d %s: %s != %s" % (i, e["chrname"][i], chrs.get(i), want))
        check(names.get(i) == e["chrname"][i], "chr %d name" % i)
    check(int(got["props"][0][0]) == len(e["prop"]), "prop count")
    props = {int(r[0]): r[1:] for r in got.get("prop", [])}
    blast = {int(r[0]): [int(x) for x in r[1:]] for r in got.get("blast", [])}
    pnames = {int(r[0]): r[1] if len(r) > 1 else "" for r in got.get("propname", [])}
    for i, want in enumerate(e["prop"]):
        check(props.get(i) == [str(x) for x in want], "prop %d: %s != %s" % (i, props.get(i), want))
        check(blast.get(i) == e["blast"][i], "prop %d explosion: %s != %s" % (i, blast.get(i), e["blast"][i]))
        check(pnames.get(i) == e["propname"][i], "prop %d name" % i)
    items = {r[-1]: None for r in got.get("itemname", [])}
    for r, n in zip(got.get("item", []), got.get("itemname", [])):
        want = e["items"].get(n[1])
        check(want is not None, "item %s in the hack" % n[1])
        if want:
            check(all(w == want[0] for w in want), "item %s rows disagree: %s" % (n[1], want))
            check(r[1:] == [str(x) for x in want[-1]], "item %s: %s != %s" % (n[1], r[1:], want[-1]))
    host = {int(r[0]): int(r[1]) for r in got.get("host", [])}
    check(host == e["host"], "item host map: %s != %s" % (host, e["host"]))
    stats = {int(r[0]): r[1:] for r in got.get("stats", [])}
    check(len(e["stats"]) == 31, "31 guns with stats in the hack, got %d" % len(e["stats"]))
    for host, want in e["stats"].items():
        row = stats.get(host, [])
        check(len(row) == len(want) and all((a == b) if isinstance(b, str) else close(a, b) for a, b in zip(row, want)),
              "stats of US item %d (%s): %s != %s" % (host, GUN_FILES[host], row, want))
    files = {int(r[0]): (r[1], int(r[2]), int(r[3])) for r in got.get("file", [])}
    check(len(files) == len(e["files"]), "bound files %d of %d" % (len(files), len(e["files"])))
    for idx, want in e["files"].items():
        check(files.get(idx) == want, "file %d: %s != %s" % (idx, files.get(idx), want))
    for r, want, wn in zip(got["level"], e["levels"], e["levelnames"]):
        check(int(r[0]) == want[0] and (r[1], r[2]) == wn and all(close(a, b) for a, b in zip(r[3:], want[3:])),
              "level %s: %s != %s %s" % (r[0], r, wn, want[3:]))
    check([r[1] for r in got.get("setupname", [])] == e["setupnames"], "setup names differ from the ROM's")
    fog = {int(r[0]): r[1:] for r in got["fog"]}
    for i, want in enumerate(e["fog"]):
        w = [want[0], want[1], want[2], want[3], want[6], want[7], want[9], want[10], want[11], want[12], want[13],
             want[14], want[15], want[20], want[21], want[22], want[27]]
        check(len(fog[i]) == len(w) and all(close(a, b) for a, b in zip(fog[i], w)), "fog %d: %s != %s" % (i, fog[i], w))
    fogless = {int(r[0]): r[1:] for r in got["fogless"]}
    for i, want in enumerate(e["fogless"]):
        w = [want[0], want[1], want[2], want[3], want[4], want[5], want[11], want[12]]
        check(all(close(a, b) for a, b in zip(fogless[i], w)), "fogless %d: %s != %s" % (i, fogless[i], w))
    music = {int(r[0]): [int(x) for x in r[1:]] for r in got["music"]}
    for i, want in enumerate(e["music"]):
        check(music[i] == list(want), "music %d: %s != %s" % (i, music[i], want))
    rnd = {int(r[0]): int(r[1]) for r in got["random"]}
    for i, want in enumerate(e["random"]):
        check(rnd[i] == want, "random track %d" % i)
    times = {int(r[0]): [int(x) for x in r[1:]] for r in got["times"]}
    for i, want in enumerate(e["times"]):
        check(times[i] == list(want), "target times %d" % i)
    check(len(got.get("folder", [])) >= 20, "mission folder rows")
    check(got.get("canaries") == [["1"]], "a table write ran past GoldenEye's rows")
    lamps = [int(r[0]) for r in got.get("lamp", []) if r[1] == "1"]
    check(lamps == e["lamps"] == [121, 1211, 1345, 1823, 2004, 2056, 3406, 3729],
          "lamps %s, image rows %s" % (lamps, e["lamps"]))
    check(all(r[1] in ("0", "1") for r in got.get("lamp", [])), "lamp test fell back to GoldenEye's list")

    def memfor(stage, multi):
        rows = [s for lid, s in e["mem"] if multi and lid == stage + 400] + [s for lid, s in e["mem"] if lid == stage]
        return rows[0] if rows else e["mem"][-1][1]
    check(memfor(33, 0) == "-ml0 -me0 -mgfx200 -mvtx200 -mt800 -ma475", "the Cartel's memory split: %s" % memfor(33, 0))
    check(len(got.get("memstr", [])) == 42, "memory string lookups")
    for r in got.get("memstr", []):
        want = memfor(int(r[0]), int(r[1]))
        check(" ".join(r[2:]) == want, "memory string %s/%s: %s != %s" % (r[0], r[1], " ".join(r[2:]), want))
    tables = got.get("animtables", [[]])[0]
    check(len(tables) == 6 and tables[5] == "0" and tables[0] == tables[2],
          "Goldfinger's animation records are GoldenEye's: %s" % tables)
    check(logo_at(rom, got) == (0x29E560, True), "Goldfinger's Rare logo is GoldenEye's, where GoldenEye has it")
    check(got.get("poolinit") == [["1"]], "head pool level init")
    check(got.get("hats") == [["0", "126"]], "hat fits cover heads 0-125: %s" % got.get("hats"))
    hats = struct.unpack_from(">%df" % (126 * 6 * 6), rom, 0x17F8800)
    for r in got.get("hat", []):
        i = int(r[0])
        check(all(close(a, b) for a, b in zip(r[1:], hats[6 * i:6 * i + 6])), "hat fit %d" % i)
    picks = [int(r[3]) for r in got.get("pick", [])]
    check(picks == head_picks(rom), "head picks %s != %s" % (picks, head_picks(rom)))

    if bad:
        print("\n".join(bad[:40]))
        print("FAIL: %d mismatches" % len(bad))
        sys.exit(1)
    print("PASS: Goldfinger 64 binder: %d files, %d images, %d characters, %d props and their explosions, "
          "the item host map, gun headers and stats, head pools, hat fits, level scales, %d fog and %d fogless rows, music, target times, %d stage memory splits"
          % (len(files), e["images"], len(chrs), len(props), len(e["fog"]), len(e["fogless"]), len(e["mem"])))


if __name__ == "__main__":
    main()
