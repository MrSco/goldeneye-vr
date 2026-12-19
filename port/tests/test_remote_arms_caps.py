"""Floating VR arms (#423): no character body is left open at the shoulders.

With VR player arms: Floating, a remote VR player's rig arms give way to
floating first-person hands. Dropping the arm joints' display lists left the
torso open where each sleeve met it: the arm list's own top ring sits on the
torso matrix, so the hole showed the inside of the jacket (a flat dark square
on the cartridge's models, see-through on Bean's skin), in every style.

gevr_remote_arms.c draws the body with its arms capped instead: every arm
matrix shrunk onto its shoulder joint (gevrRemoteArmsCollectArmHubs,
gevrRemoteArmsCapPalette), so an arm triangle has no area and one that joins
the torso becomes a fan from the rim to the shoulder.

For every character body on the cartridge (assets/obseg/chr, the heads and the
first-person arm aside), in its rest pose, from the ROM:

  a. every arm matrix hangs from a shoulder (joint 4 or 5) the rule finds;
  b. capped, the body has no open edge the whole body did not have (edges
     welded by position, an open edge one that a single triangle with area
     uses): the shoulders closed;
  c. capped, nothing of the arm sticks out: every arm vertex at its shoulder;
  d. the guard itself: the old way (the arm lists dropped) does leave open
     edges, on every body with arms, so (b) would catch it.

Needs the USA ROM (GEVR_GE_ROM, or the main checkout's).
"""
import math
import sys
from pathlib import Path

from test_split_playtest import find_rom

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import gevr_model_export as ex  # noqa: E402
import gevr_model_probe as probe  # noqa: E402

ARM_JOINTS = range(4, 10)   # gevr_remote_arms.c gevrRemoteArmsIsArmJoint
WELD = 1.0                  # model units (0.1 mm at a character's scale)


def bodies():
    for d in sorted((ROOT / "assets/obseg/chr").iterdir()):
        if d.is_dir() and not d.name.startswith("head") and d.name != "suit_lf_hand":
            yield "C%sZ" % d.name


def rig(m, data):
    """each group node: (joint id, its matrices, its parent node)"""
    out = {}
    for n, g in m.groups.items():
        rod = m.ptr(n + 4)
        op = probe.be16(data, n)
        if g["op"] != 2:
            continue
        jid = probe.be16(data, rod + 0xC)
        mids = [ex.s16(data, rod + 0xE + 2 * k) for k in range(3)]
        mids = [mids[0], mids[1] if op & 0x100 else -1, mids[2] if op & 0x200 else -1]
        out[n] = (jid, mids, g["parent"])
    return out


def hubs(groups):
    """arm matrix -> its shoulder's matrix, as gevrRemoteArmsCollectArmHubs (the topmost arm joint above it)"""
    hub = {}
    for n, (jid, mids, parent) in groups.items():
        if jid not in ARM_JOINTS:
            continue
        root = n
        while groups.get(groups[root][2], (None,))[0] in ARM_JOINTS:
            root = groups[root][2]
        for mi in mids:
            if mi >= 0:
                hub.setdefault(mi, groups[root][1][0])
    return hub


def key(p):
    return tuple(round(c / WELD) for c in p)


def area(a, b, c):
    u = [b[i] - a[i] for i in range(3)]
    v = [c[i] - a[i] for i in range(3)]
    x = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
    return 0.5 * math.sqrt(sum(k * k for k in x))


def open_edges(tris):
    use = {}
    for a, b, c in tris:
        if area(a, b, c) < 0.5:
            continue
        ka, kb, kc = key(a), key(b), key(c)
        if len({ka, kb, kc}) < 3:
            continue
        for e in ((ka, kb), (kb, kc), (kc, ka)):
            e = tuple(sorted(e))
            use[e] = use.get(e, 0) + 1
    return {e for e, n in use.items() if n == 1}


def main():
    rom_path = find_rom()
    if not rom_path:
        print("FAIL: needs the USA ROM (GEVR_GE_ROM)")
        return 1
    rom = probe.load_rom(str(rom_path))
    failed, checked = [], 0
    for name in bodies():
        ns, _nm, nt = ex.header_counts(name)
        off, size = probe.manifest_lookup(name)
        data = probe.decompress_1172(rom[off:off + size])
        m = ex.Model(data, ns, nt)
        out = m.export(name)
        groups = rig(m, data)
        hub = hubs(groups)
        if not hub:
            continue   # no arms on this body
        checked += 1
        verts = out["verts"]
        arm_mtx = {mi for jid, mids, _ in groups.values() if jid in ARM_JOINTS for mi in mids if mi >= 0}
        shoulders = {groups[n][1][0] for n in groups if groups[n][0] in (4, 5)}
        # a. every arm matrix has a shoulder hub
        if set(hub) != arm_mtx or not set(hub.values()) <= shoulders:
            failed.append("%s: a. arm matrices without a shoulder (%s)" % (name, sorted(arm_mtx - set(hub))))
        part_group = {p["node"]: p["group"] for p in out["parts"]}
        hub_pos = {mi: m.mtx_translation(h) for mi, h in hub.items()}

        def pos(v, capped):
            return hub_pos[v["mtx"]] if capped and v["mtx"] in hub_pos else v["pos"]

        whole = [tuple(verts[i]["pos"] for i in t["v"]) for t in out["tris"]]
        capped = [tuple(pos(verts[i], True) for i in t["v"]) for t in out["tris"]]
        in_arm = lambda t: groups.get(part_group.get(t["node"]), (0,))[0] in ARM_JOINTS
        dropped = [tuple(verts[i]["pos"] for i in t["v"]) for t in out["tris"] if not in_arm(t)]
        before = open_edges(whole)
        new = open_edges(capped) - before
        # b. closed shoulders
        if new:
            failed.append("%s: b. %d open edges capped, e.g. %s" % (name, len(new), sorted(new)[:3]))
        # c. every arm vertex at its shoulder
        far = max((math.dist(pos(v, True), hub_pos[v["mtx"]]) for v in verts if v["mtx"] in hub_pos), default=0.0)
        if far > 1e-3:
            failed.append("%s: c. an arm vertex %.1f from its shoulder" % (name, far))
        # d. the guard sees the old hole
        old = open_edges(dropped) - before
        if not old:
            failed.append("%s: d. dropping the arm lists left no open edge (the guard sees nothing)" % name)
        print("%s %s: %d arm matrices, %d open edges dropped, %d capped" % (
            "PASS" if not any(f.startswith(name + ":") for f in failed) else "FAIL", name, len(hub), len(old), len(new)),
            flush=True)
    if checked < 30:
        failed.append("only %d bodies with arms checked" % checked)
    print("PASS (%d bodies)" % checked if not failed else "FAIL:\n  " + "\n  ".join(failed))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
