#!/usr/bin/env python3
"""
The keyboard and mouse for the watch's Controls page (shown to a player on
them): the C data in port/src/gevr_kbm_model_data.c, from "Keyboard and Mouse"
by Helindu (sketchfab.com, CC BY 4.0; port/licenses/keyboard-and-mouse.txt).

  python tools/gevr_kbm_model_gen.py keyboard_and_mouse.glb [--preview build/kbm/preview]

Needs numpy, Pillow and matplotlib (its contourpy). The model is black with
lit legends; the owner asked for "white with black text" (2026-12-21), so the
colours here are ours. The frame, the mouse and its wheel are the model's own
triangles, less what faces the desk; the cables stay out. The keys are made
again from the model's: each cap a bevelled box with cut corners at its key's
size (22 triangles for some hundred), its legend traced from the key texture
(transparent there) and filled with trapezoids just over the cap, so the
letters are geometry, sharp at any size, and need no texture. Each key is a
part of its own that goes down and lights as it is held, by its place on the
board (KEYS, SDL scancodes); so do the mouse's two buttons and its wheel.

The model units are FINE times the page's (the runtime scales them back,
gevr_touch.c gevrKbmRender): a letter is under ten of the page's units tall.
"""

import argparse
import io
import json
import math
import os
import struct
import sys

import numpy as np
from PIL import Image, ImageFilter
from contourpy import contour_generator

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gevr_touch_model_gen as tg   # noqa: E402  quantize, make_batches, the watch's maths

PARTS = ["body", "lmb", "rmb", "wheel"]   # then a part a key, in KEYS' order

# The keys as the board has them, row by row from the left (SDL_Scancode names); a row's
# keys are told apart by where they sit. Two scancodes: the key past L's row's end is
# another number on a US board. None: Fn, which the PC never sees.
KEYS = [
    ["ESCAPE", "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "F11", "F12",
     "PRINTSCREEN", "DELETE", "INSERT", "PAUSE"],
    ["GRAVE", "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "MINUS", "EQUALS", "BACKSPACE", "HOME"],
    ["TAB", "Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P", "LEFTBRACKET", "RIGHTBRACKET", "RETURN", "PAGEUP"],
    ["CAPSLOCK", "A", "S", "D", "F", "G", "H", "J", "K", "L", "SEMICOLON", "APOSTROPHE",
     ("BACKSLASH", "NONUSHASH"), "PAGEDOWN"],
    ["LSHIFT", "NONUSBACKSLASH", "Z", "X", "C", "V", "B", "N", "M", "COMMA", "PERIOD", "SLASH", "RSHIFT", "UP", "END"],
    ["LCTRL", None, "LGUI", "LALT", "SPACE", "RALT", "APPLICATION", "RCTRL", "LEFT", "DOWN", "RIGHT"],
]

WHITE = (0.84, 0.85, 0.83)
FRAME = (0.62, 0.64, 0.63)
MOUSE = (0.80, 0.81, 0.79)
INK = (0.0, 0.0, 0.0)
SEAM = (0.10, 0.10, 0.11)
WHEEL = (0.22, 0.22, 0.23)
LIFT = 0.04

# Layout in the watch controller's model space (gevr_touch_model_gen.py has the frame)
FINE = 8.0
UNITS = 3650.0                 # a metre, in the page's units
OFFSET = (0.0, 195.0 * math.sqrt(0.5), -195.0 * math.sqrt(0.5))
TILT_DEG = 34.0

BEVEL = 0.0011                 # m: a cap's top inside its foot
CORNER = 0.0016                # m: its corners cut
RAISE = 0.00025                # m: a legend over its cap
KEY_TRAVEL = 0.0024            # m
MOUSE_TRAVEL = 0.0012
TRACE = 11000                  # pixels a metre, the legends' raster
SIMPLE = 0.00016               # m: a legend's outline may stray this far
BOLD = 0.00014                 # m: a legend's strokes grown, to read at the page's size
BAND = 0.00020                 # m: its corners' heights are multiples of this
LARGE = 1.3                    # a legend's own size, where its cap has the room


def load(path):
    b = open(path, "rb").read()
    n = struct.unpack("<I", b[12:16])[0]
    j, base = json.loads(b[20:20 + n]), 20 + n + 8

    def view(i):
        v = j["bufferViews"][i]
        return base + v.get("byteOffset", 0), v

    def acc(i):
        a = j["accessors"][i]
        o, v = view(a["bufferView"])
        ct = {5126: "<f4", 5125: "<u4", 5123: "<u2"}[a["componentType"]]
        nc = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}[a["type"]]
        o, w = o + a.get("byteOffset", 0), nc * int(ct[2])
        st = v.get("byteStride", 0) or w
        return np.stack([np.frombuffer(b, ct, nc, o + k * st) for k in range(a["count"])]) if st != w \
            else np.frombuffer(b, ct, a["count"] * nc, o).reshape(-1, nc)

    def image(mat):
        t = mat["pbrMetallicRoughness"]["baseColorTexture"]["index"]
        o, v = view(j["images"][j["textures"][t]["source"]]["bufferView"])
        return np.asarray(Image.open(io.BytesIO(b[o:o + v["byteLength"]])).convert("RGBA"))

    out = {}

    def walk(i, m):
        node = j["nodes"][i]
        m = m @ np.array(node.get("matrix", np.eye(4).reshape(-1)), float).reshape(4, 4).T
        if "mesh" in node:
            p = j["meshes"][node["mesh"]]["primitives"][0]
            at = p["attributes"]
            pos, nrm = acc(at["POSITION"]).astype(float), acc(at["NORMAL"]).astype(float)
            pos = (m[:3, :3] @ pos.T).T + m[:3, 3]
            nrm = (m[:3, :3] @ nrm.T).T
            nrm /= np.maximum(np.linalg.norm(nrm, axis=1, keepdims=True), 1e-9)
            out[node["name"]] = (pos, nrm, acc(at["TEXCOORD_0"]).astype(float),
                                 acc(p["indices"]).reshape(-1, 3).astype(int), j["materials"][p["material"]])
        for c in node.get("children", []):
            walk(c, m)
    for r in j["scenes"][j.get("scene", 0)]["nodes"]:
        walk(r, np.eye(4))
    return out, image


def loose(pos, tris):
    """the triangles of each loose piece"""
    ids = {}
    of = np.array([ids.setdefault(tuple(np.round(p, 5)), len(ids)) for p in pos])
    par = list(range(len(ids)))

    def find(x):
        while par[x] != x:
            par[x] = par[par[x]]
            x = par[x]
        return x
    for t in tris:
        a, b, c = (find(of[k]) for k in t)
        par[b] = a
        par[find(c)] = a
    root = np.array([find(of[t[0]]) for t in tris])
    return [np.where(root == r)[0] for r in np.unique(root)]


class Mesh:
    def __init__(self):
        self.pos, self.nrm, self.col, self.part = [], [], [], []

    def tri(self, p, n, col, part):
        """wound to face its normals (counter-clockwise from outside)"""
        p, n = np.asarray(p, float), np.asarray(n, float)
        if n.ndim == 1:
            n = np.tile(n, (3, 1))
        if np.cross(p[1] - p[0], p[2] - p[0]) @ n.sum(axis=0) < 0:
            p, n = p[[0, 2, 1]], n[[0, 2, 1]]
        self.pos.append(p)
        self.nrm.append(n)
        self.col.append(np.tile(col, (3, 1)))
        self.part.append([part] * 3)

    def add(self, src, col, part_of, sel=None):
        pos, nrm, _, tris, _ = src
        for t in (tris if sel is None else tris[sel]):
            if nrm[t].mean(axis=0)[1] > -0.35:   # not what faces the desk
                self.tri(pos[t], nrm[t], col, part_of(pos[t].mean(axis=0)))


def outline(x0, z0, x1, z1, notch):
    """a cap's outline, clockwise from above, its corners cut; notch (x, z): Enter's lower
    left part missing, left of x and below z"""
    if notch is None:
        pts = [(x0, z0), (x1, z0), (x1, z1), (x0, z1)]
    else:
        pts = [(x0, z0), (x1, z0), (x1, z1), (notch[0], z1), (notch[0], notch[1]), (x0, notch[1])]
    out = []
    n = len(pts)
    for i, p in enumerate(pts):
        a, b, p = np.array(pts[i - 1], float), np.array(pts[(i + 1) % n], float), np.array(p, float)
        u, v = (a - p) / np.linalg.norm(a - p), (b - p) / np.linalg.norm(b - p)
        if notch is not None and i == 4:   # the inner corner stays square
            out += [p]
        else:
            out += [p + u * CORNER, p + v * CORNER]
    return np.array(out)


def cap(mesh, x0, z0, x1, z1, y0, y1, notch, part):
    foot = outline(x0, z0, x1, z1, notch)
    b = BEVEL
    top = outline(x0 + b, z0 + b, x1 - b, z1 - b, None if notch is None else (notch[0] + b, notch[1] - b))
    n = len(foot)
    for i in range(n):
        k = (i + 1) % n
        a, c = [foot[i][0], y0, foot[i][1]], [foot[k][0], y0, foot[k][1]]
        d, e = [top[k][0], y1, top[k][1]], [top[i][0], y1, top[i][1]]
        nr = np.cross(np.subtract(d, a), np.subtract(c, a))
        ctr = np.array([(x0 + x1) / 2, y0, (z0 + z1) / 2]) if notch is None else np.array([(notch[0] + x1) / 2, y0, (z0 + notch[1]) / 2])
        if nr @ (np.array(a) - ctr) < 0:
            nr = -nr
        nr = nr / np.linalg.norm(nr)
        mesh.tri([a, c, d], nr, WHITE, part)
        mesh.tri([a, d, e], nr, WHITE, part)
    # the top: a fan about a point that sees every corner
    mid = (np.array([(x0 + x1) / 2, (z0 + z1) / 2]) if notch is None
           else np.array([(notch[0] + x1) / 2 + b, (z0 + notch[1]) / 2 - b]))
    for i in range(n):
        k = (i + 1) % n
        mesh.tri([[mid[0], y1, mid[1]], [top[i][0], y1, top[i][1]], [top[k][0], y1, top[k][1]]], (0, 1, 0), WHITE, part)


def simplify(p, eps):
    """Douglas-Peucker on a closed ring"""
    def rdp(q):
        if len(q) < 3:
            return q
        d = q[-1] - q[0]
        ln = np.linalg.norm(d)
        r = q - q[0]
        dist = np.linalg.norm(r, axis=1) if ln < 1e-9 else np.abs(d[0] * r[:, 1] - d[1] * r[:, 0]) / ln
        i = int(dist.argmax())
        return np.array([q[0], q[-1]]) if dist[i] <= eps else np.concatenate([rdp(q[:i + 1])[:-1], rdp(q[i:])])
    far = int(np.linalg.norm(p - p[0], axis=1).argmax())
    return np.concatenate([rdp(p[:far + 1])[:-1], rdp(p[far:])[:-1]])


def fill(rings):
    """even-odd trapezoids over closed rings (x, z): [4 corners]"""
    edges = [(r[i], r[(i + 1) % len(r)]) for r in rings for i in range(len(r))]
    zs = sorted({round(float(p[1]), 7) for r in rings for p in r})
    out = []
    for a, b in zip(zs, zs[1:]):
        if b - a < 1e-6:
            continue
        mid, cross = (a + b) / 2, []
        for p, q in edges:
            lo, hi = (p, q) if p[1] < q[1] else (q, p)
            if lo[1] <= mid < hi[1]:
                at = lambda z: lo[0] + (hi[0] - lo[0]) * (min(max(z, lo[1]), hi[1]) - lo[1]) / (hi[1] - lo[1])  # noqa: E731
                cross.append((at(mid), at(a), at(b)))
        cross.sort()
        for l, r in zip(cross[0::2], cross[1::2]):
            out.append([(l[1], a), (r[1], a), (r[2], b), (l[2], b)])
    return out


def legend(pos, uv, tris, tex, x0, z0, x1, z1, notch):
    """the cap's clear texels seen from above, as filled trapezoids"""
    w, h = int((x1 - x0) * TRACE) + 3, int((z1 - z0) * TRACE) + 3
    img, zb = np.zeros((h, w)), np.full((h, w), -1e9)
    for t in tris:
        p, u = pos[t], uv[t]
        q = np.stack([(p[:, 0] - x0) * TRACE + 1, (p[:, 2] - z0) * TRACE + 1], axis=1)
        a, b = np.maximum(np.floor(q.min(axis=0)).astype(int), 0), np.ceil(q.max(axis=0)).astype(int)
        gx, gy = np.meshgrid(np.arange(a[0], min(b[0] + 1, w)), np.arange(a[1], min(b[1] + 1, h)))
        d = (q[1, 0] - q[0, 0]) * (q[2, 1] - q[0, 1]) - (q[2, 0] - q[0, 0]) * (q[1, 1] - q[0, 1])
        if abs(d) < 1e-6:
            continue
        w1 = ((gx - q[0, 0]) * (q[2, 1] - q[0, 1]) - (q[2, 0] - q[0, 0]) * (gy - q[0, 1])) / d
        w2 = ((q[1, 0] - q[0, 0]) * (gy - q[0, 1]) - (gx - q[0, 0]) * (q[1, 1] - q[0, 1])) / d
        w0 = 1 - w1 - w2
        ok = (w0 >= -1e-3) & (w1 >= -1e-3) & (w2 >= -1e-3)
        y = (w0 * p[0, 1] + w1 * p[1, 1] + w2 * p[2, 1])[ok]
        gx, gy = gx[ok], gy[ok]
        tu = (w0[..., None] * u[0] + w1[..., None] * u[1] + w2[..., None] * u[2])[ok]
        s = y > zb[gy, gx]
        gx, gy, tu = gx[s], gy[s], tu[s]
        zb[gy, gx] = y[s]
        th, tw = tex.shape[:2]
        img[gy, gx] = 1.0 - tex[np.clip((tu[:, 1] * th).astype(int), 0, th - 1), np.clip((tu[:, 0] * tw).astype(int), 0, tw - 1), 3] / 255.0
    edge = int((BEVEL + 0.0006) * TRACE)
    img[:edge] = img[-edge:] = 0
    img[:, :edge] = img[:, -edge:] = 0
    if notch is not None:   # Enter's inner edge catches the texture's border
        img[int((notch[1] - z0) * TRACE) - edge:] = 0
    soft = Image.fromarray((img * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(BOLD * TRACE))
    rings = []
    for line in contour_generator(z=np.asarray(soft) / 255.0).lines(0.25):
        ring = simplify(np.asarray(line[:-1], float), SIMPLE * TRACE)
        area = 0.5 * abs(np.dot(ring[:, 0], np.roll(ring[:, 1], 1)) - np.dot(ring[:, 1], np.roll(ring[:, 0], 1)))
        if len(ring) >= 3 and area > (0.00022 * TRACE) ** 2:
            rings.append((ring - 1) / TRACE + (x0, z0))
    if not rings:
        return []
    every = np.concatenate(rings)
    lo, hi, room = every.min(axis=0), every.max(axis=0), np.array([x1, z1]) - BEVEL - 0.0004
    k = max(1.0, min(LARGE, float(((room - lo) / (hi - lo)).min())))
    # heights to BAND, so a letter's curves share their bands
    return fill([np.stack([p[:, 0], np.round(p[:, 1] / BAND) * BAND], axis=1) for p in (lo + (r - lo) * k for r in rings)])


def build(path):
    src, image = load(path)
    part = lambda name: next(v for k, v in src.items() if k.startswith(name))   # noqa: E731
    frame, mouse, wheel, lines = part("Keyboard Frame_Keyboard"), part("Mouse Body_Mouse"), part("Mouse Scroll"), part("Mouse Body_LED")
    keys = part("Keyboard Keys_Keyboard")
    m = Mesh()
    m.add(frame, FRAME, lambda c: 0)
    # the mouse's seams: its two buttons' and the wheel's well, by the model's own lit lines
    strips = sorted((lines[0][lines[3][t]].reshape(-1, 3) for t in loose(lines[0], lines[3])), key=lambda p: p[:, 0].mean())
    left, right = strips[0], strips[-1]
    split = (left[:, 0].max(), right[:, 0].min(), min(left[:, 2].max(), right[:, 2].max()))

    def button(c):
        if c[2] > split[2] or c[1] < 0.010:
            return 0
        return 1 if c[0] < split[0] else 2 if c[0] > split[1] else 0
    m.add(mouse, MOUSE, button)
    m.add(lines, SEAM, lambda c: 0)
    m.add(wheel, WHEEL, lambda c: 3)

    pos, _, uv, tris, mat = keys
    tex = image(mat)
    caps = []
    for t in loose(pos, tris):
        p = pos[tris[t]].reshape(-1, 3)
        caps.append((p.min(axis=0), p.max(axis=0), tris[t]))
    rows = []
    for c in sorted(caps, key=lambda c: (c[0][2], c[0][0])):   # by the back edge, then along
        for r in rows:
            if abs(r[0][0][2] - c[0][2]) < 0.004:
                r.append(c)
                break
        else:
            rows.append([c])
    if [len(r) for r in rows] != [len(r) for r in KEYS]:
        raise SystemExit("the board's rows hold %s keys, KEYS has %s" % ([len(r) for r in rows], [len(r) for r in KEYS]))
    codes = []
    for r, names in zip(rows, KEYS):
        for (lo, hi, ts), name in zip(sorted(r, key=lambda c: c[0][0]), names):
            pi = len(PARTS) + len(codes)
            codes.append(name)
            notch = None
            if hi[2] - lo[2] > 0.025:   # Enter
                p = pos[ts].reshape(-1, 3)
                low = p[p[:, 2] > hi[2] - 0.004]
                step = p[p[:, 0] < lo[0] + 0.004]
                notch = (low[:, 0].min(), step[:, 2].max())
            cap(m, lo[0], lo[2], hi[0], hi[2], lo[1], hi[1], notch, pi)
            for q in legend(pos, uv, ts, tex, lo[0], lo[2], hi[0], hi[2], notch):
                q = [(x, hi[1] + RAISE, z) for x, z in q]
                m.tri([q[0], q[1], q[2]], (0, 1, 0), INK, pi)
                m.tri([q[0], q[2], q[3]], (0, 1, 0), INK, pi)

    pos, nrm = np.concatenate(m.pos), np.concatenate(m.nrm)
    s = tg.Side()
    s.part = np.concatenate(m.part)
    s.col = np.clip(LIFT + (1.0 - LIFT) * np.concatenate(m.col), 0, 1)
    centre = (pos.min(axis=0) + pos.max(axis=0)) / 2
    R = tg.rot_x(math.radians(TILT_DEG))
    s.pos = (((pos - centre) * UNITS) @ R.T + np.asarray(OFFSET)) * FINE
    s.nrm = nrm @ R.T
    s.tris = np.arange(len(pos)).reshape(-1, 3)
    s.down = R @ np.array([0.0, -1.0, 0.0])
    s.anim = {}
    return s, codes


def emit(verts, batches, s, codes, path):
    lines = []
    w = lines.append
    w("/*")
    w(" * GENERATED by tools/gevr_kbm_model_gen.py - do not edit by hand.")
    w(" *")
    w(" * The keyboard and mouse for the watch's Controls page, from \"Keyboard and")
    w(" * Mouse\" by Helindu (sketchfab.com/Helindu), CC BY 4.0, changed: recoloured,")
    w(" * its keys and their legends remade (port/licenses/keyboard-and-mouse.txt).")
    w(" * Vertices: x, y, z, normal x, y, z, part, red, green, blue. Batches: the")
    w(" * vertex count, the triangle count, the vertex indices, then each triangle's")
    w(" * three batch-local indices packed a | b << 4 | c << 8.")
    w(" */")
    w("")
    w("#ifdef GEVR_FLAT   /* a headset's player holds its controllers */")
    w("#include <SDL.h>")
    w('#include "gevr_kbm_model.h"')
    w("")
    w("static const GevrTouchVert s_kbmVerts[%d] = {" % len(verts))
    for (p, n, c, part) in verts:
        w("    { %d, %d, %d, %d, %d, %d, %d, %d, %d, %d }," % (p[0], p[1], p[2], n[0], n[1], n[2], part, c[0], c[1], c[2]))
    w("};")
    w("")
    w("static const u16 s_kbmBatches[%d] = {" % sum(2 + len(bv) + len(bt) for bv, bt in batches))
    for bv, bt in batches:
        tri = ["0x%03x" % (a | b << 4 | c << 8) for a, b, c in bt]
        w("    %d, %d, %s, %s," % (len(bv), len(bt), ", ".join(str(v) for v in bv), ", ".join(tri)))
    w("};")
    w("")
    w("const GevrKbmMesh gevrKbmMesh = {")
    w("    s_kbmVerts, s_kbmBatches, %d, %d, %d, %d," % (len(verts), len(batches), sum(len(bv) for bv, _ in batches),
                                                         sum(len(bt) for _, bt in batches)))
    w("    { %s },   /* down, into the desk */" % ", ".join("%.4ff" % x for x in s.down))
    w("};")
    w("")
    w("/* each key's scancodes (SDL's), in the parts' order from GEVR_KBM_KEYS */")
    w("const u16 gevrKbmKeyCodes[GEVR_KBM_PARTS - GEVR_KBM_KEYS][2] = {")
    code = lambda n: "0" if n is None else "SDL_SCANCODE_" + n   # noqa: E731
    for n in codes:
        a, b = n if isinstance(n, tuple) else (n, None)
        w("    { %s, %s }," % (code(a), code(b)))
    w("};")
    w("")
    w("const f32 gevrKbmFine = %.1ff;" % FINE)
    w("const f32 gevrKbmKeyTravel = %.3ff;" % (KEY_TRAVEL * UNITS * FINE))
    w("const f32 gevrKbmMouseTravel = %.3ff;" % (MOUSE_TRAVEL * UNITS * FINE))
    w("#endif")
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")


PREVIEW_LABELS = [(64, 26, "CONTROL STYLE", (0xFF, 0x00, 0xB0)), (170, 26, "1.2 SOLITAIRE", (0xA0, 0xFF, 0xA0)),
                  (64, 43, "CONTROLLER", (0xFF, 0x00, 0xB0))]
for _i, (_n, _a) in enumerate([("WASD", "Move"), ("Arrows", "Look"), ("Q", "Weapon"), ("E / R", "Action"), ("C", "Crouch"), ("Enter", "Pause")]):
    PREVIEW_LABELS += [(36, 133 + 13 * _i, _n, (0x00, 0xAA, 0x00)), (86, 133 + 13 * _i, _a, (0x00, 0xFF, 0x00))]
for _i, (_n, _a) in enumerate([("Mouse", "Look"), ("L-Click", "Fire"), ("R-Click", "Aim"), ("Wheel", "Weapon")]):
    PREVIEW_LABELS += [(164, 133 + 13 * _i, _n, (0x00, 0xAA, 0x00)), (214, 133 + 13 * _i, _a, (0x00, 0xFF, 0x00))]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("glb")
    ap.add_argument("--out", default=os.path.join(os.path.dirname(__file__), "..", "port", "src", "gevr_kbm_model_data.c"))
    ap.add_argument("--preview", help="write preview renders of the page here")
    args = ap.parse_args()
    s, codes = build(args.glb)
    verts, tris = tg.quantize(s)
    batches = tg.make_batches(tris)
    print("keyboard and mouse: %d triangles, %d vertices, %d batches, %d loaded, %d keys"
          % (len(tris), len(verts), len(batches), sum(len(bv) for bv, _ in batches), len(codes)))
    if args.preview:
        os.makedirs(args.preview, exist_ok=True)
        emit_pos = s.pos
        s.pos = s.pos / FINE
        tg.animate = lambda side, *a: (side.pos, side.nrm)   # its parts are not the Touch pair's
        tg.render([s], os.path.join(args.preview, "kbm_rest.png"), labels=PREVIEW_LABELS)
        tg.render([s], os.path.join(args.preview, "kbm_spin.png"), spin=0.5, pitch=0.2)
        s.pos = emit_pos
    emit(verts, batches, s, codes, args.out)
    print("wrote", args.out)


if __name__ == "__main__":
    main()
