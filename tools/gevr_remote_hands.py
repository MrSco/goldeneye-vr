#!/usr/bin/env python3
"""
Lay every floating VR hand on one frame (Discussion #423).

Why
---
A remote VR player's floating hands (port/src/gevr_remote_arms.c) borrow the
first-person hand models: the fist, the taser's and the PP7's grip hands, the
watch laser's pointing hand and the watch arm. Each was modelled for its own
first-person shot, so the same tracked grip showed each of them at its own
wrist angle (the taser's hand pitched up, the pointing hand turned across to
press the watch, the watch arm a left arm eleven times the size), and the
sleeves and the held gun had nothing in common to sit on.

This tool measures, from the cartridge's own models, where each hand lies on
the PP7's grip hand (the hand first person fits the controller to), and writes
the result as port/src/gevr_remote_hands_data.h:

  hands    each hand's skin surface fitted onto the PP7 hand's (trimmed ICP).
           Right hands (the gun models) keep their size, the watch arm, a left
           arm at the character's scale, is mirrored and scaled: GoldenEye's
           own handedness, so a fit never picks it.
  sleeve   the watch laser's sleeves (one per outfit, switches 29-34) sit on its
           left arm; fitting that arm onto the PP7 hand puts the sleeve where
           a PP7 hand's would be. Its axis, wrist end and length along it are
           measured: the remote code draws it whole, wrist to elbow, from
           where each hand ends. Each sleeve is an open shell (first person
           modelled the side its eye sees, cut along one plane of the model):
           that plane is measured, and the remote code draws the sleeve a
           second time mirrored across it, the half first person left out.
  reach    the PP7 hand's reach from that wrist end, to size the hands to the
           character's own (the rig's wrist to its farthest hand vertex).
  gun      the PP7 a guard holds (PchrwppkZ) fitted onto the PP7 in the first
           person model: where a held gun's origin and axes lie in the hand.

The output holds only these measured numbers (no geometry). With --check it
derives everything again and compares it with the header instead
(port/tests/test_remote_hands_data.py).

Usage
-----
    python tools/gevr_remote_hands.py [--rom ROM] [--check]
"""
import argparse
import itertools
import math
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import gevr_model_export as ex  # noqa: E402
import gevr_model_probe as probe  # noqa: E402

OUT = os.path.join(REPO, "port", "src", "gevr_remote_hands_data.h")

# skin textures of the first-person hands (0x701, the bare forearm, is left out:
# the hands carry different lengths of it)
SKIN = {0x6fc, 0x6fd, 0x6fe, 0x6ff, 0x700, 0x702, 0x703, 0x704, 0x705, 0x706}
SLEEVE_SWITCHES = range(29, 35)   # GwatchlaserZ: boiler, Brosnan, Connery, blue, jungle, snow
SAMPLES = 900
# the watch laser's right palm list also holds the left wrist's watch, which
# gevr_model.c drops from the floating hand's private load (gevrModelWatchGripHeader)
WATCH_FILTERED = set(range(0x5dd, 0x5e4)) | {0x648, 0x809}
# the lists the remote code draws of each model: the PP7's and taser's hand
# switches, the watch arm without its sleeves (switches 4-9)
DRAWN = {
    "PPK": lambda p: p["switch"] in range(8, 14),
    "TASER": lambda p: p["switch"] in range(8, 14),
    "FIST": lambda p: True,
    "POINT": lambda p: p["numvtx"] in (886, 104),
    "WATCHARM": lambda p: p["switch"] not in range(4, 10),
}

# name, model file, which DL parts are the hand, coordinates, mirrored (a left hand), scaled
HANDS = [
    ("PPK", "GwppkZ", lambda p: p["switch"] in range(8, 14), "model", False, False),
    ("TASER", "GtaserZ", lambda p: p["switch"] in range(8, 14), "model", False, False),
    ("FIST", "GfistZ", lambda p: True, "model", False, False),
    ("POINT", "GwatchlaserZ", lambda p: p["numvtx"] in (886, 104), "model", False, False),
    ("WATCHARM", "Csuit_lf_handZ", lambda p: p["switch"] is None and p["numvtx"] == 476, "local", True, True),
    ("SLEEVEARM", "GwatchlaserZ", lambda p: p["numvtx"] == 566, "model", True, False),
]


def find_rom(arg):
    for p in (arg, os.environ.get("GEVR_GE_ROM"), os.path.join(REPO, "007 - GoldenEye.z64"),
              os.path.join(os.environ.get("USERPROFILE", os.path.expanduser("~")),
                           "Documents", "other_projects", "goldeneye-vr", "007 - GoldenEye.z64"),
              os.path.join(os.environ.get("USERPROFILE", os.path.expanduser("~")),
                           "OneDrive", "GoldenEyeVR", "007 - GoldenEye.z64")):
        if p and os.path.isfile(p):
            return p
    return None


_CACHE = {}


def load(rom, name):
    if name not in _CACHE:
        ns, _nm, nt = ex.header_counts(name)
        off, size = probe.manifest_lookup(name)
        m = ex.Model(probe.decompress_1172(rom[off:off + size]), ns, nt)
        _CACHE[name] = m.export(name)
    return _CACHE[name]


def coords(d, v, key):
    """A vertex where the game draws it: 'local' for the watch arm (its hand
    matrix), else the rest pose with every group's origin, the root's too
    (model.c sets the root matrix at its origin, as first person poses it)."""
    return v["local"] if key == "local" else v["pos"]


def tris_of(d, want, key, skin=True, labels=False):
    """The wanted lists' triangles (skin textures only unless skin=False); with
    labels, their textures too."""
    parts = {p["node"] for p in d["parts"] if want(p)}
    V = d["verts"]
    picked = [t for t in d["tris"] if t["node"] in parts and (not skin or t["tex"] in SKIN)]
    out = np.array([[coords(d, V[i], key) for i in t["v"]] for t in picked], float)
    if labels:
        return out, np.array([t["tex"] for t in picked])
    return out


def surface(tris, n=SAMPLES, labels=None):
    """Area-proportional samples on the triangles, the same every run (with
    labels, each sample's triangle's label too)."""
    area = 0.5 * np.linalg.norm(np.cross(tris[:, 1] - tris[:, 0], tris[:, 2] - tris[:, 0]), axis=1)
    cum = np.cumsum(area)
    idx = np.minimum(np.searchsorted(cum, (np.arange(n) + 0.5) * cum[-1] / n), len(tris) - 1)
    k = np.arange(n)
    u = (k * 0.7548776662) % 1.0
    v = (k * 0.5698402910) % 1.0
    flip = u + v > 1
    u[flip] = 1 - u[flip]
    v[flip] = 1 - v[flip]
    t = tris[idx]
    pts = t[:, 0] + u[:, None] * (t[:, 1] - t[:, 0]) + v[:, None] * (t[:, 2] - t[:, 0])
    return pts if labels is None else (pts, labels[idx])


def umeyama(src, dst, mirror, scaled):
    ms, md = src.mean(0), dst.mean(0)
    a, b = src - ms, dst - md
    U, S, Vt = np.linalg.svd(a.T @ b / len(src))
    D = np.eye(3)
    if np.linalg.det(Vt.T @ U.T) * (-1.0 if mirror else 1.0) < 0:
        D[2, 2] = -1
    R = Vt.T @ D @ U.T
    s = np.trace(np.diag(S) @ D) / (a ** 2).sum(1).mean() if scaled else 1.0
    return s, R, md - s * R @ ms


def nearest(a, b, la=None, lb=None):
    """Each point of a's nearest in b; with labels, the nearest of the same
    label where b has that label (a label b lacks pairs with any point)"""
    d = ((a[:, None, :] - b[None, :, :]) ** 2).sum(2)
    if la is not None:
        same = la[:, None] == lb[None, :]
        has = same.any(1)
        d = np.where(same | ~has[:, None], d, np.inf)
    i = d.argmin(1)
    return i, np.sqrt(d[np.arange(len(a)), i])


def fit(src, dst, mirror, scaled, ls=None, ld=None):
    """Trimmed ICP from every axis-aligned start of the wanted handedness: the
    hands are posed differently (fist, grip, point), so the worst tenth of the
    pairs is left out of each step. With labels (the hands' skin textures, the
    same surfaces in every first-person hand: the back of the hand, the palm, the
    knuckles), a sample pairs only with the same surface, so a hand cannot lie on
    the PP7's turned over: the pointing hand did, half a turn round its wrist,
    palm where the PP7 has its back, when any surface could pair with any. Each
    start is refined both ways (any pairs, then same-surface pairs only) and the
    fit kept is the one whose same surfaces lie closest."""
    ms, md = src.mean(0), dst.mean(0)
    ss = np.sqrt(((src - ms) ** 2).sum(1).mean())
    sd = np.sqrt(((dst - md) ** 2).sum(1).mean())
    best = None
    for perm in itertools.permutations(range(3)):
        for signs in itertools.product((1, -1), repeat=3):
            R = np.zeros((3, 3))
            for r in range(3):
                R[r, perm[r]] = signs[r]
            if (np.linalg.det(R) < 0) != mirror:
                continue
            R0 = R
            for labelled in ((False, True) if ls is not None else (False,)):
                R = R0
                s = sd / ss if scaled else 1.0
                t = md - s * R @ ms
                for _ in range(40):
                    if labelled:
                        i, dist = nearest((s * (R @ src.T)).T + t, dst, ls, ld)
                    else:
                        i, dist = nearest((s * (R @ src.T)).T + t, dst)
                    keep = dist <= np.percentile(dist, 90)
                    s, R, t = umeyama(src[keep], dst[i[keep]], mirror, scaled)
                moved = (s * (R @ src.T)).T + t
                _, there = nearest(moved, dst, ls, ld)
                _, back = nearest(dst, moved, ld, ls)
                err = (np.sqrt((there ** 2).mean()) + np.sqrt((back ** 2).mean())) / 2 / sd
                if best is None or err < best[0] - 1e-9:
                    best = (err, s, R, t)
    if ls is None:
        return best
    # the closeness reported: any surface to any, as for the unlabelled fits
    _, s, R, t = best
    moved = (s * (R @ src.T)).T + t
    _, there = nearest(moved, dst)
    _, back = nearest(dst, moved)
    return ((np.sqrt((there ** 2).mean()) + np.sqrt((back ** 2).mean())) / 2 / sd, s, R, t)


def derive(rom):
    out = {"hands": {}}
    ppk = load(rom, "GwppkZ")
    tri, lab = tris_of(ppk, HANDS[0][2], "model", labels=True)
    ref, rlab = surface(tri, labels=lab)
    # the sleeve's arm is laid on the PP7 hand with both forearms (0x701): a
    # hand open on the watch fits a gripping one too loosely to say which way
    # its forearm runs, and the sleeve follows the forearm
    armref = surface(tris_of(ppk, HANDS[0][2], "model", skin=False))
    for key, model, want, ck, mirror, scaled in HANDS:
        whole = key == "SLEEVEARM"
        if whole:
            src = surface(tris_of(load(rom, model), want, ck, skin=False))
            err, s, R, t = fit(src, armref, mirror, scaled)
        else:
            tri, lab = tris_of(load(rom, model), want, ck, labels=True)
            src, slab = surface(tri, labels=lab)
            err, s, R, t = fit(src, ref, mirror, scaled, slab, rlab)
        out["hands"][key] = {"s": s, "R": R, "t": t, "err": err, "mirror": mirror}

    # the sleeves, carried onto the PP7 hand with the arm they were made for
    arm = out["hands"]["SLEEVEARM"]
    wl = load(rom, "GwatchlaserZ")
    sl = tris_of(wl, lambda p: p["switch"] in SLEEVE_SWITCHES, "model", skin=False).reshape(-1, 3)
    sl = (arm["s"] * (arm["R"] @ sl.T)).T + arm["t"]
    hand = (arm["s"] * (arm["R"] @ tris_of(wl, HANDS[5][2], "model").reshape(-1, 3).T)).T + arm["t"]
    c = sl.mean(0)
    axis = np.linalg.svd(sl - c)[2][0]
    if np.dot(hand.mean(0) - c, axis) > 0:
        axis = -axis            # pointing from the wrist up the forearm
    proj = (sl - c) @ axis
    near, far = np.percentile(proj, 2), proj.max()
    ring = sl[proj <= near + 0.15 * (far - near)]
    wrist = ring.mean(0) - axis * (np.dot(ring.mean(0) - c, axis) - near)
    radial = (sl - c) - np.outer(proj, axis)
    out["sleeve"] = {"axis": axis, "wrist": wrist, "length": far - near,
                     "radius": float(np.percentile(np.linalg.norm(radial, axis=1), 90))}

    # the PP7 hand's reach: from its wrist (on the sleeve's axis where the skin
    # meets the forearm) to the farthest point of the hand, as the rig's is
    # measured from its wrist joint
    pts = tris_of(ppk, HANDS[0][2], "model").reshape(-1, 3)
    pr = (pts - wrist) @ axis
    joint = wrist + axis * float(np.percentile(pr, 98))
    out["reach"] = float(np.linalg.norm(pts - joint, axis=1).max())

    # one size: each hand scaled about that wrist to the PP7 hand's reach (the
    # first-person hands were each modelled at their own: the fist a fifth bigger)
    for key, model, want, ck, mirror, scaled in HANDS:
        if key in ("PPK", "SLEEVEARM"):
            continue
        h = out["hands"][key]
        p = (h["s"] * (h["R"] @ tris_of(load(rom, model), want, ck).reshape(-1, 3).T)).T + h["t"]
        k = out["reach"] / float(np.linalg.norm(p - joint, axis=1).max())
        h["s"] *= k
        h["t"] = joint + k * (h["t"] - joint)
        h["size"] = k

    # each hand on the sleeve: its own lists that would stick out of the sleeve
    # (a sleeve of its own: wider than the shared one past the wrist) are hidden,
    # and the sleeve, its whole length (a forearm, wrist to elbow), starts where
    # the rest of the hand ends (the hands with no forearm of their own)
    overlap = 0.1 * out["sleeve"]["radius"]
    radius = out["sleeve"]["radius"]
    for key, model, want, ck, mirror, scaled in HANDS:
        if key == "SLEEVEARM":
            continue
        h, m = out["hands"][key], load(rom, model)
        V = m["verts"]
        hide, end = [], -1e9
        for part in m["parts"]:
            if not DRAWN[key](part):
                continue
            tris = [t for t in m["tris"] if t["node"] == part["node"]
                    and not (key == "POINT" and t["tex"] in WATCH_FILTERED)]
            if not tris:
                continue
            p = np.array([coords(m, V[i], ck) for t in tris for i in t["v"]], float)
            p = (h["s"] * (h["R"] @ p.T)).T + h["t"]
            pr = (p - wrist) @ axis
            rad = np.linalg.norm((p - wrist) - np.outer(pr, axis), axis=1)
            if ((pr > 0) & (rad > radius)).any():
                hide.append(part["numvtx"])
                continue
            end = max(end, float(pr.max()))
        h["hide"] = hide
        h["start"] = min(0.0, end) - overlap
        h["end"] = end

    # the sleeves are open shells: first person modelled only the side its eye
    # sees, cut along one plane of the watch laser's model (both long edges of
    # the cut lie in it). Each sleeve's other half is the visible half mirrored
    # across that plane, so the remote code draws it a second time, mirrored:
    # the plane, n . p = d in the model's own coordinates, one a sleeve
    out["seams"] = []
    for sw in SLEEVE_SWITCHES:
        out["seams"].append(seam_plane(wl, sw))

    # the guard's PP7 on the first-person PP7 (the gun's own parts: not the hand,
    # its sleeves, the magazine's switches or the muzzle flash)
    gp = load(rom, "GwppkZ")
    gun = [p["node"] for p in gp["parts"]
           if p["switch"] is None or p["switch"] == 7]
    gtri = tris_of(gp, lambda p: p["node"] in gun, "model", skin=False)
    ptri = tris_of(load(rom, "PchrwppkZ"), lambda p: True, "model", skin=False)
    err, s, R, t = fit(surface(ptri), surface(gtri), False, True)
    pv = ptri.reshape(-1, 3)
    out["gun"] = {"s": s, "R": R, "t": t, "err": err,
                  "mid": float((pv[:, 1].min() + pv[:, 1].max()) / 2)}
    return out


def open_edges(m, want):
    """the wanted lists' edges only one triangle has (an open shell's border), as
    pairs of model points"""
    V = m["verts"]
    parts = {p["node"] for p in m["parts"] if want(p)}
    count, first = {}, {}
    for t in m["tris"]:
        if t["node"] not in parts:
            continue
        for a, b in ((0, 1), (1, 2), (2, 0)):
            pa, pb = tuple(np.round(V[t["v"][a]]["pos"], 3)), tuple(np.round(V[t["v"][b]]["pos"], 3))
            e = (min(pa, pb), max(pa, pb))
            count[e] = count.get(e, 0) + 1
    return [np.array(e, float) for e, n in count.items() if n == 1]


def seam_plane(m, sw):
    """the plane a sleeve (one list of switch sw) was cut along: its open edges that
    run along it (not round its ends), a plane fitted through them: (n, d, worst
    distance of a cut point from it)"""
    edges = open_edges(m, lambda p: p["switch"] == sw)
    pts = []
    allp = np.array([q for e in edges for q in e])
    c = allp.mean(0)
    run = np.linalg.svd(allp - c)[2][0]          # the sleeve's long way
    for e in edges:
        dv = e[1] - e[0]
        if abs(dv @ run) > 0.7 * np.linalg.norm(dv):
            pts += [e[0], e[1]]
    pts = np.array(pts)
    c = pts.mean(0)
    n = np.linalg.svd(pts - c)[2][2]
    if n[np.argmax(np.abs(n))] < 0:
        n = -n
    return {"n": n, "d": float(c @ n), "worst": float(np.abs((pts - c) @ n).max()), "cut": pts}


def rows(h):
    """p_ppk = p . M[0..2] + M[3] (gevr_remote_arms.c's row vectors)"""
    M = (h["s"] * h["R"]).T
    return [list(M[0]), list(M[1]), list(M[2]), list(h["t"])]


def render(d):
    L = ["/* Generated by tools/gevr_remote_hands.py from the cartridge's models: do not edit.",
         " * Where each floating hand lies on the PP7's first-person grip hand (Discussion #423).",
         " * p_ppk = p . M[0] .. M[2] rows + M[3], p in the coordinates gevr_remote_arms.c poses",
         " * the model in. Only measured numbers: no geometry. */",
         "#ifndef GEVR_REMOTE_HANDS_DATA_H",
         "#define GEVR_REMOTE_HANDS_DATA_H", "",
         "enum {"]
    keys = [h[0] for h in HANDS]
    for i, k in enumerate(keys):
        L.append("    RA_FIT_%s = %d," % (k, i))
    L.append("    RA_FIT_COUNT = %d" % len(keys))
    L.append("};")
    L.append("")
    L.append("static const float s_raHandFit[RA_FIT_COUNT][4][3] = {")
    for k in keys:
        h = d["hands"][k]
        L.append("    /* %s: fit error %.3f of the hand's size, %s%s */"
                 % (k, h["err"], "mirrored (a left hand)" if h["mirror"] else "a right hand",
                    ", scaled %.3f to the PP7 hand's reach" % h["size"] if "size" in h else ""))
        L.append("    {")
        for r in rows(h):
            L.append("        { %s }," % ", ".join("%.6ff" % x for x in r))
        L.append("    },")
    L.append("};")
    L.append("")
    s = d["sleeve"]
    L.append("/* the sleeve on the PP7 hand: from its wrist end up the forearm */")
    L.append("static const float s_raSleeveAxis[3] = { %s };" % ", ".join("%.6ff" % x for x in s["axis"]))
    L.append("static const float s_raSleeveWrist[3] = { %s };" % ", ".join("%.6ff" % x for x in s["wrist"]))
    L.append("#define RA_SLEEVE_LENGTH %.6ff" % s["length"])
    L.append("#define RA_SLEEVE_RADIUS %.6ff" % s["radius"])
    L.append("/* where each hand's sleeve starts on that axis (the rest of the hand ends there;")
    L.append(" * the sleeve runs its whole length from there) and the size of the hand's lists")
    L.append(" * that would stick out */")
    L.append("static const float s_raSleeveStart[RA_FIT_COUNT] = { %s };"
             % ", ".join("%.6ff" % d["hands"][k].get("start", 0.0) for k in keys))
    L.append("static const short s_raHandHide[RA_FIT_COUNT][2] = { %s };"
             % ", ".join("{ %s }" % ", ".join(str(x) for x in (d["hands"][k].get("hide", []) + [0, 0])[:2]) for k in keys))
    L.append("/* each sleeve's cut (switches 29-34 of GwatchlaserZ), n . p = d in that model's")
    L.append(" * own coordinates: the sleeve is an open shell, its other half itself mirrored")
    L.append(" * across this plane */")
    L.append("static const float s_raSleeveSeam[6][4] = {")
    for sw, k in zip(SLEEVE_SWITCHES, d["seams"]):
        L.append("    { %s }, /* switch %d: its cut within %.1f of the plane */"
                 % (", ".join("%.6ff" % x for x in list(k["n"]) + [k["d"]]), sw, k["worst"]))
    L.append("};")
    L.append("/* the PP7 hand's reach from that wrist end */")
    L.append("#define RA_PPK_REACH %.6ff" % d["reach"])
    g = d["gun"]
    L.append("")
    L.append("/* a held gun (the guard's PP7, PchrwppkZ) on the PP7 hand: fit error %.3f, %.6f PP7 units a gun unit */"
             % (g["err"], g["s"]))
    L.append("static const float s_raGunFit[4][3] = {")
    for r in rows(g):
        L.append("    { %s }," % ", ".join("%.6ff" % x for x in r))
    L.append("};")
    L.append("#define RA_GUN_SCALE %.6ff" % g["s"])
    L.append("#define RA_GUN_MID_Y %.6ff  /* the held gun's middle across (its Y), for the left hand */" % g["mid"])
    L.append("")
    L.append("#endif")
    return "\n".join(L) + "\n"


def parse(text):
    """the numbers in a header, in order"""
    import re
    body = text.split("enum {", 1)[1]
    body = re.sub(r"/\*.*?\*/", "", body, flags=re.S)
    body = re.sub(r"RA_FIT_\w+ = \d+,?", "", body)
    body = re.sub(r"\[RA_FIT_COUNT\]|\[\d+\]", "", body)
    return [float(x) for x in re.findall(r"-?\d+(?:\.\d+)?(?:e-?\d+)?", body)]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--rom")
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--out", default=OUT)
    a = ap.parse_args()
    rom_path = find_rom(a.rom)
    if not rom_path:
        print("no ROM (--rom or GEVR_GE_ROM)")
        return 2
    d = derive(probe.load_rom(rom_path))
    text = render(d)
    if a.check:
        with open(a.out, encoding="utf-8") as f:
            have = parse(f.read())
        want = parse(text)
        if len(have) != len(want):
            print("FAIL: %s has %d numbers, the ROM gives %d" % (a.out, len(have), len(want)))
            return 1
        worst = max(abs(x - y) / max(1.0, abs(y)) for x, y in zip(have, want))
        if worst > 2e-3:
            print("FAIL: %s is stale (worst difference %.4g): run tools/gevr_remote_hands.py" % (a.out, worst))
            return 1
        print("OK: %s matches the ROM (worst difference %.2g)" % (a.out, worst))
        return 0
    with open(a.out, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)
    for k, h in d["hands"].items():
        print("%-10s err %.3f scale %.4f" % (k, h["err"], h["s"]))
        if k != "SLEEVEARM":
            print("           sleeve from %.1f, hides lists of %s vertices" % (h["start"], h["hide"]))
    print("sleeve length %.1f radius %.1f, reach %.1f, gun err %.3f scale %.4f"
          % (d["sleeve"]["length"], d["sleeve"]["radius"], d["reach"], d["gun"]["err"], d["gun"]["s"]))
    for sw, k in zip(SLEEVE_SWITCHES, d["seams"]):
        print("sleeve %d cut within %.2f of its plane" % (sw, k["worst"]))
    print("wrote", a.out)
    return 0


if __name__ == "__main__":
    sys.exit(main())
