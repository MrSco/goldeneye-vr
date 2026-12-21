#!/usr/bin/env python3
"""
The Xbox 360 gamepad for the watch's Controls page (shown when a pad is
connected): the C data in port/src/gevr_pad360_model_data.c, from the STL the
owner supplied (xbox-360-controller.zip, "xbox wired controller mm.stl").

  1. blender -b --factory-startup -P tools/blender/gevr_pad360_export.py -- <stl> build/pad360/pad.json
  2. python tools/gevr_pad360_model_gen.py --json build/pad360/pad.json [--preview build/pad360/preview]

Each moulded piece becomes a part (its own colour and pivot): the body (with
the back shell and the headset port), the triggers, the bumper bar cut in two
at the middle, the sticks, the d-pad, A B X Y, Back, Start and the Guide
button. Pieces are told apart by where they sit (PIECES), so a re-export
with another budget lands the same. Vertex normals are smoothed within
CREASE degrees, so a button's edge stays sharp and the body stays round.
The runtime (src/game/gevr_touch.c gevrPadRender) lights and moves the parts
as gevr_touch_model_gen.py's Touch controllers; the batching (GoldenEye's
16-vertex loads and G_TRI4) and the vertex format are theirs.

Data stays one item per line, as the Touch controllers' file.
"""

import argparse
import json
import math
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gevr_touch_model_gen as tg   # noqa: E402  quantize, make_batches, the watch's maths

PARTS = ["body", "lt", "rt", "lb", "rb", "lstick", "rstick", "dpad",
         "a", "b", "x", "y", "back", "start", "guide"]

# Where each piece's centroid sits in the STL (cm: x right, y out of the face,
# z toward the player), nearest within 1 cm wins. The biggest piece is the
# body; a piece over 9 cm wide in front of the sticks is the bumper bar.
PIECES = {
    "lt": (-4.13, -2.31, -1.56), "rt": (4.13, -2.31, -1.56),
    "lstick": (-4.23, 1.16, -0.13), "rstick": (2.09, 1.39, 2.39),
    "dpad": (-2.18, 1.60, 2.36),
    "a": (4.32, 0.76, 1.11), "b": (5.45, 0.68, -0.06), "x": (3.17, 0.68, -0.06), "y": (4.32, 0.53, -1.24),
    "back": (-1.58, 0.66, -0.06), "start": (1.59, 0.66, -0.07), "guide": (0.0, 0.72, 0.02),
    "port": (0.0, -0.40, 5.10), "shell": (-0.12, -1.00, 6.11),
}

# Albedo, 0..1 (lit by the runtime; LIFT keeps the dark plastic readable on
# the watch's dark screen, as the Touch controllers').
WHITE = (0.90, 0.91, 0.89)
COLOURS = {
    "body": WHITE, "shell": (0.80, 0.81, 0.80), "port": (0.16, 0.16, 0.17),
    "lb": (0.84, 0.85, 0.84), "rb": (0.84, 0.85, 0.84),
    "lt": (0.66, 0.67, 0.67), "rt": (0.66, 0.67, 0.67),
    "lstick": (0.20, 0.20, 0.21), "rstick": (0.20, 0.20, 0.21),
    "dpad": (0.52, 0.53, 0.54),
    "a": (0.30, 0.72, 0.22), "b": (0.86, 0.18, 0.12), "x": (0.16, 0.40, 0.86), "y": (0.96, 0.78, 0.12),
    "back": (0.62, 0.63, 0.64), "start": (0.62, 0.63, 0.64),
    "guide": (0.78, 0.80, 0.80),
}
# The Guide button's Xbox logo is relief in the STL: its strokes sit LOGO_DEPTH
# cm or more below the dome (a quadratic fitted to the rest of its top).
LOGO = (0.30, 0.74, 0.14)
LOGO_DEPTH = 0.01
LIFT = 0.12
CREASE = 40.0

# Layout in the watch controller's model space (gevr_touch_model_gen.py has
# the frame): UNITS model units a centimetre, the pad's centre at OFFSET,
# tilted TILT toward the viewer before the page's own 45 degrees.
UNITS = 47.0
OFFSET = (0.0, 185.0 * math.sqrt(0.5), -185.0 * math.sqrt(0.5))
TILT_DEG = 40.0

# Part animation, read by the runtime: angles in radians, travel in model units.
TRIGGER_ANGLE = math.radians(22.0)
STICK_ANGLE = math.radians(16.0)
DPAD_ANGLE = math.radians(7.0)
BUTTON_TRAVEL = 0.12 * UNITS
BUMPER_TRAVEL = 0.15 * UNITS
STICK_TRAVEL = 0.15 * UNITS


def classify(pieces):
    """[(part name, verts, tris)], the bumper bar cut at x = 0."""
    out = []
    big = max(range(len(pieces)), key=lambda i: len(pieces[i]["tris"]))
    for i, p in enumerate(pieces):
        v = np.asarray(p["verts"], dtype=np.float64)
        t = np.asarray(p["tris"], dtype=np.int64)
        if len(t) <= 12 and np.allclose(np.abs(v).max(axis=0), 1.0, atol=0.01):
            continue   # the export's unit cube at the origin
        if i == big:
            out.append(("body", v, t))
            continue
        lo, hi = v.min(axis=0), v.max(axis=0)
        c = v.mean(axis=0)
        if hi[0] - lo[0] > 9.0 and c[2] < 0.0:
            cx = v[t].mean(axis=1)[:, 0]
            out.append(("lb", v, t[cx < 0.0]))
            out.append(("rb", v, t[cx >= 0.0]))
            continue
        name, best = None, 1.0
        for k, ref in PIECES.items():
            d = float(np.linalg.norm(c - np.asarray(ref)))
            if d < best:
                name, best = k, d
        if name is None:
            raise SystemExit("a piece at %s (%d triangles) is no part I know" % (np.round(c, 2), len(t)))
        out.append((name, v, t))
    names = [n for n, _, _ in out]
    for want in PARTS[1:]:
        if names.count(want) != 1:
            raise SystemExit("part %s: %d pieces" % (want, names.count(want)))
    return out


def logo_faces(p):
    """The Guide button's triangles (n, 3, 3) that are its logo's strokes: up-facing,
    inside the dome, sunk below the dome's fitted surface (refitted without them)."""
    c = p.mean(axis=1)
    top = c[:, 1] > np.percentile(c[:, 1], 50)
    cz = c[top, 2].mean()
    x, z = c[:, 0] - c[top, 0].mean(), c[:, 2] - cz
    fn = np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0])
    fn /= np.maximum(np.linalg.norm(fn, axis=1, keepdims=True), 1e-12)
    up = (fn[:, 1] > 0.3) & (np.hypot(x, z) < 0.7)
    A = np.stack([np.ones_like(x), x, z, x * x, z * z, x * z], axis=1)
    fit = up.copy()
    for _ in range(4):
        res = c[:, 1] - A @ np.linalg.lstsq(A[fit], c[fit, 1], rcond=None)[0]
        fit = up & (res > -LOGO_DEPTH)
    return up & (res < -LOGO_DEPTH)


def corner_normals(v, t):
    """Per corner: the area-weighted mean of the normals of the faces round
    its vertex that lie within CREASE degrees of its own face."""
    fn = np.cross(v[t[:, 1]] - v[t[:, 0]], v[t[:, 2]] - v[t[:, 0]])
    area = np.linalg.norm(fn, axis=1, keepdims=True)
    unit = fn / np.maximum(area, 1e-12)
    faces_of = {}
    for fi, tri in enumerate(t):
        for vi in tri:
            faces_of.setdefault(int(vi), []).append(fi)
    cos_lim = math.cos(math.radians(CREASE))
    out = np.zeros((len(t), 3, 3))
    for fi, tri in enumerate(t):
        for k, vi in enumerate(tri):
            fs = faces_of[int(vi)]
            sel = [f for f in fs if unit[f] @ unit[fi] >= cos_lim]
            n = fn[sel].sum(axis=0)
            ln = np.linalg.norm(n)
            out[fi, k] = n / ln if ln > 0 else unit[fi]
    return out


def build(pieces):
    pos, nrm, col, part = [], [], [], []
    for name, v, t in classify(pieces):
        pi = PARTS.index(name) if name in PARTS else 0
        n = corner_normals(v, t)
        p = v[t]                                    # (n, 3, 3)
        c = np.tile(np.asarray(COLOURS[name]), (len(t), 3, 1))
        if name == "guide":
            c[logo_faces(p)] = LOGO
        pos.append(p.reshape(-1, 3))
        nrm.append(n.reshape(-1, 3))
        col.append(c.reshape(-1, 3))
        part.append(np.full(len(t) * 3, pi))
    pos = np.concatenate(pos)
    nrm = np.concatenate(nrm)
    col = LIFT + (1.0 - LIFT) * np.concatenate(col)
    part = np.concatenate(part)

    lo, hi = pos.min(axis=0), pos.max(axis=0)
    centre = (lo + hi) / 2
    R = tg.rot_x(math.radians(TILT_DEG))
    off = np.asarray(OFFSET)

    def place(q):
        return ((np.asarray(q) - centre) * UNITS) @ R.T + off

    s = tg.Side()
    s.pos = place(pos)
    s.nrm = nrm @ R.T
    s.col = np.clip(col, 0, 1)
    s.part = part
    s.tris = np.arange(len(pos)).reshape(-1, 3)

    right = R @ np.array([1.0, 0.0, 0.0])
    up = R @ np.array([0.0, 1.0, 0.0])
    fwd = R @ np.array([0.0, 0.0, -1.0])
    s.anim = {}
    for pi, pname in enumerate(PARTS):
        sel = part == pi
        if pname == "body":
            s.anim[pname] = None
            continue
        q = s.pos[sel]
        plo, phi = q.min(axis=0), q.max(axis=0)
        mid = (plo + phi) / 2
        if pname in ("lt", "rt"):
            # it swings about the pad's width at its top front edge
            s.anim[pname] = (np.array([mid[0], phi[1], plo[2]]), right, np.zeros(3))
        elif pname in ("lstick", "rstick", "dpad"):
            # it tilts about its foot
            s.anim[pname] = (np.array([mid[0], plo[1], mid[2]]), right, fwd)
        elif pname in ("lb", "rb"):
            s.anim[pname] = (mid, -fwd, np.zeros(3))   # pressed toward the player
        else:
            s.anim[pname] = (mid, -up, np.zeros(3))    # buttons go in
    return s


def emit(verts, batches, s, path):
    lines = []
    w = lines.append
    w("/*")
    w(" * GENERATED by tools/gevr_pad360_model_gen.py - do not edit by hand.")
    w(" *")
    w(" * The Xbox 360 gamepad for the watch's Controls page, from the STL the")
    w(" * owner supplied (xbox-360-controller.zip). Vertices: x, y, z, normal x,")
    w(" * y, z, part, red, green, blue. Batches: the vertex count, the triangle")
    w(" * count, the vertex indices, then each triangle's three batch-local")
    w(" * indices packed a | b << 4 | c << 8.")
    w(" */")
    w("")
    w('#include "gevr_pad360_model.h"')
    w("")
    w("static const GevrTouchVert s_padVerts[%d] = {" % len(verts))
    for (p, n, c, part) in verts:
        w("    { %d, %d, %d, %d, %d, %d, %d, %d, %d, %d }," % (p[0], p[1], p[2], n[0], n[1], n[2], part, c[0], c[1], c[2]))
    w("};")
    w("")
    words = sum(2 + len(bv) + len(bt) for bv, bt in batches)
    w("static const u16 s_padBatches[%d] = {" % words)
    for bv, bt in batches:
        tri = ["0x%03x" % (a | b << 4 | c << 8) for a, b, c in bt]
        w("    %d, %d, %s, %s," % (len(bv), len(bt), ", ".join(str(v) for v in bv), ", ".join(tri)))
    w("};")
    w("")
    nstream = sum(len(bv) for bv, bt in batches)
    ntris = sum(len(bt) for bv, bt in batches)
    w("const GevrPadMesh gevrPad360Mesh = {")
    w("    s_padVerts, s_padBatches, %d, %d, %d, %d, {" % (len(verts), len(batches), nstream, ntris))
    for pname in PARTS:
        a = s.anim.get(pname)
        if a is None:
            w("        { { 0, 0, 0 }, { 0, 0, 0 }, { 0, 0, 0 } },   /* %s */" % pname)
        else:
            f = lambda v: "{ %s }" % ", ".join("%.4ff" % x for x in v)
            w("        { %s, %s, %s },   /* %s */" % (f(a[0]), f(a[1]), f(a[2]), pname))
    w("    }")
    w("};")
    w("")
    w("const f32 gevrPadTriggerAngle = %.5ff;" % TRIGGER_ANGLE)
    w("const f32 gevrPadStickAngle = %.5ff;" % STICK_ANGLE)
    w("const f32 gevrPadDpadAngle = %.5ff;" % DPAD_ANGLE)
    w("const f32 gevrPadButtonTravel = %.3ff;" % BUTTON_TRAVEL)
    w("const f32 gevrPadBumperTravel = %.3ff;" % BUMPER_TRAVEL)
    w("const f32 gevrPadStickTravel = %.3ff;" % STICK_TRAVEL)
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")


PREVIEW_LABELS = [
    (64, 26, "CONTROL STYLE", (0xFF, 0x00, 0xB0)), (170, 26, "1.2 SOLITAIRE", (0xA0, 0xFF, 0xA0)),
    (64, 43, "CONTROLLER", (0xFF, 0x00, 0xB0)),
]
for _i, (_n, _a) in enumerate([("LT", "Aim"), ("LB", "Aim"), ("L stick", "Move"), ("L click", "Talk"), ("D-pad", "Move"), ("Start", "Pause")]):
    PREVIEW_LABELS += [(36, 133 + 13 * _i, _n, (0x00, 0xAA, 0x00)), (86, 133 + 13 * _i, _a, (0x00, 0xFF, 0x00))]
for _i, (_n, _a) in enumerate([("RT", "Fire"), ("RB", "Aim"), ("R stick", "Look"), ("R click", "Drop"), ("A / X", "Weapon"), ("B / Y", "Action")]):
    PREVIEW_LABELS += [(164, 133 + 13 * _i, _n, (0x00, 0xAA, 0x00)), (214, 133 + 13 * _i, _a, (0x00, 0xFF, 0x00))]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--json", required=True, help="gevr_pad360_export.py's output")
    ap.add_argument("--out", default=os.path.join(os.path.dirname(__file__), "..", "port", "src", "gevr_pad360_model_data.c"))
    ap.add_argument("--preview", help="write preview renders of the page here")
    args = ap.parse_args()
    with open(args.json) as f:
        pieces = json.load(f)
    s = build(pieces)
    verts, tris = tg.quantize(s)
    batches = tg.make_batches(tris)
    nstream = sum(len(bv) for bv, bt in batches)
    print("pad: %d triangles, %d vertices, %d batches, %d loaded" % (len(tris), len(verts), len(batches), nstream))
    if args.preview:
        os.makedirs(args.preview, exist_ok=True)
        tg.render([s], os.path.join(args.preview, "pad_rest.png"), labels=PREVIEW_LABELS)
        tg.render([s], os.path.join(args.preview, "pad_spin.png"), spin=2.2)
        tg.render([s], os.path.join(args.preview, "pad_pitch.png"), pitch=0.6)
    emit(verts, batches, s, args.out)
    print("wrote", args.out)


if __name__ == "__main__":
    main()
