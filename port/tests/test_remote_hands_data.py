"""Floating VR hands (#423): every hand model on one frame, one size, one whole sleeve.

A remote VR player's floating hands borrow the first-person hand models (the
fist, the taser's and PP7's grip hands, the watch laser's pointing hand, the
watch arm). Each was modelled for its own first-person shot, so the same tracked
grip showed each at its own wrist angle and size (the watch arm eleven times
the rest, a fist the size of the head on Bean), the gun above the fist, a sleeve
on the watch arm only (a long box through the chest) and none on the others.

tools/gevr_remote_hands.py measures from the cartridge where each hand lies on
the PP7's grip hand (the hand first person fits the controller to) and writes
port/src/gevr_remote_hands_data.h; gevr_remote_arms.c places every hand, its
sleeve and the gun in it by that table on first person's own grip frame. From
the ROM:

  a. the header is what the ROM gives (the tool's --check);
  b. one frame: every hand's skin lies on the PP7 hand's (fit error under
     0.35 of the hand's size: the open pointing hand lies 0.33 from the
     gripping PP7), with GoldenEye's handedness (the gun models right hands,
     the watch arm a left one);
  c. one size: every hand reaches as far from its wrist as the PP7's (the
     watch arm was 11.7 times, the fist a fifth more);
  d. every hand wears the sleeve and ends cleanly in it: nothing of a hand the
     remote code draws sticks out of the sleeve past the wrist, the sleeve
     starts no later than the hand ends (no gap), and every forearm stub ends
     inside it;
  e. the sleeve is a whole forearm: drawn at its full length (squashed to a
     quarter of it, a stub at the wrist, the forearm was missing, #423), as
     long against the PP7 hand's reach as the characters' own forearms are
     against their hands (the bodies' elbow to wrist joint, within 15%);
  f. the hidden lists (a hand's own sleeve) are found by a vertex count no
     other list of that model has;
  g. the held gun on the hand: the guard's PP7 lies on the first-person PP7
     (fit error under a tenth) and the hand closes round its grip (the grip's
     middle inside the hand's box, across and along);
  h. the grip fit gevr_remote_arms.c places the frame with is first person's
     default (vr_settings_defaults.c), for GoldenEye's look and Bean's.
  i. the PP7 hand keeps every list first person shows with the hand (gun.c
     sub_GAME_7F05E978: switches 8-13 and 35): Bean draws its hand on switch
     35's list, and without it the floating Bean grip hand was gone.
  k. every outfit's sleeve closed all round: the watch laser's sleeves are
     open shells (first person modelled only the side it sees, cut along one
     plane: the outline round each cross-section leaves a gap of over 90
     degrees), so from anywhere else half the sleeve was missing (#423); with
     itself mirrored across its measured cut (gevr_remote_arms.c draws both)
     no gap round any cross-section is wider than 30 degrees;
  j. every hand the right way round on the PP7's: the first-person hands share
     their skin textures (the back of the hand 0x705, the palm side 0x702, the
     knuckles' 0x706), and each of those surfaces faces the way the PP7's does
     (within 45 degrees). The pointing hand lay half a turn round its wrist,
     palm where the PP7 has its back (0x705 at -0.6), a lump on screen.

Needs the USA ROM (GEVR_GE_ROM, or the main checkout's).
"""
import re
import sys
from pathlib import Path

import numpy as np

from test_split_playtest import find_rom

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools'))
import gevr_model_probe as probe  # noqa: E402
import gevr_remote_hands as rh  # noqa: E402

failed = []


def check(label, ok, detail=''):
    print(('PASS ' if ok else 'FAIL ') + label + (f' ({detail})' if detail else ''), flush=True)
    if not ok:
        failed.append(label)


def moved(h, p):
    return (h['s'] * (h['R'] @ np.asarray(p, float).T)).T + h['t']


def surface_dir(m, want, ck, h, mirror, tex):
    """The unit mean outward normal of one skin texture's surface, fitted"""
    parts = {p['node'] for p in m['parts'] if want(p)}
    V = m['verts']
    n = np.zeros(3)
    for t in m['tris']:
        if t['node'] in parts and t['tex'] == tex:
            p = moved(h, [rh.coords(m, V[i], ck) for i in t['v']])
            n += np.cross(p[1] - p[0], p[2] - p[0]) * (-1.0 if mirror else 1.0)
    size = np.linalg.norm(n)
    return n / size if size > 0 else None


# the bodies whose forearms the sleeve is held to: Bond in each outfit, a guard, Jaws
FOREARM_BODIES = ('CdjbondZ', 'CsuitbondZ', 'CboilerbondZ', 'CsnowbondZ', 'CtimberbondZ', 'CgreyguardZ', 'CjawsZ')


def forearms(rom, name):
    """a body's forearms against its hands (right, left): each arm's elbow to wrist
    joint, over its hand's reach (the farthest vertex on the wrist joint's matrix,
    as gevr_remote_arms.c raRigHandUnit sizes the floating hands)"""
    m = rh.load(rom, name)
    groups = {g['node']: g for g in m['groups']}
    children = {}
    for g in m['groups']:
        children.setdefault(g['parent'], []).append(g)

    def depth(g):
        n = 0
        while g['parent'] is not None:
            g = groups[g['parent']]
            n += 1
        return n

    def height(g):
        y = 0.0
        while g is not None:
            y += g['origin'][1]
            g = groups.get(g['parent'])
        return y
    # the hands: the joints at the end of a chain of three under the torso (the
    # legs' chains hang below the hips, the head is one under the torso)
    leaves = [g for g in m['groups'] if g['node'] not in {c['parent'] for c in m['groups']}]
    hands = sorted((g for g in leaves if depth(g) == 4 and height(g) > 0), key=lambda g: g['origin'][0] * -1)
    out = []
    for g in hands:
        nodes = {p['node'] for p in m['parts'] if groups[p['group']]['mtx'] == g['mtx']}
        reach = max(float(np.linalg.norm(v['local'])) for v in m['verts'] if v['node'] in nodes)
        out.append(float(np.linalg.norm(g['origin'])) / reach)
    return tuple(out)


def section_outline(T, ax, c, at, n):
    """where the triangles T cross the plane at distance at along ax from c, as 2D
    points (across the cut n, along it)"""
    w = np.cross(ax, n)
    pts = []
    for t in T:
        a = (t - c) @ ax - at
        q = []
        for i in range(3):
            j = (i + 1) % 3
            if (a[i] > 0) != (a[j] > 0):
                q.append(t[i] + a[i] / (a[i] - a[j]) * (t[j] - t[i]))
        if len(q) == 2:
            for f in np.linspace(0, 1, 6):
                p = q[0] + f * (q[1] - q[0]) - c
                pts.append((p @ n, p @ w))
    return np.array(pts)


def widest_gap(Q):
    """the widest angle round the outline's middle with no outline in it, degrees"""
    mid = Q.mean(0)
    a = np.sort(np.degrees(np.arctan2(Q[:, 1] - mid[1], Q[:, 0] - mid[0])))
    return float(np.diff(np.r_[a, a[0] + 360]).max())


def sleeve_gaps(m, sw, seam):
    """a sleeve's widest gap round each cross-section from end to end, on its own and
    with itself mirrored across its cut"""
    V = m['verts']
    n, dd = np.asarray(seam['n'], float), seam['d']
    nodes = {p['node'] for p in m['parts'] if p['switch'] == sw}
    T = np.array([[V[i]['pos'] for i in t['v']] for t in m['tris'] if t['node'] in nodes], float)
    M = T - 2 * ((T @ n - dd)[..., None] * n)
    P = T.reshape(-1, 3)
    c = P.mean(0)
    ax = np.linalg.svd(P - c)[2][0]
    ax = ax - (ax @ n) * n        # the cut runs along the sleeve
    ax /= np.linalg.norm(ax)
    along = (P - c) @ ax
    own, both = [], []
    for f in np.linspace(0.05, 0.95, 10):
        at = along.min() + f * np.ptp(along)
        q = section_outline(T, ax, c, at, n)
        own.append(widest_gap(q))
        both.append(widest_gap(np.r_[q, section_outline(M, ax, c, at, n)]))
    return own, both


def main():
    rom_path = find_rom()
    if not rom_path:
        print('FAIL: needs the ROM (GEVR_GE_ROM)')
        return 1
    rom = probe.load_rom(str(rom_path))
    d = rh.derive(rom)

    # a
    have = rh.parse((ROOT / 'port/src/gevr_remote_hands_data.h').read_text(encoding='utf-8'))
    want = rh.parse(rh.render(d))
    worst = max((abs(x - y) / max(1.0, abs(y)) for x, y in zip(have, want)), default=1.0)
    check('a. the header is what the ROM gives', len(have) == len(want) and worst <= 2e-3,
          f'{len(have)} numbers, worst difference {worst:.2g}')

    axis, wrist = d['sleeve']['axis'], d['sleeve']['wrist']
    radius, length = d['sleeve']['radius'], d['sleeve']['length']
    ppk = rh.load(rom, 'GwppkZ')
    skin = rh.tris_of(ppk, rh.HANDS[0][2], 'model').reshape(-1, 3)
    pr = (skin - wrist) @ axis
    joint = wrist + axis * float(np.percentile(pr, 98))

    ref_dir = {t: surface_dir(ppk, rh.HANDS[0][2], 'model', d['hands']['PPK'], False, t) for t in (0x702, 0x705, 0x706)}
    for key, model, want_part, ck, mirror, scaled in rh.HANDS:
        h, m = d['hands'][key], rh.load(rom, model)
        # b
        det = np.linalg.det(h['R'])
        check(f'b. {key}: on the PP7 hand, a {"left" if mirror else "right"} hand',
              h['err'] < 0.35 and (det < 0) == mirror, f'fit error {h["err"]:.3f}, det {det:+.2f}')
        if key == 'SLEEVEARM':
            continue
        # c
        p = moved(h, rh.tris_of(m, want_part, ck).reshape(-1, 3))
        reach = float(np.linalg.norm(p - joint, axis=1).max())
        check(f'c. {key}: the PP7 hand\'s size', abs(reach / d['reach'] - 1) <= 0.02,
              f'reach {reach:.0f}, the PP7 hand {d["reach"]:.0f}')
        # j
        facing = {}
        for tex in (0x702, 0x705, 0x706):
            mine = surface_dir(m, want_part, ck, h, mirror, tex)
            facing[tex] = float(np.dot(mine, ref_dir[tex])) if mine is not None else -1.0
        check(f'j. {key}: the right way round on the PP7 hand', all(c >= 0.7 for c in facing.values()),
              ', '.join(f'0x{t:x} {c:+.2f}' for t, c in facing.items()))
        # d, f
        V = m['verts']
        hidden = set(h['hide'])
        ends, out = [], []
        for part in m['parts']:
            if not rh.DRAWN[key](part):
                continue
            if part['numvtx'] in hidden:
                same = [q for q in m['parts'] if q['numvtx'] == part['numvtx']]
                check(f'f. {key}: the hidden list ({part["numvtx"]} vertices) is the only one that size',
                      len(same) == 1, f'{len(same)} lists')
                continue
            tris = [t for t in m['tris'] if t['node'] == part['node']
                    and not (key == 'POINT' and t['tex'] in rh.WATCH_FILTERED)]
            if not tris:
                continue
            q = moved(h, [rh.coords(m, V[i], ck) for t in tris for i in t['v']])
            a = (q - wrist) @ axis
            r = np.linalg.norm((q - wrist) - np.outer(a, axis), axis=1)
            ends.append(float(a.max()))
            if ((a > 0) & (r > radius)).any():
                out.append(part['node'])
        hand_end = max(ends)
        start = h['start']
        end = start + length    # drawn whole from where the hand ends (gevr_remote_arms.c raPrepareSleeve)
        check(f'd. {key}: nothing sticks out of the sleeve', not out, f'lists {out}')
        check(f'd. {key}: the sleeve starts where the hand ends (no gap)', start <= min(0.0, hand_end),
              f'sleeve from {start:.0f}, the hand to {hand_end:.0f}')
        check(f'd. {key}: the forearm ends inside the sleeve', hand_end < end,
              f'to {hand_end:.0f}, the sleeve to {end:.0f}')

    # e: the code draws it whole, and whole is a forearm
    ra = (ROOT / 'port/src/gevr_remote_arms.c').read_text(encoding='utf-8')
    prep = ra[ra.index('static int raPrepareSleeve('):]
    prep = prep[:prep.index('\n}\n')]
    check('e. the floating hands draw the sleeve at its whole length',
          re.search(r'gevrRemoteArmsSleeveSquash\([^;]*s_raSleeveStart\[fitIndex\] \+ RA_SLEEVE_LENGTH', prep)
          is not None and 'RA_SLEEVE_END' not in ra)
    ratios = {}
    for body in FOREARM_BODIES:
        ratios[body] = forearms(rom, body)
    mine = length / d['reach']
    lo = min(r for pair in ratios.values() for r in pair)
    hi = max(r for pair in ratios.values() for r in pair)
    check('e. the sleeve is as long as a forearm', 0.85 * lo <= mine <= 1.15 * hi,
          f'{mine:.2f} hands long, the bodies\' forearms '
          + ', '.join(f'{b} {r[0]:.2f}/{r[1]:.2f}' for b, r in ratios.items()))

    # k
    wl = rh.load(rom, 'GwatchlaserZ')
    for sw, seam in zip(rh.SLEEVE_SWITCHES, d['seams']):
        own, both = sleeve_gaps(wl, sw, seam)
        check(f'k. sleeve {sw}: open on its own (the cartridge\'s half shell)', min(own) > 90,
              f'gaps {min(own):.0f}..{max(own):.0f} degrees')
        check(f'k. sleeve {sw}: closed all round with its mirror image', max(both) <= 30,
              f'gaps {min(both):.0f}..{max(both):.0f} degrees')

    # g
    g = d['gun']
    check('g. the guard\'s PP7 lies on the first-person PP7', g['err'] < 0.1, f'fit error {g["err"]:.3f}')
    gun = moved(g, rh.tris_of(rh.load(rom, 'PchrwppkZ'), lambda p: True, 'model', skin=False).reshape(-1, 3))
    # the grip: the gun's lowest part (first person's -Y, down), its middle
    low = gun[:, 1] <= np.percentile(gun[:, 1], 15)
    mid = gun[low].mean(0)
    hand = moved(d['hands']['PPK'], skin)
    lo, hi = hand.min(0), hand.max(0)
    inside = [lo[k] <= mid[k] <= hi[k] for k in range(3)]
    check('g. the hand closes round the gun\'s grip', all(inside),
          f'grip at {np.round(mid).tolist()}, the hand {np.round(lo).tolist()}..{np.round(hi).tolist()}')

    # h
    src = (ROOT / 'port/vr/vr_settings_defaults.c').read_text(encoding='utf-8')
    ge = [float(re.search(r'float VrGunOff%s = (-?[\d.]+)f;' % a, src).group(1)) for a in 'XYZ']
    per = re.search(r'\[4\] = \{ (-?[\d.]+)f, (-?[\d.]+)f, (-?[\d.]+)f \}',
                    src[src.index('float VrGunOffPer['):].split('[1] = {', 1)[1])
    bean = [float(x) for x in per.groups()]
    fit = re.search(r's_raGripFit\[2\]\[3\] = \{ \{ ([^}]*) \}, \{ ([^}]*) \} \};', ra)
    mine = [[float(x.strip().rstrip('f')) for x in grp.split(',')] for grp in fit.groups()]
    check('h. the frame\'s grip fit is first person\'s default', mine == [ge, bean], f'{mine} against {[ge, bean]}')

    # i
    gun = (ROOT / 'src/game/gun.c').read_text(encoding='utf-8')
    body = gun[gun.index('void sub_GAME_7F05E978('):]
    body = body[:body.index('\n}\n')]
    shown = sorted({int(x) for x in re.findall(r'Switches\[(\d+)\]', body)})
    node = ra[ra.index('static s32 raPpkHandNode('):]
    node = node[:node.index('\n}\n')]
    rng = re.search(r's = (\d+); s <= (\d+)', node)
    kept = sorted(set(range(int(rng.group(1)), int(rng.group(2)) + 1)) | {int(x) for x in re.findall(r'Switches\[(\d+)\]', node)})
    check("i. the PP7 hand keeps the lists first person shows with it", kept == shown and shown,
          f'kept {kept}, first person {shown}')

    print('PASS' if not failed else f'FAIL: {len(failed)} check(s)')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
