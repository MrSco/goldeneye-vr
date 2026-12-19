"""Eight matching views of a first-person hand before and after patching.

python tools/gevr_hand_review.py ROM.z64 trigger sheet.png --files XBLA_FILES \
    --reference GwatchlaserZ [--baseline OLD_PORT_SRC] [--blend local.blend]
python tools/gevr_hand_review.py ROM.z64 GwppkZ sheet.png

Use a cartridge model name or a Bean gun directory. Requires NumPy and
Pillow, plus the patch generator's C compiler for Bean. The optional baseline
directory holds an earlier pair of gevr_bean_handpatch*.inc.h files. Clay
shading intentionally removes texture detail to expose the silhouette.
The optional Blender scene contains decoded assets. Keep it local.
"""

import argparse
import json
import os
import subprocess
import tempfile
from pathlib import Path

import gevr_handpatch_port as port
import numpy as np
from gevr_bean_handpatch import ROOT, dump_tool, read_dump
from gevr_model_export import header_counts, probe
from PIL import Image, ImageDraw, ImageFont


def cartridge(rom, name, watch_arm=False):
    patch = json.loads((ROOT / "tools/handpatch" / f"{name}.patch.json").read_text())
    source = patch.get("ported_from", name)
    switches, _, textures = header_counts(source)
    if source == name:
        offset, size = probe.manifest_lookup(name)
        data = probe.decompress_1172(rom[offset : offset + size])
    else:
        data = port.files(rom)[name]
    m, _ = port.model(data, switches, textures)
    if not port.exact(patch, m):
        raise ValueError(f"{name} does not match its hand patch")
    # Ported patches already isolate their hand nodes and remap the
    # pictures. The retail lists can also contain sleeves or a watch.
    def skin(tex):
        return source != name or 0x701 <= tex <= 0x706

    blocks = {p["node"]: np.array(p["block_xyz"]) for p in m["parts"]}
    parts = patch["parts"]
    if name == "GwatchlaserZ":
        parts = parts[:1] if watch_arm else parts[1:3]
    if source == "Csuit_lf_handZ":
        parts = parts[:1]  # no outfit sleeves
    nodes = {int(k, 16) for part in parts for k in part["nodes"]}
    raw = [
        [m["verts"][i]["pos"] for i in t["v"]]
        for t in m["tris"]
        if (name == "GfistZ" or t["node"] in nodes) and skin(t["tex"])
    ]

    def rest(v):
        mix = v["mix"] if "mix" in v else [(v["node"], v["ref"], 1)]
        p = sum(blocks[int(node, 16)][i] * weight for node, i, weight in mix)
        return p + np.array(m["matrices"][str(v["mtx"])])

    added = []
    for part in parts:
        for group in part["groups"]:
            if not skin(int(group["tex"], 16)):
                continue
            pts = np.array([rest(v) for v in group["verts"]])
            added.extend(pts[group["tris"]])
    if not raw:
        raise ValueError(f"No skin triangles for {name}")
    return np.array(raw, float), np.array(raw + added, float)


def bean(files, name, include):
    with tempfile.TemporaryDirectory() as temp:
        exe = dump_tool(temp, include)
        mode = ["press"] if name == "trigger" else []
        data = read_dump(exe, files / "new/gun" / name / "default.bin", *mode)
        return data[:, :9].astype(float).reshape(-1, 3, 3)


def render(tris, view, centre, radius, size):
    p = (tris - centre) @ view.T
    a, b, c = p.transpose(1, 0, 2)
    normals = np.cross(b - a, c - a)
    normals /= np.maximum(np.linalg.norm(normals, axis=1, keepdims=True), 1e-9)
    light = normals @ [-0.36, 0.46, 0.79]
    shade = 0.47 + 0.40 * np.maximum(light, 0) + 0.13 * np.abs(normals[:, 2])
    p[:, :, :2] *= [size * 0.47 / radius, -size * 0.47 / radius]
    p[:, :, :2] += size / 2
    img = np.full((size, size, 3), [235, 237, 241], np.uint8)
    depth = np.full((size, size), -np.inf)
    for tri, tone in zip(p, shade):
        x0, y0 = np.maximum(0, np.floor(tri[:, :2].min(0)).astype(int))
        x1, y1 = np.minimum(size, np.ceil(tri[:, :2].max(0)).astype(int))
        a, b, c = tri
        u, v = b - a, c - a
        det = u[0] * v[1] - u[1] * v[0]
        if abs(det) < 1e-8:
            continue
        y, x = np.ogrid[y0:y1, x0:x1]
        x, y = x + 0.5 - a[0], y + 0.5 - a[1]
        s, t = (x * v[1] - y * v[0]) / det, (y * u[0] - x * u[1]) / det
        z = a[2] + s * u[2] + t * v[2]
        buf = depth[y0:y1, x0:x1]
        win = (s >= 0) & (t >= 0) & (s + t <= 1) & (z > buf)
        buf[win] = z[win]
        img[y0:y1, x0:x1][win] = tone * np.array([225, 177, 149])
    return Image.fromarray(img)


def sheet(columns, path, size=320):
    views = [
        ("Front", 0, 0),
        ("Back", 180, 0),
        ("Left", 90, 0),
        ("Right", -90, 0),
        ("Top", 0, 90),
        ("Bottom", 0, -90),
        ("Three-quarter", 45, 36),
        ("Reverse", -135, -36),
    ]
    stride = len(columns) * size + 8
    image = Image.new("RGB", (2 * stride, 4 * (size + 32)), "#18202b")
    draw = ImageDraw.Draw(image)
    font = ImageFont.load_default(size=15)
    bounds = []
    for _, mesh in columns:
        centre = (mesh.min((0, 1)) + mesh.max((0, 1))) / 2
        bounds.append((centre, np.linalg.norm(mesh - centre, axis=2).max()))
    bounds[0] = bounds[1]
    for i, (label, yaw, pitch) in enumerate(views):
        cy, cp = np.cos(np.radians([yaw, pitch]))
        sy, sp = np.sin(np.radians([yaw, pitch]))
        view = np.array([[cy, 0, sy], [sp * sy, cp, -sp * cy], [-cp * sy, sp, cp * cy]])
        for j, (title, mesh) in enumerate(columns):
            x, y = (i % 2) * stride + size * j, (i // 2) * (size + 32)
            draw.text((x + 8, y + 7), f"{label}   /   {title}", font=font, fill="white")
            tile = render(mesh, view, *bounds[j], 2 * size)
            image.paste(tile.resize((size, size), Image.Resampling.LANCZOS), (x, y + 32))
    image.save(path)


def scene(columns, path):
    """Send the same meshes to Blender without bundling ROM readers into Blender."""
    with tempfile.TemporaryDirectory() as temp:
        data = Path(temp) / "hands.npz"
        np.savez(data, *[tris for _, tris in columns], names=[name for name, _ in columns])
        subprocess.run(
            [
                os.environ.get("BLENDER", "blender"), "-b", "--factory-startup",
                "--python-exit-code", "1", "-P", str(ROOT / "tools/blender/gevr_hand_review_scene.py"),
                "--", str(data), str(path.resolve()),
            ],
            check=True,
        )


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("rom", type=Path)
    parser.add_argument("model")
    parser.add_argument("out", type=Path)
    parser.add_argument("--files", type=Path)
    parser.add_argument("--reference")
    parser.add_argument("--baseline", type=Path)
    parser.add_argument("--blend", type=Path, help="save editable copies side by side in a local Blender scene")
    parser.add_argument("--watch-arm", action="store_true", help="show the other hand of GwatchlaserZ")
    args = parser.parse_args()
    rom = probe.load_rom(args.rom)
    if args.files:
        before = bean(args.files, args.model, args.baseline)
        after = bean(args.files, args.model, ROOT / "port/src")
    else:
        before, after = cartridge(rom, args.model, args.watch_arm)
    columns = [("Previous" if args.baseline else "Raw", before), (args.model, after)]
    if args.reference:
        columns.append((args.reference, cartridge(rom, args.reference)[1]))
    sheet(columns, args.out)
    if args.blend:
        scene(columns, args.blend)


if __name__ == "__main__":
    main()
