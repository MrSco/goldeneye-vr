"""The watch bezel's flat mapping for a pack picture, on every ROM model that draws it (issue #440).

  python port/tests/test_watch_bezel.py ROM.z64      (or GEVR_GE_ROM)

The HD packs' bezel picture (texture 0x5e0, GOLDENEYE#5CF42670#4#1_all.png) is a whole bezel
face; the cartridge's ring UVs read half of it mirrored. port/src/gevr_bezel.c gives the ring a
flat mapping while a pack serves the picture. Every ROM model whose lists draw 0x5e0 is found
(not listed by hand), converted by the production converter (gevr_bezel_test.c) and checked
against the model's own geometry, worked out here independently of the C code:

  a. every ring vertex gets a flat UV, inside the picture (0..1 both ways)
  b. no triangle is mirrored: each one's UV winding agrees with its face's, seen from the
     side the triangles face (their winding, as the renderer culls); the cartridge's mapping
     has mirrored ones on the watch arm and the gadget watches, which is the bug
  c. 12 o'clock is up: each vertex's angle in the picture, clockwise from up round the art's
     centre, is its angle round the face clockwise from 12, the dial's doubled hour marker
     (for the watch arm also the hands' rest direction, -z)
  d. without the pack the cartridge's bytes come back exactly; a ring whose file is gone is
     left alone

The ROM is read locally; nothing of it is kept.
"""
from pathlib import Path
import math
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
sys.path.insert(0, str(Path(__file__).resolve().parent))

BEZEL, TWELVE = 0x5E0, 0x5DE
# what the retail ROM has; found from the ROM, this only notices a change
EXPECTED = {"Csuit_lf_handZ", "GtriggerZ", "GwatchcommunicatorZ", "GwatchgeigercounterZ", "GwatchidentifierZ",
            "GwatchlaserZ", "GwatchmagnetattractZ", "GwatchmagnetrepelZ"}


def art_constants():
    text = (ROOT / "port/include/gevr_bezel.h").read_text(encoding="utf-8")
    return [float(re.search(r"#define GEVR_BEZEL_ART_%s ([0-9.]+)f" % k, text).group(1)) for k in "UVR"]


def sub(a, b): return [a[i] - b[i] for i in range(3)]
def dot(a, b): return sum(a[i] * b[i] for i in range(3))
def cross(a, b): return [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]


def unit(a):
    n = math.sqrt(dot(a, a))
    return [x / n for x in a]


def circle_centre(points, normal):
    """the centre of the circle through points in the plane across normal (least squares)"""
    mean = [sum(p[k] for p in points) / len(points) for k in range(3)]
    a = unit(cross(normal, [1, 0, 0] if abs(normal[0]) < 0.9 else [0, 1, 0]))
    b = cross(normal, a)
    xy = [(dot(sub(p, mean), a), dot(sub(p, mean), b)) for p in points]
    # (x - cx)^2 + (y - cy)^2 = r^2  ->  2 cx x + 2 cy y + c = x^2 + y^2, normal equations
    m = [[0.0] * 4 for _ in range(3)]
    for x, y in xy:
        row, z = (2 * x, 2 * y, 1.0), x * x + y * y
        for i in range(3):
            for j in range(3):
                m[i][j] += row[i] * row[j]
            m[i][3] += row[i] * z
    for i in range(3):   # Gauss-Jordan
        piv = max(range(i, 3), key=lambda r: abs(m[r][i]))
        m[i], m[piv] = m[piv], m[i]
        for r in range(3):
            if r != i:
                f = m[r][i] / m[i][i]
                m[r] = [m[r][k] - f * m[i][k] for k in range(4)]
    cx, cy = m[0][3] / m[0][0], m[1][3] / m[1][1]
    return [mean[k] + cx * a[k] + cy * b[k] for k in range(3)]


def draws_bezel(data):
    """a texture marker (0xC0) for 0x5e0 at a command boundary somewhere in the file"""
    for o in range(0, len(data) - 7, 8):
        if data[o] == 0xC0 and struct.unpack_from(">I", data, o + 4)[0] & 0xFFF == BEZEL:
            return True
    return False


def main():
    rom_path = sys.argv[1] if len(sys.argv) > 1 else os.environ.get("GEVR_GE_ROM")
    if not rom_path or not Path(rom_path).is_file():
        from test_split_playtest import find_rom
        rom_path = find_rom()
    if not rom_path:
        print("FAIL: needs the retail ROM (GEVR_GE_ROM)")
        return 1
    import io
    import contextlib
    import gevr_model_export as ex
    import gevr_model_probe as probe
    u0, v0, _ = art_constants()
    rom = probe.load_rom(str(rom_path))
    names = re.findall(r"/\*\s*\S+\s+([CGP][A-Za-z0-9_]+Z)\s*\*/",
                       (ROOT / "port/src/gevr_rom_manifest.c").read_text(encoding="utf-8"))
    assert len(names) > 300, len(names)
    fails = []

    def check(name, ok, detail):
        print(f'{"PASS" if ok else "FAIL"} {name}: {detail}', flush=True)
        if not ok:
            fails.append(name)

    models, mirrored = {}, {}
    for name in names:
        offset, size = probe.manifest_lookup(name)
        data = probe.decompress_1172(rom[offset:offset + size])
        if not draws_bezel(data):
            continue
        with contextlib.redirect_stdout(io.StringIO()):
            ns, _nm, nt = ex.header_counts(name)
            out = ex.Model(data, ns, nt).export(name)
        if any(t["tex"] == BEZEL for t in out["tris"]):
            models[name] = (data, ns, nt, out)
    check("the models that draw the bezel", set(models) == EXPECTED, f"{sorted(models)}")

    compiler = os.environ.get("CC") or shutil.which("gcc") or "cc"
    with tempfile.TemporaryDirectory(prefix="gevr-bezel-") as temporary:
        directory = Path(temporary)
        exe = directory / "bezel.exe"
        subprocess.run([
            compiler, "-std=c11", "-O2", "-fms-extensions", "-include", "stdarg.h", "-include", "stddef.h",
            "-DPLATFORM_64BIT=1", "-D_LANGUAGE_C", "-DGEVR", "-DVERSION_US",
            *["-I" + str(ROOT / p) for p in (".", "include", "src", "src/game", "port/include")],
            str(ROOT / "port/tests/gevr_bezel_test.c"), str(ROOT / "port/src/gevr_model.c"),
            str(ROOT / "port/src/gevr_bezel.c"), "-lm", "-o", str(exe),
        ], check=True)
        for name, (data, ns, nt, out) in sorted(models.items()):
            raw = directory / "native.bin"
            raw.write_bytes(data)
            run = subprocess.run([str(exe), str(raw), name, str(ns), str(nt)], cwd=directory,
                                 capture_output=True, text=True)
            check(f"{name}: converted and run", run.returncode == 0, run.stderr[-800:].strip() or "ok")
            if run.returncode:
                continue
            lines = run.stdout.splitlines()
            got = {}
            for line in lines:
                if line.startswith("V "):
                    x, y, z, s0, t0, s1, t1 = map(int, line.split()[1:])
                    got[(x, y, z, s0, t0)] = (s1, t1)
            field = {l.split()[0]: l.split()[1:] for l in lines if not l.startswith("V ")}
            check(f"{name}: one ring kept, mapped flat with the pack",
                  field.get("RINGS") == ["1", "0"] and field.get("FLAT") == ["1"], f"{field}")
            check(f"{name}: d. the cartridge's bytes back without the pack", field.get("RESTORED") == ["1"],
                  f"RESTORED {field.get('RESTORED')}")
            check(f"{name}: d. a ring whose file is gone is left alone", field.get("STALE") == ["1", "0"],
                  f"STALE {field.get('STALE')} (unchanged, none kept)")
            V = out["verts"]
            ring_tris = [t for t in out["tris"] if t["tex"] == BEZEL]
            ring = sorted({i for t in ring_tris for i in t["v"]})
            key = {i: tuple(V[i]["local"]) + tuple(V[i]["st"]) for i in ring}
            missing = [i for i in ring if key[i] not in got]
            check(f"{name}: a. every ring vertex mapped flat", not missing and len(got) == len(set(key.values())),
                  f"{len(ring)} ring vertices, {len(got)} moved, {len(missing)} not")
            if missing:
                continue
            uv = {i: (got[key[i]][0] / 2048.0, got[key[i]][1] / 1024.0) for i in ring}
            outside = [uv[i] for i in ring if not (0 <= uv[i][0] <= 1 and 0 <= uv[i][1] <= 1)]
            check(f"{name}: a. inside the picture", not outside,
                  f"u {min(u for u, _ in uv.values()):.3f}..{max(u for u, _ in uv.values()):.3f}, "
                  f"v {min(v for _, v in uv.values()):.3f}..{max(v for _, v in uv.values()):.3f}")

            # the face: the side the ring's triangles face (counter-clockwise front, as culled)
            P = {i: V[i]["local"] for i in ring}
            front = unit([sum(c) for c in zip(*(cross(sub(P[t["v"][1]], P[t["v"][0]]), sub(P[t["v"][2]], P[t["v"][0]]))
                                                for t in ring_tris))])
            # 12 o'clock: the dial's hour markers, one at 3, 6 and 9 and a pair at 12
            marks = []
            for t in (t for t in out["tris"] if t["tex"] == TWELVE):
                pts = [V[i]["local"] for i in t["v"]]
                group = next((g for g in marks if any(p in g for p in pts)), None)
                if group is None:
                    marks.append(list(pts))
                else:
                    group.extend(pts)
            changed = True
            while changed:
                changed = False
                for a in range(len(marks)):
                    for b in range(a + 1, len(marks)):
                        if any(p in marks[b] for p in marks[a]):
                            marks[a] += marks.pop(b)
                            changed = True
                            break
                    if changed:
                        break
            centres = [[sum(p[k] for p in g) / len(g) for k in range(3)] for g in marks]
            pair = min(((a, b) for a in range(len(centres)) for b in range(a + 1, len(centres))),
                       key=lambda ab: math.dist(centres[ab[0]], centres[ab[1]]))
            hub = circle_centre([P[i] for i in ring], front)

            def flat_dir(p):
                d = sub(p, hub)
                return unit(sub(d, [dot(d, front) * f for f in front]))
            # between the pair, round the centre
            up = unit([a + b for a, b in zip(flat_dir(centres[pair[0]]), flat_dir(centres[pair[1]]))])
            right = cross(up, front)
            if name == "Csuit_lf_handZ":
                check(f"{name}: c. 12 o'clock along the hands' rest direction (-z)", dot(up, [0, 0, -1]) > 0.99,
                      f"up ({up[0]:.2f} {up[1]:.2f} {up[2]:.2f})")

            def tri_sign(t, coords):
                a, b, c = (coords[i] for i in t["v"])
                return (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
            # the face's own 2D coordinates as seen from the front: x right, y DOWN (as the picture's v)
            face = {i: (dot(sub(P[i], hub), right), -dot(sub(P[i], hub), up)) for i in ring}
            flat_bad = sum(1 for t in ring_tris if tri_sign(t, face) * tri_sign(t, uv) <= 0)
            cart = {i: tuple(V[i]["st"]) for i in ring}
            signs = [tri_sign(t, face) * tri_sign(t, cart) for t in ring_tris]
            cart_mixed = min(sum(s > 0 for s in signs), sum(s < 0 for s in signs))
            check(f"{name}: b. no triangle mirrored", flat_bad == 0,
                  f"{flat_bad} of {len(ring_tris)} flat; the cartridge's mapping has {cart_mixed} the other way")
            mirrored[name] = cart_mixed
            worst = 0
            for i in ring:
                q = sub(P[i], hub)
                if math.hypot(dot(q, right), dot(q, up)) < 1e-3:
                    continue
                geo = math.degrees(math.atan2(dot(q, right), dot(q, up)))
                art = math.degrees(math.atan2(uv[i][0] - u0, v0 - uv[i][1]))
                worst = max(worst, abs((geo - art + 180) % 360 - 180))
            check(f"{name}: c. 12 o'clock up, each vertex at its own angle", worst < 1,
                  f"worst difference {worst:.2f} degrees (face {front[0]:.2f} {front[1]:.2f} {front[2]:.2f}, "
                  f"up {up[0]:.2f} {up[1]:.2f} {up[2]:.2f})")
    # the bug, as reported: the watch arm's ring reads part of the picture mirrored (the gadget
    # watches' too; the laser and trigger rings' small ones walk it one way only)
    check("b. the cartridge's mapping mirrors part of the watch arm's ring (issue #440)",
          mirrored.get("Csuit_lf_handZ", 0) > 0, f"mirrored triangles by model: {mirrored}")
    print("watch bezel: %s (%d models)" % ("FAIL" if fails else "ok", len(models)))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
