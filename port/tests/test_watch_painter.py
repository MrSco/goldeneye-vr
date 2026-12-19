"""Painter's sections (issue #440): the class guard for depth-tested lists the N64 drew in order.

The cartridge's pause watch (Csuit_lf_handZ, and the gadget watches Gwatch*, Gtrigger) draws its
dial disc and ticks after the raised bezel ring, without depth: the later layers paint over the
ring's inner band. Since #238 the port depth-tests the watch arm, so the ring won and the HD
packs' bezel art showed doubled ticks and stray numbers. gevrModelConvert now finds those
sections from the geometry (gevr_model.h) and the renderer draws them painter's style.

This test runs the production converter (port/src/gevr_model.c) on every first-person model of
the ROM (each G* model and the pause watch arm) through gevr_painter_test.c and checks:
  - the models with sections are exactly the watches, with their marker ranges;
  - the texture-marker expansion (tex.c's texLoadFromGdl hooks) puts the begin tag before the
    section's first marker and the end tag after its last, carrying the reach;
  - the pause watch's section covers the bezel ring, the dial and the long ticks (0x5e0, 0x648,
    0x809), and its reach clears three times the ring's relief over the dial, measured here
    independently from the exported geometry (tools/gevr_model_export.py).
test_watch_bezel_play.py checks the drawn result against the GLideN64 reference crop.

Usage: test_watch_painter.py [ROM]   (else GEVR_GE_ROM, else the usual ROM search)
"""
from pathlib import Path
import contextlib
import io
import math
import os
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
sys.path.insert(0, str(Path(__file__).resolve().parent))
import gevr_model_export as export  # noqa: E402
import gevr_model_probe as probe  # noqa: E402
from test_boot_straight import find_rom  # noqa: E402

# marker ranges (first, last) of each model's sections, in list order
EXPECTED = {
    "Csuit_lf_handZ": [(2, 4)],
    "GwatchlaserZ": [(1, 4)],
    "GtriggerZ": [(1, 4)],
    "GwatchcommunicatorZ": [(1, 3)],
    "GwatchgeigercounterZ": [(1, 3)],
    "GwatchidentifierZ": [(1, 3)],
    "GwatchmagnetattractZ": [(1, 3)],
    "GwatchmagnetrepelZ": [(1, 3)],
}
PAUSE_WATCH_NODE = 0x2f8          # Csuit_lf_handZ's dial list
PAUSE_WATCH_TEXTURES = ["5e0", "648", "809"]


def first_person_models():
    rx = re.compile(r"\{\s*0x[0-9A-Fa-f]+,\s*\d+,\s*\d\s*\},\s*/\*\s*\S+\s+(\S+)\s*\*/")
    names = []
    with open(probe.MANIFEST, encoding="utf-8") as f:
        for line in f:
            m = rx.search(line)
            if m and (re.match(r"G[A-Za-z0-9_]*Z$", m.group(1)) or m.group(1) == "Csuit_lf_handZ"):
                names.append(m.group(1))
    return sorted(set(names))


def counts(name):
    try:
        ns, _, nt = export.header_counts(name)
    except SystemExit:
        return None
    return ns, nt


def sub(a, b):
    return [a[0] - b[0], a[1] - b[1], a[2] - b[2]]


def dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def cross(a, b):
    return [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]


def unit_normal(P):
    n = cross(sub(P[1], P[0]), sub(P[2], P[0]))
    length = math.sqrt(dot(n, n))
    return [x / length for x in n] if length > 1e-6 else None


def inside(p, P):
    v0, v1, v2 = sub(P[2], P[0]), sub(P[1], P[0]), sub(p, P[0])
    d00, d01, d11, d20, d21 = dot(v0, v0), dot(v0, v1), dot(v1, v1), dot(v2, v0), dot(v2, v1)
    den = d00 * d11 - d01 * d01
    if abs(den) < 1e-9:
        return False
    u = (d11 * d20 - d01 * d21) / den
    v = (d00 * d21 - d01 * d20) / den
    return u >= 0 and v >= 0 and u + v <= 1


def ring_relief(rom):
    """How far the pause watch's bezel ring (0x5e0) rises over the dial and ticks drawn after
    it: from each later triangle's centre and corners, along its normal, to the ring above."""
    off, size = probe.manifest_lookup("Csuit_lf_handZ")
    data = probe.decompress_1172(rom[off:off + size])
    ns, _, nt = export.header_counts("Csuit_lf_handZ")
    with contextlib.redirect_stdout(io.StringIO()):
        out = export.Model(data, ns, nt).export("Csuit_lf_handZ")
    verts = out["verts"]
    tris = [([verts[i]["local"] for i in t["v"]], verts[t["v"][0]]["mtx"], "%03x" % t["tex"])
            for t in out["tris"] if t["node"] == PAUSE_WATCH_NODE and t["dl"] == "primary"]
    ring = [(P, m, unit_normal(P)) for P, m, tex in tris if tex == "5e0" and unit_normal(P)]
    later = [(P, m) for P, m, tex in tris if tex in ("648", "809")]
    assert len(ring) > 50 and len(later) > 20, (len(ring), len(later))
    relief = 0.0
    for P, m in later:
        n = unit_normal(P)
        if n is None:
            continue
        centre = [sum(p[k] for p in P) / 3 for k in range(3)]
        for c in [centre] + [[0.8 * p[k] + 0.2 * centre[k] for k in range(3)] for p in P]:
            for Q, mq, nq in ring:
                if mq != m or dot(nq, n) < 0.2:
                    continue
                h = dot(nq, sub(Q[0], c)) / dot(n, nq)
                if 0 < h < 100 and inside([c[k] + h * n[k] for k in range(3)], Q):
                    relief = max(relief, h)
    return relief


def main():
    rom_path = sys.argv[1] if len(sys.argv) > 1 else os.environ.get("GEVR_GE_ROM") or find_rom()
    assert rom_path and Path(rom_path).is_file(), "no GoldenEye ROM (pass one or set GEVR_GE_ROM)"
    rom = probe.load_rom(rom_path)
    names = first_person_models()
    assert "Csuit_lf_handZ" in names and len(names) > 80, len(names)

    with tempfile.TemporaryDirectory(prefix="watch-painter-") as directory:
        temp = Path(directory)
        exe = temp / "painter.exe"
        subprocess.run([shutil.which("gcc") or "cc", "-std=c11", "-O2", "-D_LANGUAGE_C", "-DGEVR",
                        "-DVERSION_US", "-DPLATFORM_64BIT=1",
                        "-I" + str(ROOT), "-I" + str(ROOT / "include"), "-I" + str(ROOT / "src"),
                        "-I" + str(ROOT / "port/include"),
                        str(ROOT / "port/tests/gevr_painter_test.c"), str(ROOT / "port/src/gevr_model.c"),
                        "-lm", "-o", str(exe)], check=True)
        found, tags, checked, uncounted = {}, {}, 0, []
        for name in names:
            c = counts(name)
            if c is None:
                uncounted.append(name)
                continue
            off, size = probe.manifest_lookup(name)
            sample = temp / "model.bin"
            sample.write_bytes(probe.decompress_1172(rom[off:off + size]))
            run = subprocess.run([str(exe), str(sample), name, str(c[0]), str(c[1])],
                                 capture_output=True, text=True)
            assert run.returncode == 0, (name, run.returncode, run.stdout, run.stderr)
            checked += 1
            sections, expansions = [], []
            for line in run.stdout.splitlines():
                word = line.split()
                if word[0] == "S":
                    sections.append((int(word[1]), int(word[2]), int(word[3]), int(word[4])))
                elif word[0] == "T":
                    expansions.append((int(word[1]), int(word[2]), int(word[3]), word[4:]))
            assert len(sections) == len(expansions), (name, run.stdout)
            for (lst, first, last, reach), (tl, begin, end, textures) in zip(sections, expansions):
                assert tl == lst and begin == first and end == last + 1, (name, run.stdout)
                assert 3 <= reach < 256 and len(textures) == last - first + 1, (name, run.stdout)
            if sections:
                found[name] = sections
                tags[name] = expansions
        sample = None

    print("first-person models converted: %d" % checked)
    # only models with no MODELFILEHEADER line (none expected for G models) may be passed over
    assert not uncounted, "no header counts for: %s" % ", ".join(uncounted)
    got = {name: [(s[1], s[2]) for s in sections] for name, sections in found.items()}
    for name in sorted(set(got) | set(EXPECTED)):
        print("  %-22s %s" % (name, got.get(name)))
    assert got == EXPECTED, "painter's sections changed: %r" % got

    (lst, first, last, reach), = found["Csuit_lf_handZ"]
    textures = tags["Csuit_lf_handZ"][0][3]
    assert textures == PAUSE_WATCH_TEXTURES, textures
    relief = ring_relief(rom)
    print("pause watch: reach %d, ring relief over the dial %.1f" % (reach, relief))
    assert 10 < relief < 20, relief
    assert reach >= 3 * relief, (reach, relief)
    print("watch painter: ok")


if __name__ == "__main__":
    main()
