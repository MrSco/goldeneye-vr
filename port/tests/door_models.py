"""Every door in GoldenEye's setups, and the clipped mesh of each rising door's model.

Read from the player's own cartridge (GoldenEye 007 USA .z64), file offsets
from port/src/gevr_rom_manifest.c. Used by test_door_clip.py.
"""
import re
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import gevr_model_probe as probe  # noqa: E402

# propdef record sizes in words, by type (setup.c sizepropdef), as test_speedboat.py
WORDS = [1, 64, 2, 32, 33, 32, 0x3b, 0x21, 0x22, 7, 0x40, 0x95, 32, 0x36, 3, 32, 32, 32, 3, 4, 0x2d, 0x22,
         4, 4, 1, 2, 2, 2, 2, 2, 4, 1, 4, 5, 1, 4, 32, 10, 4, 0x2c, 0x2d, 32, 32, 32, 5, 0x38, 7, 37, 1]
PROPDEF_DOOR, PROPDEF_END = 1, 48
DOORTYPE_VERTICAL = 4
DOORFLAG_CLIP_TO_BBOX = 4

# setup file -> where it is played
SETUPS = {
    "UsetupdamZ": "Dam", "UsetuparkZ": "Facility", "UsetuprunZ": "Runway", "UsetupsevxZ": "Surface 1",
    "UsetupsevbunkerZ": "Bunker 1", "UsetupsiloZ": "Silo", "UsetupdestZ": "Frigate", "UsetupsevxbZ": "Surface 2",
    "UsetupsevbZ": "Bunker 2", "UsetupstatueZ": "Statue", "UsetuparchZ": "Archives", "UsetuppeteZ": "Streets",
    "UsetupdepoZ": "Depot", "UsetuptraZ": "Train", "UsetupjunZ": "Jungle", "UsetupcontrolZ": "Control",
    "UsetupcaveZ": "Caverns", "UsetupcradZ": "Cradle", "UsetupaztZ": "Aztec", "UsetupcrypZ": "Egyptian",
    "UsetuplenZ": "Cuba", "UsetuprefZ": "Complex", "UsetupdishZ": "Temple", "UsetupimpZ": "Basement",
    "UsetupashZ": "Stack", "UsetupameZ": "Library", "UsetupoatZ": "Caves",
}


def level(setup):
    """Where a setup file is played (chraidata.c setup_text_pointers; "Ump_" for multiplayer)"""
    if setup.startswith("Ump_"):
        return "MP " + SETUPS.get("U" + setup[4:], setup)
    return SETUPS.get(setup, setup)


def manifest_names():
    rx = re.compile(r"/\*\s*\S+\s+(U\S*setup\S*Z)\s*\*/")
    text = (ROOT / "port/src/gevr_rom_manifest.c").read_text(encoding="utf-8")
    return rx.findall(text)


def prop_models():
    """PROP index -> model name (assets/obseg/prop/propItemModelFileRecord.inc.c order)"""
    text = (ROOT / "assets/obseg/prop/propItemModelFileRecord.inc.c").read_text(encoding="utf-8")
    return re.findall(r"#include <assets/obseg/prop/([^/]+)/propFileRecord\.inc\.c>", text)


def file_bytes(rom, name):
    off, size = probe.manifest_lookup(name)
    blob = rom[off:off + size]
    return probe.decompress_1172(blob) if blob[:2] == b"\x11\x72" else blob


def doors(rom):
    """(setup, level, prop index, flags, type) for every door in every setup"""
    out = []
    for name in manifest_names():
        setup = file_bytes(rom, name)
        o = struct.unpack_from(">I", setup, 12)[0]   # header word 3: the propdefs
        while setup[o + 3] != PROPDEF_END:
            kind = setup[o + 3]
            if kind == PROPDEF_DOOR:
                obj = struct.unpack_from(">h", setup, o + 4)[0]
                flags, dtype = struct.unpack_from(">HH", setup, o + 0x98)
                out.append((name, level(name), obj, flags, dtype))
            o += 4 * WORDS[kind]
    return out


def header_counts(model):
    line = (ROOT / "assets/obseg/prop" / model / "ModelFileHeader.inc.c").read_text(encoding="utf-8")
    args = re.search(r"MODELFILEHEADER\((.*)\)", line).group(1).split(",")
    return int(args[4]), int(args[8])


def clip_mesh(rom, model):
    """The model's bounding box (xmin xmax ymin ymax zmin zmax), its clipped
    vertices [(x, y, z, s, t)] and the triangles its lists draw from them"""
    num_switches, num_textures = header_counts(model)
    d = file_bytes(rom, "P%sZ" % model)
    root = 4 * num_switches + 12 * num_textures
    be32 = lambda o: struct.unpack_from(">I", d, o)[0]
    node_box = probe.ofs(be32(root + 20))
    node_dl = probe.ofs(be32(node_box + 20))
    assert struct.unpack_from(">H", d, node_box)[0] & 0xff == 10, model
    assert struct.unpack_from(">H", d, node_dl)[0] & 0xff == 24, model
    box = struct.unpack_from(">6f", d, probe.ofs(be32(node_box + 4)) + 4)
    rod = probe.ofs(be32(node_dl + 4))
    vtx = probe.ofs(be32(rod + 8))
    nv = struct.unpack_from(">h", d, rod + 12)[0]
    verts = [struct.unpack_from(">hhh2xhh", d, vtx + 16 * i) for i in range(nv)]
    tris = []
    for gdl in (be32(rod), be32(rod + 4)):
        tris += list_triangles(d, probe.ofs(gdl), vtx, nv)
    return box, verts, tris


def list_triangles(d, o, vtx, nv):
    """Triangles (vertex indices) a model list draws: G_VTX, G_TRI1, GoldenEye's G_TRI4"""
    tris = []
    if o is None:
        return tris
    slots = [None] * 16
    while True:
        w0, w1 = struct.unpack_from(">II", d, o)
        op = w0 >> 24
        if op == 0x04:   # G_VTX
            first, count = (w0 >> 16) & 0xf, (w0 & 0xffff) // 16
            seg, addr = w1 >> 24, w1 & 0xffffff
            base = addr // 16 if seg == 4 else (addr - vtx) // 16
            for k in range(count):
                slots[first + k] = base + k
        elif op == 0xbf:   # G_TRI1
            tris.append(tuple(slots[((w1 >> s) & 0xff) // 10] for s in (16, 8, 0)))
        elif op == 0xb1:   # G_TRI4
            for k in range(4):
                a, b, c = (w1 >> (8 * k)) & 0xf, (w1 >> (8 * k + 4)) & 0xf, (w0 >> (4 * k)) & 0xf
                if a or b or c:
                    tris.append((slots[a], slots[b], slots[c]))
        elif op == 0xb8:   # G_ENDDL
            break
        o += 8
    for t in tris:
        assert all(v is not None and 0 <= v < nv for v in t), t
    return tris
