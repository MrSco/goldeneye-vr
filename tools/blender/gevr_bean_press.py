"""Blender modelling pass for the release trigger. Run from gevr_bean_handpatch.py."""

import sys

import bmesh
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree


def sculpt(v, face):
    # Looking along the palm, X runs wrist to knuckles, Y index to little
    # finger, Z back to palm. The three rims start at 0, 100 and 200.
    def strip(a, b):
        assert len(a) == len(b)
        for i in range(len(a) - 1):
            face(*dict.fromkeys((a[i], a[i + 1], b[i + 1], b[i])))

    # Index pad. Roll the missing side from the outer ridge to the nail.
    v.update(
        i0=(295, -166, -10),
        i1=(348, -184, 0),
        i2=(412, -209, 24),
        i3=(476, -236, 103),
        i4=(478, -238, 149),
        i5=(460, -226, 202),
        i6=(451, -232, 231),
    )
    strip(
        [56, 57, 58, 60, 61, 62, 63, 64, 65, 66, 67, 68, 69, 70, 71],
        ["i0", "i1", "i2", "i2", "i2", "i3", "i4", "i4", "i4", "i5", "i6", "i6", 72, 72, 72],
    )
    face(58, 59, 60)
    strip(["i0", "i1", "i2", "i3", "i4", "i5", "i6", 72], [5, 4, 3, 2, 1, 0, 74, 73])
    # Thumb mound and pad.
    v.update(
        t0=(53, -57, 205), t1=(116, -110, 248), t2=(175, -158, 285), t3=(213, -181, 303), t4=(244, -204, 326)
    )
    strip([23, 22, 20, 19, 18, 17, 16], ["t0", "t1", "t2", "t3", "t4", "t4", 15])
    face(20, 21, 22)
    strip(["t0", "t1", "t2", "t3", "t4", 15], [9, 10, 11, 12, 13, 14])
    # Middle finger. Keep the nail edge and ease the fold at the joint.
    v.update(m0=(336, -55, -70), m1=(442, -85, -36), m2=(431, -93, 66), m4=(350, -62, 137))
    strip([33, 34, 35, 36, 37, 38, 39, 40, 41], ["m0", "m1", "m2", 48, 48, "m4", "m4", 47, 46])
    face(41, 46, 45)
    face(41, 43, 42)
    face(41, 44, 43)
    face(41, 45, 44)
    strip(["m0", "m1", "m2"], [50, 49, 48])
    face(48, 47, "m4")
    # Ring finger, the inside of the bend, then the back of the knuckle.
    v.update(r0=(362, 26, -98), r1=(456, -10, -21), r2=(444, 22, 60), r3=(411, 59, 97), r4=(343, 76, 120))
    strip([218, 200, 201, 202, 203], ["r0", "r1", "r2", "r2", "r2"])
    strip(["r0", "r1", "r2", 203], [215, 214, 213, "r3"])
    strip([203, 204, 205, 206, 207, 208], ["r3", "r4", "r4", 212, 211, 210])
    face(208, 209, 210)
    face(213, 212, "r4", "r3")
    # Little finger, including the outside ridge and the fingertip.
    v.update(l0=(375, 161, -94), l1=(469, 154, -23), l2=(469, 159, 45), l3=(401, 170, 137))
    strip([108, 109, 110, 111, 112, 113], ["l0", "l0", "l1", "l2", "l2", "l2"])
    strip(["l0", "l1", "l2", 113, 114, 115, 116], [104, 103, 102, 101, 100, "l3", 121])
    face(100, 121, "l3")
    face(116, 117, 118, 119, 120, 121)

    # Run each side of the finger back to the web independently. The
    # ridge between the two flexion creases is well behind the PIP joint.
    v.update(
        d0=(244, -37, -106), d1=(220, 57, -91), d2=(193, 152, -87),
        d3=(130, 156, -87), d4=(137, 79, -116), d5=(165, 30, -133),
        w0=(247, -40, -13), w1=(229, 53, -19), w2=(207, 132, -37),
        a0=(299, -52, -116), a1=(297, -47, -74), a2=(279, -51, -20),
        b0=(267, -13, -124), b1=(270, -31, -72), b2=(271, -20, -24),
        c0=(244, 29, -112), c1=(262, 42, -74), c2=(260, 33, -26),
        e0=(228, 81, -107), e1=(242, 67, -69), e2=(241, 76, -28),
        f0=(214, 127, -99), f1=(232, 145, -71), f2=(232, 125, -26),
    )
    strip([33, "m0", 50], ["a0", "a1", "a2"])
    strip(["a0", "a1", "a2"], ["d0", "d0", "w0"])
    strip(["b0", "b1", "b2"], ["d0", "d0", "w0"])
    strip(["b0", "b1", "b2"], [218, 217, 216])
    strip(["b0", "c0", "c1", "c2", "b2"], [218, "r0", 215, 216, 216])
    strip(["c0", "c1", "c2"], ["d1", "d1", "w1"])
    strip(["e0", "e1", "e2"], ["d1", "d1", "w1"])
    strip(["e0", "e1", "e2", "f2"], [108, 107, 106, 105])
    strip(["e0", "f0", "f1", "f2"], [108, "l0", 104, 105])
    strip(["f0", "f1", "f2"], ["d2", "w2", "w2"])
    face(32, 33, "a0")
    face(32, "a0", "d0")
    face("d0", "b0", "c0", "d1")
    face("d1", "e0", "f0", "d2")
    strip(["w0", "b2", "c2"], ["w1", "w1", "w1"])
    face("w1", "e2", "f2", "w2")
    strip([31, "d5", "d4", "d3"], [32, "d0", "d1", "d2"])
    face(30, 31, "d5", "d4")
    face(30, "d4", "d3")

    # Inside of the palm, thenar and hypothenar pads and cut wrist.
    v.update(
        p0=(269, -65, 18),
        p1=(216, 9, 14),
        p2=(192, 75, 6),
        p3=(166, 115, -3),
        p4=(160, 161, -45),
        p5=(104, 157, -38),
        p6=(107, 112, 23),
        p7=(151, 37, 32),
        h0=(-28, 18, 133),
        h1=(41, 91, 100),
        h2=(52, 133, 35),
        h3=(39, 146, -49),
        h4=(-28, 92, 21),
        h5=(-45, 57, 65),
    )
    strip([55, 56, "i0", 5], [54, 53, 52, 6])
    face(6, 52, 51, "p0")
    face(51, 50, "a2", "p0")
    face("a2", "w0", "p0")
    strip(["w0", "w1", "w2"], ["p1", "p2", "p3"])
    face("w0", "p1", "p0")
    face(6, "p0", 7)
    strip(["p0", "p1", "p2", "p3", "p4"], [7, "p7", "p7", "p6", "p5"])
    face(7, 8, "p7")
    face("p7", 8, "p6")
    strip(["w2", "d2", "d3", 30], ["p4", "p4", "p5", "h3"])
    face("p4", "p3", "w2")
    strip(["p5", "p6", 8, 9, "t0"], ["h3", "h2", "h1", "h0", "h0"])
    face("t0", "h0", 23)
    strip([24, 23, "h0", "h1", "h2", "h3"], [25, "h5", "h5", "h4", "h4", 30])
    face(25, 26, 27, "h5")
    face("h5", 27, 28, "h4")
    face("h4", 28, 29, 30)


def main(src, out):
    mesh = np.load(src)
    xyz = mesh["xyz"]
    bm = bmesh.new()
    weld = {}
    raw = []
    for p in xyz:
        key = tuple(np.rint(p * 1000))
        if key not in weld:
            weld[key] = bm.verts.new(p)
        raw.append(weld[key])
    for i in range(0, len(raw), 3):
        bm.faces.new(raw[i : i + 3])

    def component(seed):
        found = {seed}
        todo = [seed]
        while todo:
            for e in todo.pop().link_edges:
                for v in e.verts:
                    if v not in found:
                        found.add(v)
                        todo.append(v)
        return {tuple(v.co) for v in found}

    little = component(raw[mesh["rim1"][0]])
    ring = component(raw[mesh["rim2"][0]])
    original = set(bm.faces)
    origin = np.array([-555, -445, -3230])
    y = np.array([-160, -307, 40], float)
    y /= np.linalg.norm(y)
    z = np.cross([115, 95, 380], y)
    z /= np.linalg.norm(z)
    axes = np.stack([np.cross(y, z), y, z])
    refs = {100 * i + j: int(k) for i in range(3) for j, k in enumerate(mesh[f"rim{i}"])}
    names = {k: raw[i] for k, i in refs.items()}
    local = {}

    def face(*ids):
        for k in ids:
            if k not in names:
                names[k] = bm.verts.new(origin + local[k] @ axes)
        bm.faces.new([names[k] for k in ids])

    sculpt(local, face)
    assert all(e.is_manifold for e in bm.edges)
    bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if f not in original])
    # Keep the terminal pads in a descending arc toward the little
    # finger. Shape the original, narrow sides before subdividing the webs.
    before = {v: tuple(v.co) for v in bm.verts}
    label = {v: k for k, v in names.items()}
    for v, co in before.items():
        x, y, z = axes @ (co - origin)
        if co in little or str(label.get(v)).startswith("l"):
            curl = max(0, z - 85)
            x = (x - 350) * 0.92 + 300 - 0.88 * curl
            y = (y - 139) * 1.08 + 110 - 0.13 * curl
            z = z * 0.91 - 0.08 * curl
        elif co in ring or str(label.get(v)).startswith("r"):
            x -= 21 + 0.26 * max(0, z - 80)
            y = (y - 5) * 0.96 + 9 - 0.30 * max(0, z - 38)
            z += 0.25 * max(0, z - 85)
        else:
            continue
        v.co = origin + np.array([x, y, z]) @ axes
    anchors = {tuple(v.co): k for k, v in names.items()}
    source = {tuple(v.co): before[v] for v in raw}
    edges = [e for e in bm.edges if all(f not in original for f in e.link_faces) and e.calc_length() > 42]
    bmesh.ops.subdivide_edges(bm, edges=edges, cuts=1, use_grid_fill=True)
    bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 3])
    label = {v: anchors[tuple(v.co)] for v in bm.verts if tuple(v.co) in anchors}
    release = {v: source[tuple(v.co)] for v in bm.verts if tuple(v.co) in source}
    free = [v for v in bm.verts if v not in release]
    original = set(list(bm.faces)[: len(xyz) // 3])
    blend = [
        v for v in bm.verts if isinstance(label.get(v), int) and (6 <= label[v] <= 53 or label[v] >= 100)
    ]
    for _ in range(3):
        bmesh.ops.smooth_vert(bm, verts=blend, factor=0.16, use_axis_x=True, use_axis_y=True, use_axis_z=True)
        bmesh.ops.smooth_vert(bm, verts=free, factor=0.23, use_axis_x=True, use_axis_y=True, use_axis_z=True)
    bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))
    bm.normal_update()
    bm.faces.index_update()
    assert all(e.is_contiguous for e in bm.edges)
    assert len(bm.verts) - len(bm.edges) + len(bm.faces) == 2
    tree = BVHTree.FromBMesh(bm)
    fs = list(bm.faces)
    hits = [(i, j) for i, j in tree.overlap(tree) if i < j and not set(fs[i].verts).intersection(fs[j].verts)]
    assert not hits, hits
    patch = [f for f in bm.faces if f not in original]
    vs = list(dict.fromkeys(v for f in patch for v in f.verts))
    ids = {v: i for i, v in enumerate(vs)}
    deformed = {co: v.co[:] for v, co in release.items()}
    # The gun material is unlit. Bake soft contact shadows in the folds
    # and between the curled fingers, sampling a fixed sphere of directions.
    angles = np.arange(64) * np.pi * (3 - np.sqrt(5))
    h = (np.arange(64) + 0.5) / 32 - 1
    r = np.sqrt(1 - h * h)
    rays = [Vector(v) for v in zip(r * np.cos(angles), r * np.sin(angles), h)]

    def shade(v):
        occlusion = 0
        for ray in rays:
            weight = v.normal.dot(ray)
            if weight > 0:
                distance = tree.ray_cast(v.co + v.normal * 0.1, ray, 145)[3]
                if distance is not None:
                    occlusion += weight * (1 - distance / 145)
        return round(255 - 4 * occlusion)

    np.savez(
        out,
        shade=[shade(v) for v in vs],
        moved=[deformed[tuple(p)] for p in xyz],
        points=np.array([v.co[:] for v in vs]),
        refs=[refs.get(label.get(v), -1) for v in vs],
        faces=[[ids[v] for v in f.verts] for f in patch],
    )


if __name__ == "__main__":
    main(*sys.argv[-2:])
