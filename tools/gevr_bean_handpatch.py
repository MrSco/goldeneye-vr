#!/usr/bin/env python3
"""Transfer the N64 gripping hand's sculpted fingers onto the Bean glove, and
close the watch items' pressing hand the way the N64 watch laser's is closed.

Usage: python tools/gevr_bean_handpatch.py ROM.z64 XBLA_FILES
Requires NumPy and a C compiler. Exports only added faces, references to
Bean triangle corners, offsets from those corners, UVs, and fingerprints.
The cartridge and decoded Bean geometry stay local.

The pressing hand (new/gun/trigger, the watch laser's and the detonator's:
gevr_bean.c pressHand(), and Floating arms' pointing hand) is the release's
right hand modelled as a back shell: its palm, the undersides of its thumb and
index finger and its two curled fingers are open. It has no sculpted N64 piece
to carry over (GwatchlaserZ's patch is fills), so the same ops close it, ported
from tools/blender/gevr_hands_patch.py: fill (Liepa), refine, fair and dome,
with GwatchlaserZ.recipe.json's settings where they fit (palm fair 1, dome
0.2; finger openings fair 1), and the glove's cap triangulation for the palm.
"""
import argparse
from collections import defaultdict
import json
import math
import os
from pathlib import Path
import subprocess
import tempfile

import numpy as np

from gevr_model_export import Model, header_counts, probe

ROOT = Path(__file__).resolve().parents[1]
SCALE = 4.7
GUNS = ("ppk", "ppksilenced", "goldppk", "silverppk", "tt33", "ruger",
        "goldengun", "knife", "throwingknife")
# Insets within the existing skin islands, in atlas pixels.
SKIN = {
    "little": (449, 473, 477, 496),
    "ring": (448, 437, 477, 457),
    "middle": (446, 393, 476, 415),
    "index": (331, 56, 376, 101),
    "palm": (34, 427, 128, 468),
    "arm": (353, 416, 414, 455),
}
# The pressing hand's file, and skin insets within its 512x512 picture.
PRESS = "trigger"
PRESS_ATLAS = (512, 512)
PRESS_SKIN = {"palm": (110, 395, 190, 445), "finger": (40, 205, 110, 260)}
# The palm's open rim (the first of boundary_rings()) runs round the thumb, the index finger
# and the curled middle finger as channels: each from one side's base round its tip to the
# other side's, by index round that rim.
PRESS_CHANNELS = ((60, 3), (11, 22), (37, 46))
# What is left of it is cut across from 34 to 60: the palm and the forearm's cut end, flat
# enough to triangulate in its plane, and the folds round the middle finger's root, filled
# as they are (refined and faired they turn no better).
PRESS_CUT = (34, 60)
DUMP = r"""
#include "gevr_bean_int.h"
#include <stdio.h>
#include <string.h>
void videoFreeCachedTexture(const void *p) { (void)p; }
int main(int argc, char **argv)
{
    struct gevrBeanMesh *mesh;
    int want = -2, finger = -1;
    if (argc < 2 || !gevrBeanLoad(argv[1], 1, &mesh)) return 1;
    if (argc > 2) {
        /* the pressing hand: the one picture skinned to SKEL_FINGER (pressHand()) */
        for (int b = 0; b < mesh->nbones && b < 64; b++)
            if (!strcmp(mesh->boneName[b], "SKEL_FINGER")) finger = b;
        want = -1;
        for (int i = 0; i < mesh->ntris && finger >= 0; i++)
            for (int c = 0; c < 12; c++)
                if (mesh->tris[i].bone[c] == finger && mesh->tris[i].weight[c] && mesh->tris[i].tex >= 0) {
                    if (want >= 0 && want != mesh->tris[i].tex) return 2;
                    want = mesh->tris[i].tex;
                }
        if (want < 0) return 3;
    }
    for (int i = 0; i < mesh->ntris; i++) {
        const struct gevrBeanTri *t = &mesh->tris[i];
        if (want == -2 ? t->tex < 0 || mesh->texW[t->tex] != 512 || mesh->texH[t->tex] != 511 : t->tex != want)
            continue;
        for (int j = 0; j < 9; j++) printf("%.9g ", t->p[j]);
        for (int j = 0; j < 6; j++) printf("%.9g ", t->uv[j]);
        if (want >= 0) {
            int on = 0, total = 0;
            for (int c = 0; c < 12; c++) {
                total += t->weight[c];
                on += t->bone[c] == finger ? t->weight[c] : 0;
            }
            printf("%d", on * 2 > total);   /* drawn on GoldenEye's finger */
        }
        puts("");
    }
    gevrBeanMeshFree(mesh);
    return 0;
}
"""


def dump_tool(temp):
    src, exe = Path(temp) / "dump.c", Path(temp) / "dump.exe"
    src.write_text(DUMP, encoding="utf8")
    subprocess.run([os.environ.get("CC", "cc" if os.name != "nt" else "gcc"),
                    "-std=c11", "-O2", "-include", "stdarg.h", "-Iport/include",
                    str(src), "port/src/gevr_bean_load.c", "port/src/gevr_bean_logic.c",
                    "port/src/gevr_bean_tex.c", "port/src/gevr_fsreplace.c", "-lm", "-o", str(exe)],
                   cwd=ROOT, check=True)
    return exe


def read_dump(exe, asset, *mode):
    out = subprocess.check_output([str(exe), asset.as_posix(), *mode], text=True)
    return np.array([list(map(float, line.split())) for line in out.splitlines()], dtype=np.float32)


def read_gloves(files):
    with tempfile.TemporaryDirectory() as temp:
        exe = dump_tool(temp)
        for gun in GUNS:
            data = read_dump(exe, files / "new" / "gun" / gun / "default.bin")
            yield gun, data[:, :9].reshape(-1, 3), data[:, 9:]


def read_press(files):
    """The pressing hand's picture: its corners, UVs and, per triangle, 1 when it is drawn on
    GoldenEye's finger (pressHand())."""
    with tempfile.TemporaryDirectory() as temp:
        data = read_dump(dump_tool(temp), files / "new" / "gun" / PRESS / "default.bin", "press")
    return data[:, :9].reshape(-1, 3), data[:, 9:15], data[:, 15].astype(int)


def edges_of(xyz):
    # Weld only for boundary discovery. The output still references the exact
    # live corners so the patch and original round to the same rendered vertex.
    _, indices, weld = np.unique(np.round(xyz * 1000).astype(int), axis=0,
                                 return_index=True, return_inverse=True)
    edges = defaultdict(list)
    for i, face in enumerate(weld.reshape(-1, 3)):
        if len(set(face)) < 3:
            continue
        for c in range(3):
            a, b = face[c], face[(c + 1) % 3]
            edges[tuple(sorted((a, b)))].append((a, b, i * 3 + c))
    return xyz[indices], edges


def boundary_rings(xyz):
    _, edges = edges_of(xyz)
    link = {a: (b, ref) for edge in edges.values() if len(edge) == 1 for a, b, ref in edge}
    rings = []
    while link:
        start = point = next(iter(link))
        ring = []
        while True:
            point, ref = link.pop(point)
            ring.append((xyz[ref], ref))
            if point == start:
                break
        rings.append(ring)
    return sorted(rings, key=len, reverse=True)


def align_rings(rings, reference):
    assert [len(rim) for rim in rings] == [92, 18, 18, 16]
    translation = np.mean([p for p, _ in rings[1]], axis=0) - np.mean(
        [p for p, _ in reference[1]], axis=0)
    target = reference[0][28][0] + translation
    start = min(range(92), key=lambda i: np.linalg.norm(target - rings[0][i][0]))
    shift = (start - 28) % 92
    return rings[0][shift:] + rings[0][:shift], *rings[1:]


def authored_fingers(rom, name):
    switches, _, textures = header_counts(name)
    offset, size = probe.manifest_lookup(name)
    model = Model(probe.decompress_1172(rom[offset:offset + size]), switches, textures).export(name)
    patch = json.loads((ROOT / "tools/handpatch" / f"{name}.authored.json").read_text())
    blocks = {p["node"]: np.array(p["block_xyz"]) for p in model["parts"]}

    def rest_position(v):
        if "mix" in v:
            p = sum(blocks[int(node, 16)][i] * weight for node, i, weight in v["mix"])
        else:
            p = blocks[int(v["node"], 16)][v["ref"]]
        return (p + model["matrices"][str(v["mtx"])]) * SCALE

    return {g["name"]: (np.array([rest_position(v) for v in g["verts"]]), g["tris"])
            for part in patch["parts"] for g in part["groups"]
            if g["name"] in ("little_finger", "ring_finger")}


def atlas_uv(coords, skin, boxes=SKIN, atlas=(512, 511)):
    bounds = np.array(boxes[skin]).reshape(2, 2)
    span = np.maximum(np.ptp(coords, axis=0), .01)
    pixels = (coords - coords.min(0)) / span * (bounds[1] - bounds[0]) + bounds[0]
    return pixels / atlas


def finger(sculpt, palm, tip, knuckle, skin):
    original, faces = sculpt
    assert len(original) == 43
    # Keep the original sculpted joints and seat them between Bean's knuckle
    # and fingertip. Bean doubled the number of edges around the fingertip.
    start_delta = (palm[knuckle][0] - original[0] + palm[knuckle + 8][0] - original[6]) * .5
    tip_delta = np.mean([p for p, _ in tip], axis=0) - original[34:].mean(0)
    blend = np.clip((original[:, 0] - original[0, 0]) / (original[34, 0] - original[0, 0]), 0, 1)
    points = list(original + (1 - blend[:, None]) * start_delta + blend[:, None] * tip_delta)
    refs = [None] * len(points)
    points[0], refs[0] = palm[knuckle]
    points[6], refs[6] = palm[knuckle + 8]
    old_tip = [34, 35, 42, 41, 40, 39, 38, 37, 36]
    start = min(range(18), key=lambda i: np.linalg.norm(tip[i][0] - points[34]))
    anchors = [(start - i * 2) % 18 for i in range(9)]
    assert max(np.linalg.norm(tip[a][0] - points[b]) for a, b in zip(anchors, old_tip)) < 8
    for a, b in zip(anchors, old_tip):
        points[b], refs[b] = tip[a]
    splits = {(6, 0): list(reversed(palm[knuckle + 1:knuckle + 8]))}
    for i, a in enumerate(old_tip):
        splits[a, old_tip[(i + 1) % 9]] = [tip[(anchors[i] - 1) % 18]]
    refined = []
    for face in faces:
        for i in range(3):
            a, b, c = face[i:] + face[:i]
            if (a, b) not in splits:
                continue
            walk = [a]
            for p, ref in splits.pop((a, b)):
                walk.append(len(points))
                points.append(p)
                refs.append(ref)
            walk.append(b)
            refined.extend((u, v, c) for u, v in zip(walk, walk[1:]))
            break
        else:
            refined.append(face)
    assert not splits
    points = np.array(points)
    return (points, refs, refined, atlas_uv(points[:, :2], skin), [255] * len(points)), [
        (points[1], None), (points[4], None)]


def ears(xy):
    """Triangulate a nonconvex rim in its best-fit plane without skipping seam vertices."""
    def area(a, b, c):
        u, v = xy[b] - xy[a], xy[c] - xy[a]
        return u[0] * v[1] - u[1] * v[0]

    xy = xy.copy()
    xy[:, 0] *= np.sign(sum(area(0, i, i + 1) for i in range(1, len(xy) - 1)))
    rim, faces = list(range(len(xy))), []
    while len(rim) > 3:
        choices = []
        for i, b in enumerate(rim):
            a, c = rim[i - 1], rim[(i + 1) % len(rim)]
            if area(a, b, c) < .001:
                continue
            if any(min(area(a, b, p), area(b, c, p), area(c, a, p)) >= -.001
                   for p in rim if p not in (a, b, c)):
                continue
            choices.append((np.sum((xy[a] - xy[c]) ** 2), i, a, b, c))
        if not choices:
            return None
        _, i, a, b, c = min(choices)
        faces.append((a, b, c))
        del rim[i]
    return faces + [rim]


def cap(rim, skin, recess=None, shade=255):
    points = np.array([p for p, _ in reversed(rim)])
    refs = [ref for _, ref in reversed(rim)]
    _, _, axes = np.linalg.svd(points - points.mean(0))
    faces = ears(points @ axes[:2].T) if recess is None else None
    if faces is None:
        centre = points.mean(0) + (recess if recess is not None else [0, 0, 0])
        points = np.vstack((points, centre))
        faces = [(i, (i + 1) % len(refs), len(refs)) for i in range(len(refs))]
        refs.append(None)
    shades = [255 if ref is not None else shade for ref in refs]
    return points, refs, faces, atlas_uv(points @ axes[:2].T, skin), shades


def patch_groups(rings, sculpt):
    palm, ring, little, cuff = rings
    pinky, pinky_root = finger(sculpt["little_finger"], palm, little, 28, "little")
    ring_finger, ring_root = finger(sculpt["ring_finger"], palm, ring, 38, "ring")
    yield pinky
    yield ring_finger
    yield cap(palm[18:29], "palm", [0, 0, -15])
    yield cap(palm[52:73], "middle")
    yield cap(palm[82:] + palm[:3], "index")
    yield cap(cuff, "arm", [0, 0, 12], 185)

    # Line the inside of the grip, leaving a recess for each weapon's handle.
    rim = (palm[2:19] + [palm[28]] + pinky_root + palm[36:39] + ring_root +
           palm[46:53] + palm[72:83])
    outer = np.array([p for p, _ in rim])
    points = np.concatenate((outer, outer * .82 + outer.mean(0) * .18))
    n = len(rim)
    faces = []
    for i in range(n):
        j = (i + 1) % n
        faces.extend(((j, i, i + n), (j, i + n, j + n)))
    yield (points, [ref for _, ref in rim] + [None] * n, faces,
           atlas_uv(points[:, 1:], "palm"), [255] * n + [208] * n)


def nearest_int(x):
    return math.floor(x + .5) if x >= 0 else -math.floor(-x + .5)


def fingerprint(xyz, uv):
    # Match gevr_bean_handpatch.inc.h. CAFF UVs are stored as fixed point.
    value = 2166136261
    for p, st in zip(xyz.reshape(-1, 9), uv):
        for q in [nearest_int(float(v) * 16) for v in p] + [
                nearest_int(float(v) * 32768) for v in st]:
            value = ((value ^ (q & 0xffffffff)) * 16777619) & 0xffffffff
    return value


def encode(xyz, groups):
    # Share identical positions even when two groups use different UV islands.
    known = {tuple(p): ref for points, refs, *_ in groups for p, ref in zip(points, refs)
             if ref is not None}
    refs = list(known.values())
    anchors = xyz[refs]
    point_ids, points, vertices, faces = {}, [], [], []
    for group, rim_refs, indices, uv, shades in groups:
        start = len(vertices)
        for p, ref, st, shade in zip(group, rim_refs, uv, shades):
            key = tuple(p)
            if key not in point_ids:
                anchor = known.get(key, ref)
                if anchor is None:
                    anchor = refs[np.argmin(np.linalg.norm(anchors - p, axis=1))]
                offset = tuple(nearest_int(v * 16) for v in (p - xyz[anchor]))
                assert all(-32768 <= v <= 32767 for v in offset)
                point_ids[key] = len(points)
                points.append((anchor, offset))
            vertices.append((point_ids[key], *(nearest_int(v * 32768) for v in st), shade))
        faces.extend(tuple(start + i for i in face) for face in indices)
    return tuple(points), tuple(vertices), tuple(faces)


def verify(xyz, patch):
    points, vertices, faces = patch
    new = np.array([xyz[ref] + np.array(offset) / 16 for ref, offset in points])
    tris = new[np.array(vertices)[np.array(faces), 0]]
    areas = np.linalg.norm(np.cross(tris[:, 1] - tris[:, 0], tris[:, 2] - tris[:, 0]), axis=1)
    assert np.min(areas) > .01
    combined = np.vstack((xyz, tris.reshape(-1, 3)))
    assert [len(ring) for ring in boundary_rings(combined)] == [43]
    _, edges = edges_of(combined)
    for edge in edges.values():
        if any(ref >= len(xyz) for _, _, ref in edge):
            assert len(edge) <= 2
            if len(edge) == 2:
                assert edge[0][:2] == edge[1][:2][::-1]


# ---- the pressing hand: tools/blender/gevr_hands_patch.py's ops on a welded shell ----

class Shell:
    """The picture's triangles welded by position (as edges_of welds them), and the faces
    each op adds. A point keeps a live corner (ref) when it is one of the release's."""

    def __init__(self, xyz):
        _, first, weld = np.unique(np.round(xyz * 1000).astype(int), axis=0,
                                   return_index=True, return_inverse=True)
        self.weld = weld.reshape(-1)
        self.points = [np.array(xyz[i], dtype=float) for i in first]
        self.refs = [int(i) for i in first]
        self.faces, self.op, self.edges = [], [], defaultdict(list)
        for face in self.weld.reshape(-1, 3):
            if len(set(face)) == 3:
                self.add(tuple(int(v) for v in face), 0)

    def add(self, face, op):
        a, b, c = face
        if any(set(face) == set(self.faces[f]) for f in self.edges[tuple(sorted((a, b)))]):
            return None
        index = len(self.faces)
        self.faces.append(face)
        self.op.append(op)
        for i in range(3):
            self.edges[tuple(sorted((face[i], face[(i + 1) % 3])))].append(index)
        return index

    def remove(self, index):
        face = self.faces[index]
        for i in range(3):
            self.edges[tuple(sorted((face[i], face[(i + 1) % 3])))].remove(index)
        self.faces[index] = None

    def point(self, p):
        self.points.append(np.array(p, dtype=float))
        self.refs.append(None)
        return len(self.points) - 1

    def normal(self, face):
        a, b, c = (self.points[v] for v in face)
        return np.cross(b - a, c - a)

    def unit(self, face):
        n = self.normal(face)
        length = np.linalg.norm(n)
        return n / length if length > 1e-9 else None

    def outside(self, a, b):
        """The normal of the face across edge a-b, turned for a fill walking a -> b."""
        for f in self.edges[tuple(sorted((a, b)))]:
            face = self.faces[f]
            n = self.unit(face)
            walks = any(face[i] == a and face[(i + 1) % 3] == b for i in range(3))
            return -n if walks else n
        return None


def fill(shell, ring, op):
    """fill_loop: Liepa's triangulation, the one whose worst fold (to the faces round the loop
    and between its own triangles) is least, then the least area."""
    n = len(ring)
    P = [shell.points[v] for v in ring]
    edge_normal = [shell.outside(ring[i], ring[(i + 1) % n]) for i in range(n)]
    W, O = {(i, i + 1): (0.0, 0.0) for i in range(n - 1)}, {}

    def tri(i, m, j):
        t = np.cross(P[m] - P[i], P[j] - P[i])
        length = np.linalg.norm(t)
        return t / length if length > 1e-9 else None

    def angle(a, b):
        return math.pi if a is None or b is None else math.acos(max(-1.0, min(1.0, float(a @ b))))

    def beyond(i, j):
        return edge_normal[i] if j == i + 1 else (tri(i, O[i, j], j) if (i, j) in O else None)

    for span in range(2, n):
        for i in range(n - span):
            j = i + span
            best = None
            for m in range(i + 1, j):
                if (i, m) not in W or (m, j) not in W or len({ring[i], ring[m], ring[j]}) < 3:
                    continue
                t = tri(i, m, j)
                if t is None:
                    continue
                d = max(W[i, m][0], W[m, j][0], angle(t, beyond(i, m)), angle(t, beyond(m, j)))
                if span == n - 1:
                    d = max(d, angle(t, edge_normal[n - 1]))
                area = W[i, m][1] + W[m, j][1] + .5 * np.linalg.norm(np.cross(P[m] - P[i], P[j] - P[i]))
                if best is None or d < best[0][0] - 1e-3 or (abs(d - best[0][0]) <= 1e-3 and area < best[0][1]):
                    best = ((d, area), m)
            if best is not None:
                W[i, j], O[i, j] = best
    stack = [(0, n - 1)]
    while stack:
        i, j = stack.pop()
        if j - i < 2:
            continue
        m = O[i, j]
        shell.add((ring[i], ring[m], ring[j]), op)
        stack += [(i, m), (m, j)]


def refine(shell, op):
    """Split every edge inside op's faces once (edges on its rim stay whole), then triangulate."""
    mid = {}
    for e, fs in list(shell.edges.items()):
        if len(fs) == 2 and all(shell.op[f] == op for f in fs):
            mid[e] = shell.point((shell.points[e[0]] + shell.points[e[1]]) / 2)
    for f in [f for f, face in enumerate(shell.faces) if face is not None and shell.op[f] == op]:
        face = shell.faces[f]
        cut = [mid.get(tuple(sorted((face[i], face[(i + 1) % 3])))) for i in range(3)]
        if not any(c is not None for c in cut):
            continue
        shell.remove(f)
        # walk the corners and the cuts round the face, then fan from corner to cut
        a, b, c = face
        ab, bc, ca = cut
        if ab is not None and bc is not None and ca is not None:
            new = [(a, ab, ca), (ab, b, bc), (ca, bc, c), (ab, bc, ca)]
        else:
            # one cut: turned to edge a-b; two: turned so c-a is the whole edge
            whole = [i for i in range(3) if cut[i] is None]
            r = [i for i in range(3) if cut[i] is not None][0] if len(whole) == 2 else (whole[0] + 1) % 3
            a, b, c = face[r:] + face[:r]
            ab, bc, ca = cut[r:] + cut[:r]
            if bc is None and ca is None:
                new = [(a, ab, c), (ab, b, c)]
            else:  # ab and bc cut, ca whole
                new = [(ab, b, bc), (a, ab, bc), (a, bc, c)]
        for t in new:
            shell.add(t, op)


def fair(shell, free):
    """fair_positions: the bi-Laplacian (uniform weights) zero at each free point."""
    if not free:
        return
    n = len(shell.points)
    L = np.eye(n)
    neighbours = defaultdict(set)
    for (a, b), fs in shell.edges.items():
        if fs:
            neighbours[a].add(b)
            neighbours[b].add(a)
    for v, nb in neighbours.items():
        for w in nb:
            L[v, w] -= 1.0 / len(nb)
    M = L @ L
    U = np.array(sorted(free))
    F = np.array([i for i in range(n) if i not in set(free)])
    X = np.array([shell.points[i] for i in F])
    XU = -np.linalg.solve(M[np.ix_(U, U)], M[np.ix_(U, F)] @ X)
    for r, u in enumerate(U):
        shell.points[u] = XU[r]


def dome(shell, free, loop, op, amount):
    """Raise the new points by amount x the loop's radius in the middle, nothing at the rim."""
    c = np.mean([shell.points[v] for v in loop], axis=0)
    n = sum((shell.unit(face) for f, face in enumerate(shell.faces)
             if face is not None and shell.op[f] == op and shell.unit(face) is not None), np.zeros(3))
    if np.linalg.norm(n) < 1e-9:
        return
    n /= np.linalg.norm(n)
    flat = lambda p: (p - c) - n * float((p - c) @ n)
    radius = np.mean([np.linalg.norm(flat(shell.points[v])) for v in loop])
    for v in free:
        rho = np.linalg.norm(flat(shell.points[v]))
        shell.points[v] = shell.points[v] + n * amount * radius * max(0.0, 1 - (rho / max(radius, 1e-6)) ** 2)


def press_groups(shell, skins):
    """One group per op: its faces' points (each with its live corner, if any), the faces,
    a planar projection into the op's skin inset, full shade."""
    for op, skin in skins.items():
        faces = [face for f, face in enumerate(shell.faces) if face is not None and shell.op[f] == op]
        if not faces:
            continue
        used = sorted({v for face in faces for v in face})
        local = {v: i for i, v in enumerate(used)}
        points = np.array([shell.points[v] for v in used])
        _, _, axes = np.linalg.svd(points - points.mean(0))
        yield (points, [shell.refs[v] for v in used], [tuple(local[v] for v in face) for face in faces],
               atlas_uv(points @ axes[:2].T, skin, PRESS_SKIN, PRESS_ATLAS), [255] * len(used))


def press_patch(xyz, finger):
    """Close the pressing hand: GwatchlaserZ.recipe.json's ops for the right hand and its
    pressing finger, on the release's three openings."""
    shell = Shell(xyz)
    rings = boundary_rings(xyz)
    assert [len(r) for r in rings] == [75, 22, 19], [len(r) for r in rings]
    rims = [[int(shell.weld[ref]) for _, ref in r] for r in rings]
    # The palm: its finger channels closed (fill, no fair: Liepa's least fold zips a channel
    # from its tip without turning any face over, as earclip's reflex test cannot promise on a
    # channel that opens sideways), each ending on the edge across its base; then what is left, a palm and the forearm's cut end, triangulated in
    # its best-fit plane as the glove's caps are (ears(): the notch between the thumb and
    # the index finger stays open), refined, faired and domed.
    inside = set()
    for a, b in PRESS_CHANNELS:
        span = list(range(a, b + 1)) if a <= b else list(range(a, 75)) + list(range(b + 1))
        fill(shell, [rims[0][i] for i in reversed(span)], 1)   # a fill walks a rim backwards
        inside.update(span[1:-1])
    left = [i for i in range(75) if i not in inside]
    cut = left.index(PRESS_CUT[0]), left.index(PRESS_CUT[1])
    folds = [rims[0][i] for i in reversed(left[cut[0]:cut[1] + 1])]
    palm = [rims[0][i] for i in reversed(left[cut[1]:] + left[:cut[0] + 1])]
    xy = np.array([shell.points[v] for v in palm])
    _, _, axes = np.linalg.svd(xy - xy.mean(0))
    faces = ears(xy @ axes[:2].T)
    assert faces is not None
    before = len(shell.points)
    for face in faces:
        shell.add(tuple(palm[i] for i in face), 2)
    refine(shell, 2)
    free = list(range(before, len(shell.points)))
    fair(shell, free)
    dome(shell, free, palm, 2, .2)
    fill(shell, folds, 5)
    # The curled fingers' undersides: fill, fair 1 (the N64 finger holes'). Not their dome
    # 0.3: on a rim as long as a finger it raises the middle through the finger's sides.
    for k, rim in enumerate(rims[1:]):
        before = len(shell.points)
        fill(shell, rim[::-1], 3 + k)
        refine(shell, 3 + k)
        fair(shell, list(range(before, len(shell.points))))
    skins = {1: "finger", 2: "palm", 3: "finger", 4: "finger", 5: "palm"}
    patch = encode(xyz, list(press_groups(shell, skins)))
    return seat_materials(patch, finger)


def seat_materials(patch, finger):
    """Each face's first corner names the release triangle whose bones it takes
    (gevr_bean_handpatch.inc.h, material 1): the class most of its corners' anchors have,
    so the faces under the index finger press with it and the palm's stay."""
    points, vertices, faces = patch
    seated = []
    for face in faces:
        cls = [finger[points[vertices[v][0]][0] // 3] for v in face]
        want = int(sum(cls) * 2 > len(cls))
        r = cls.index(want)
        seated.append(face[r:] + face[:r])
    return points, vertices, tuple(seated)


def verify_closed(xyz, patch):
    """The picture with the patch is closed: every edge two triangles', wound both ways."""
    points, vertices, faces = patch
    new = np.array([xyz[ref] + np.array(offset) / 16 for ref, offset in points])
    tris = new[np.array(vertices)[np.array(faces), 0]]
    areas = np.linalg.norm(np.cross(tris[:, 1] - tris[:, 0], tris[:, 2] - tris[:, 0]), axis=1)
    assert np.min(areas) > .01
    combined = np.vstack((xyz, tris.reshape(-1, 3)))
    assert boundary_rings(combined) == []
    _, edges = edges_of(combined)
    for edge in edges.values():
        assert len(edge) == 2 and edge[0][:2] == edge[1][:2][::-1], edge


def write_data(models, templates):
    out = ["/* Generated by tools/gevr_bean_handpatch.py. Contains added faces only. */",
           f"#define BEAN_HAND_MAX_TRIS {max(count for _, count, _, _, _ in models)}", ""]
    point_sets, vertex_sets, face_sets = [list(dict.fromkeys(items)) for items in zip(*templates)]
    for i, points in enumerate(point_sets):
        out.append(f"static const struct beanHandPoint s_beanHandPoints{i}[] = {{")
        out.extend("    { %d, { %d, %d, %d } }," % (ref, *delta) for ref, delta in points)
        out.extend(("};", ""))
    for i, vertices in enumerate(vertex_sets):
        out.append(f"static const struct beanHandVertex s_beanHandVertices{i}[] = {{")
        out.extend("    { %d, %d, %d, %d }," % v for v in vertices)
        out.extend(("};", ""))
    for i, faces in enumerate(face_sets):
        out.append(f"static const uint16_t s_beanHandFaces{i}[][3] = {{")
        for start in range(0, len(faces), 4):
            out.append("    " + " ".join("{ %d, %d, %d }," % f for f in faces[start:start + 4]))
        out.extend(("};", ""))
    out.append("static const struct beanHandPatch s_beanHandPatches[] = {")
    by_mesh = defaultdict(list)
    for name, count, sig, i, material in models:
        by_mesh[count, sig, i, material].append(name)
    for (count, sig, i, material), names in by_mesh.items():
        points, vertices, faces = templates[i]
        out.append(f"    {{ {count}, 0x{sig:08x}u, s_beanHandPoints{point_sets.index(points)}, "
                   f"s_beanHandVertices{vertex_sets.index(vertices)}, s_beanHandFaces{face_sets.index(faces)}, "
                   f"{len(faces)}, {material} }}, /* {', '.join(names)} */")
    out.extend(("};", ""))
    (ROOT / "port/src/gevr_bean_handpatch_data.inc.h").write_text("\n".join(out), encoding="utf8", newline="\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("rom", type=Path)
    parser.add_argument("files", type=Path)
    args = parser.parse_args()
    rom = probe.load_rom(args.rom)
    pistol = authored_fingers(rom, "GwppkZ")
    knife = authored_fingers(rom, "GknifeZ")
    templates, models = [], []
    ref = None
    for name, xyz, uv in read_gloves(args.files.resolve()):
        rings = boundary_rings(xyz)
        if ref is None:
            ref = rings
        rings = align_rings(rings, ref)
        groups = list(patch_groups(rings, knife if "knife" in name else pistol))
        patch = encode(xyz, groups)
        verify(xyz, patch)
        if patch not in templates:
            templates.append(patch)
        sig = fingerprint(xyz, uv)
        models.append((name, len(uv), sig, templates.index(patch), 0))
        print(f"{name}: {len(patch[2])} triangles, {sig:08x}")
    xyz, uv, finger = read_press(args.files.resolve())
    patch = press_patch(xyz, finger)
    verify_closed(xyz, patch)
    templates.append(patch)
    sig = fingerprint(xyz, uv)
    models.append((f"{PRESS} (the watch laser's and detonator's pressing hand)", len(uv), sig,
                   len(templates) - 1, 1))
    print(f"{PRESS}: {len(patch[2])} triangles, {sig:08x}")
    write_data(models, templates)


if __name__ == "__main__":
    main()
