"""Pack pictures whose added detail the cartridge's UVs would show mirrored (issue #440's class).

  python port/tests/test_pack_mirrored_detail.py      (GEVR_GE_ROM, GEVR_HD_PACK)

The watch bezel (0x5e0) was one case of a general one: a model may draw one picture with
both UV handednesses, a mirrored reuse of its texels that a symmetric cartridge picture
hides. An HD pack that paints new, asymmetric detail into such a picture (lettering,
numerals, arrows) shows half of it mirrored. This audits every ROM model and every pack
picture:

  a. each texture drawn with both handednesses (at least 2 triangles and 15% each way)
     and repainted by the HD pack's authors is scored for the detail its picture adds over
     an upscale of the cartridge's (edges at the native size, less twice the original's)
  b. every one scoring ADDED or more has a flat mapping of its own (HANDLED, today the
     bezel: port/src/gevr_bezel.c); a new one fails here until it gets the same fix
  c. the bezel's entry is live: it is found and scores above ADDED, and its pack name
     is the key gevr_bezel.h and gfx_pc.cpp look for

Needs the retail ROM (GEVR_GE_ROM) and the HD pack (GEVR_HD_PACK, a GoldenEye-007-HD
checkout, the HD+AI fork; the built-in pack's pictures are its authors' folders);
gevr_run_tests.py gives both. The ROM is read locally; nothing of it is kept.
"""
from pathlib import Path
import collections
import contextlib
import io
import os
import re
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
sys.path.insert(0, str(ROOT / "tools" / "texai"))
sys.path.insert(0, str(Path(__file__).resolve().parent))

ADDED = 8.0   # the bezel scores ~15; the next ones (a skull sign, a fern, a door) ~3.5 and below
HANDLED = {0x5E0: "port/src/gevr_bezel.c: the watch bezel's flat mapping"}


def handedness(out):
    """texture -> [triangles one way, the other way], by the sign of each triangle's
    UV winding against its face's"""
    V = out["verts"]
    per = collections.defaultdict(lambda: [0, 0])
    for t in out["tris"]:
        if t["tex"] is None or len({V[i]["mtx"] for i in t["v"]}) > 1:
            continue
        p = [V[i]["local"] for i in t["v"]]
        uv = [V[i]["st"] for i in t["v"]]
        e1 = [p[1][k] - p[0][k] for k in range(3)]
        e2 = [p[2][k] - p[0][k] for k in range(3)]
        d1 = (uv[1][0] - uv[0][0], uv[1][1] - uv[0][1])
        d2 = (uv[2][0] - uv[0][0], uv[2][1] - uv[0][1])
        det = d1[0] * d2[1] - d1[1] * d2[0]
        if abs(det) < 1e-6:
            continue
        T = [(e1[k] * d2[1] - e2[k] * d1[1]) / det for k in range(3)]
        B = [(e2[k] * d1[0] - e1[k] * d2[0]) / det for k in range(3)]
        N = [e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]]
        TB = [T[1] * B[2] - T[2] * B[1], T[2] * B[0] - T[0] * B[2], T[0] * B[1] - T[1] * B[0]]
        h = sum(TB[k] * N[k] for k in range(3))
        if abs(h) < 1e-9:
            continue
        per[t["tex"]][0 if h > 0 else 1] += 1
    return per


def added_detail(original, w, h, path):
    """the edges the pack's picture has beyond twice an upscale of the cartridge's"""
    import numpy as np
    from PIL import Image
    s = 8
    o = Image.frombytes("RGBA", (w, h), original)
    hd = Image.open(path).convert("RGBA")
    a = np.asarray(o.convert("L").resize((w * s, h * s), Image.BICUBIC), float)
    b = np.asarray(hd.convert("L").resize((w * s, h * s), Image.LANCZOS), float)
    a *= np.asarray(o.split()[3].resize((w * s, h * s), Image.BICUBIC), float) / 255
    b *= np.asarray(hd.split()[3].resize((w * s, h * s), Image.LANCZOS), float) / 255

    def edges(x):
        gy, gx = np.gradient(x)
        return np.hypot(gx, gy)
    return float(np.clip(edges(b) - 2 * edges(a) - 8, 0, None).mean())


def main():
    from test_split_playtest import find_rom
    rom_path, hd = os.environ.get("GEVR_GE_ROM") or find_rom(), os.environ.get("GEVR_HD_PACK")
    if not rom_path or not Path(rom_path).is_file() or not hd or not (Path(hd) / "GOLDENEYE").is_dir():
        print("FAIL: needs the retail ROM and the HD pack (GEVR_GE_ROM, GEVR_HD_PACK)")
        return 1
    import gevr_model_export as ex
    import gevr_model_probe as probe
    import gevr_tex_decode as dec
    import romkeys
    rom = probe.load_rom(str(rom_path))
    names = re.findall(r"/\*\s*\S+\s+([CGP][A-Za-z0-9_]+Z)\s*\*/",
                       (ROOT / "port/src/gevr_rom_manifest.c").read_text(encoding="utf-8"))
    fails = []

    def check(name, ok, detail):
        print(f'{"PASS" if ok else "FAIL"} {name}: {detail}', flush=True)
        if not ok:
            fails.append(name)

    hand = collections.defaultdict(lambda: [0, 0, set()])
    read = 0
    for name in names:
        try:
            with contextlib.redirect_stdout(io.StringIO()):
                ns, _nm, nt = ex.header_counts(name)
                offset, size = probe.manifest_lookup(name)
                out = ex.Model(probe.decompress_1172(rom[offset:offset + size]), ns, nt).export(name)
        except (Exception, SystemExit):
            continue   # not a model the exporter reads (props without a header line)
        read += 1
        for tex, (a, b) in handedness(out).items():
            hand[tex][0] += a
            hand[tex][1] += b
            hand[tex][2].add(name)
    check("models read", read > 300, f"{read} of {len(names)}")

    # the pack's authors' pictures: what the built-in HD pack ships. The fork's GOLDENEYE/AI
    # folder holds upscales of the cartridge's own pictures (tools/texai), its layout kept, so
    # a mirrored reuse shows them as the cartridge's: sharper texture, nothing new to read
    files = collections.defaultdict(list)
    ai = Path(hd) / "GOLDENEYE" / "AI"
    for path in (Path(hd) / "GOLDENEYE").rglob("*.png"):
        if ai not in path.parents:
            files[path.name.upper()].append(path)
    seg, _ = dec.images_segment()
    offs = dec.texture_offsets()
    scored = []
    both = 0
    for tex, (a, b, models) in sorted(hand.items()):
        if min(a, b) < 2 or min(a, b) < 0.15 * (a + b):
            continue
        both += 1
        got = romkeys.named(rom, tex, seg, offs)
        if not got:
            continue
        pack_name, _fmt, _siz, w, h, px, _crc = got
        hits = files.get(pack_name.upper(), [])
        if not hits and "#" in pack_name:   # a paletted picture's names carry the palette's checksum too
            prefix = "#".join(pack_name.upper().split("#")[:3]) + "#"
            hits = [p for k, v in files.items() if k.startswith(prefix) for p in v]
        if hits:
            scored.append((max(added_detail(px, w, h, p) for p in hits), tex, pack_name, sorted(models)[:3]))
    scored.sort(reverse=True)
    print(f"textures drawn both ways: {both}; repainted by the pack's authors and scored: {len(scored)}; the top ten:")
    for score, tex, pack_name, models in scored[:10]:
        print(f"  {score:6.2f} 0x{tex:03x} {pack_name} {models}")

    over = [(score, tex) for score, tex, _, _ in scored if score >= ADDED]
    unhandled = [f"0x{tex:03x} ({score:.1f})" for score, tex in over if tex not in HANDLED]
    check("b. every mirrored picture with added detail has a flat mapping", not unhandled,
          f"over {ADDED}: {[f'0x{t:03x} ({s:.1f})' for s, t in over]}; without one: {unhandled or 'none'}")
    bezel = next((x for x in scored if x[1] == 0x5E0), None)
    check("c. the bezel is found and scores above the line", bezel is not None and bezel[0] >= ADDED,
          f"{bezel[0]:.2f} {bezel[2]}" if bezel else "not found")
    header = (ROOT / "port/include/gevr_bezel.h").read_text(encoding="utf-8")
    key = int(re.search(r"GEVR_BEZEL_PACK_KEY (0x[0-9A-Fa-f]+)u", header).group(1), 16)
    fmt = int(re.search(r"GEVR_BEZEL_PACK_FMT (\d+)", header).group(1))
    siz = int(re.search(r"GEVR_BEZEL_PACK_SIZ (\d+)", header).group(1))
    want = "GOLDENEYE#%08X#%d#%d_all.png" % (key, fmt, siz)
    renderer = (ROOT / "port/fast3d/gfx_pc.cpp").read_text(encoding="utf-8", errors="replace")
    check("c. the bezel's pack name is the one gevr_bezel.h and gfx_pc.cpp look for",
          bezel is not None and bezel[2] == want and renderer.count("0x%08Xu, %d, %d" % (key, fmt, siz)) == 2,
          f"ROM texture 0x5e0 is {bezel[2] if bezel else '?'}; the header's {want}")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
