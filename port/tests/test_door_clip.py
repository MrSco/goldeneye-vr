"""Check the real door clip (doorBuildClippedVertices) on rising doors (#381).

Without a cartridge: Dam's rising door (its vertices are in door_clip_native.c).
With GEVR_GE_ROM set to a GoldenEye 007 (USA) .z64 (the player's own): every
door of every solo and multiplayer setup is listed, and every rising door
model that clips to its box is clipped at open fractions from shut to open.
Each vertex past the frame line must come down onto it with the texture
coordinates its own triangles give that spot (the affine map of each upright
triangle it belongs to), so no folded vertex takes another face's picture; a
vertex in no upright triangle keeps its own; the rest stay as they are.
"""

import argparse
import collections
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
PROPOBJ = "src/game/propobj.c"
FRACS = [0, 0.05, 0.1, 0.2, 0.25, 0.3, 0.4, 0.5, 0.6, 0.7, 0.75, 0.8, 0.9, 0.95, 0.99, 1]
TOLERANCE = 2   # s and t are 10.5 fixed point (1/32 texel); the clip divides in integers


def function(source, signature):
    start = source.index(signature)
    end = source.index("{", start) + 1
    depth = 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]


def build(directory, propobj):
    code = function(propobj, "void doorBuildClippedVertices(")
    fixture = (ROOT / "port/tests/door_clip_native.c").read_text(encoding="utf-8")
    source = directory / "door_clip.c"
    exe = directory / "door_clip.exe"
    source.write_text(fixture.replace("/* INSERT_PRODUCTION_CODE */", code), encoding="utf-8")
    cc = os.environ.get("CC") or shutil.which("clang") or "gcc"
    build = subprocess.run([cc, "-std=c11", "-O2", "-fms-extensions", "-Wno-pointer-to-int-cast",
                            "-DGEVR=1", "-DPLATFORM_64BIT=1", "-D_LANGUAGE_C=1", "-DVERSION=2",
                            "-DVERSION_US=1", "-DLANG_US=1",
                            *("-I" + str(ROOT / path) for path in
                              (".", "port/include", "include", "src", "src/game")),
                            str(source), "-o", str(exe)], text=True, capture_output=True)
    if build.returncode:
        raise RuntimeError(build.stderr)
    return exe


def sub(a, b):
    return [a[i] - b[i] for i in range(3)]


def dot(a, b):
    return sum(a[i] * b[i] for i in range(3))


def cross(a, b):
    return [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]


def upright(tri, verts):
    """True for a triangle standing straight up (its plane holds the vertical)"""
    p = [verts[i][:3] for i in tri]
    n = cross(sub(p[1], p[0]), sub(p[2], p[0]))
    length = dot(n, n) ** 0.5
    return length > 0 and abs(n[1]) < 1e-3 * length


def affine_st(tri, verts, point):
    """The texture coordinates the triangle's own mapping gives a point of its plane"""
    p = [verts[i][:3] for i in tri]
    e1, e2, q = sub(p[1], p[0]), sub(p[2], p[0]), sub(point, p[0])
    a11, a12, a22 = dot(e1, e1), dot(e1, e2), dot(e2, e2)
    b1, b2 = dot(q, e1), dot(q, e2)
    det = a11 * a22 - a12 * a12
    u = (b1 * a22 - b2 * a12) / det
    v = (a11 * b2 - a12 * b1) / det
    st = [verts[i][3:] for i in tri]
    return tuple(st[0][k] + u * (st[1][k] - st[0][k]) + v * (st[2][k] - st[0][k]) for k in range(2))


def check_clip(name, verts, tris, cutoff, got):
    """Problems with one clip of one model, as text, and how many folded
    vertices were held to their triangles' mapping"""
    problems = []
    held = 0
    owners = collections.defaultdict(list)
    for tri in tris:
        for i in set(tri):
            owners[i].append(tri)
    for i, (src, out) in enumerate(zip(verts, got)):
        x, y, z, s, t = src
        if y < cutoff:
            if tuple(out) != tuple(src):
                problems.append("vertex %d below the line changed: %s -> %s" % (i, src, out))
            continue
        if (out[0], out[1], out[2]) != (x, cutoff, z):
            problems.append("vertex %d at %s not folded to y %d: %s" % (i, src, cutoff, out))
            continue
        faces = [tri for tri in owners[i] if upright(tri, verts)]
        if not faces:
            if owners[i] and (out[3], out[4]) != (s, t):
                problems.append("vertex %d of a level face took other coordinates: %s -> %s" % (i, src, out))
            continue
        held += 1
        for tri in faces:
            want = affine_st(tri, verts, (x, cutoff, z))
            if abs(out[3] - want[0]) > TOLERANCE or abs(out[4] - want[1]) > TOLERANCE:
                problems.append("vertex %d %s folded to y %d has s %d t %d; its triangle %s gives s %.0f t %.0f"
                                % (i, src, cutoff, out[3], out[4], tri, want[0], want[1]))
                break
    return problems, held


def census(exe, directory, rom_path):
    """Every rising door model of every setup, clipped from shut to open; failures by model"""
    sys.path.insert(0, str(ROOT / "port/tests"))
    import door_models as dm  # noqa: E402

    rom = dm.probe.load_rom(rom_path)
    models = dm.prop_models()
    rising = collections.defaultdict(set)
    other = collections.defaultdict(set)
    count = 0
    for _setup, where, obj, flags, dtype in dm.doors(rom):
        count += 1
        if dtype == dm.DOORTYPE_VERTICAL:
            (rising if flags & dm.DOORFLAG_CLIP_TO_BBOX else other)[models[obj]].add(where)
    meshes = {name: dm.clip_mesh(rom, name) for name in sorted(rising)}
    data = directory / "doors.txt"
    with open(data, "w") as f:
        f.write("frac %s\n" % " ".join(str(v) for v in FRACS))
        for name, (box, verts, _tris) in meshes.items():
            f.write("door %s %d %r %r\n" % (name, len(verts), box[2], box[3]))
            f.writelines("%d %d %d %d %d\n" % v for v in verts)
    out = subprocess.run([str(exe), str(data)], text=True, capture_output=True, check=True).stdout.split("\n")
    failures = {}
    held = collections.Counter()
    line = 0
    while line < len(out) and out[line].startswith("clip "):
        _, name, frac, cutoff = out[line].split()
        verts, tris = meshes[name][1], meshes[name][2]
        got = [tuple(int(v) for v in out[line + 1 + i].split()) for i in range(len(verts))]
        line += 1 + len(verts)
        problems, n = check_clip(name, verts, tris, int(cutoff), got)
        held[name] += n
        if problems:
            failures.setdefault(name, []).append("open %s: %s" % (frac, problems[0]))
    print("census: %d doors; %d rising door models clip to their box:" % (count, len(rising)))
    for name, (box, verts, tris) in meshes.items():
        print("  %-18s %3d vertices %3d triangles %4d folds checked  %-4s %s" % (
              name, len(verts), len(tris), held[name], "FAIL" if name in failures else "ok",
              ", ".join(sorted(rising[name]))))
    print("  rising doors that never clip: %s" % "; ".join(
        "%s (%s)" % (name, ", ".join(sorted(where))) for name, where in sorted(other.items())))
    return failures


def run(directory, propobj, expect_pass, rom):
    exe = build(directory, propobj)
    result = subprocess.run([str(exe)], text=True, capture_output=True)
    if expect_pass:
        assert result.returncode == 0, result.stderr
        print(result.stdout.strip())
    else:
        assert result.returncode != 0, "baseline unexpectedly passed"
        assert "FAIL: half risen: vertex 6" in result.stderr, result.stderr
        print("PASS: baseline gives the rising door's top edge its underside's texture coordinates")
    if not rom:
        return
    failures = census(exe, directory, rom)
    if expect_pass:
        assert not failures, "\n".join("%s: %s" % (name, msgs[0]) for name, msgs in failures.items())
        print("PASS: every rising door model folds into its frame with its own picture, shut to open")
    else:
        assert failures, "baseline unexpectedly passed the cartridge's doors"
        print("PASS: baseline smears %d of the cartridge's rising door models: %s"
              % (len(failures), ", ".join(sorted(failures))))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--baseline-ref", help="Verify that this Git revision fails the regression")
    args = parser.parse_args()
    rom = os.environ.get("GEVR_GE_ROM")
    if not rom or not Path(rom).is_file():
        print("SKIP: the cartridge's door models (set GEVR_GE_ROM to a GoldenEye 007 (USA) .z64)")
        rom = None
    with tempfile.TemporaryDirectory(prefix="gevr-door-clip-") as tmp:
        directory = Path(tmp)
        run(directory, (ROOT / PROPOBJ).read_text(encoding="utf-8"), True, rom)
        if args.baseline_ref:
            old = subprocess.check_output(["git", "show", f"{args.baseline_ref}:{PROPOBJ}"],
                                          cwd=ROOT, text=True, encoding="utf-8")
            run(directory, old, False, rom)
