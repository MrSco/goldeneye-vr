"""The watch's Controls page meshes and the 360 pad's lists, checked from the source.

src/game/gevr_touch.c draws the Touch pairs (port/src/gevr_touch_model_data.c) and, with a
gamepad connected, the Xbox 360 pad (port/src/gevr_pad360_model_data.c), and to a player on the
keyboard and mouse those (port/src/gevr_kbm_model_data.c): each lit per vertex
into one shared buffer of GEVR_TOUCH_MAXVERTS, through GoldenEye's 16-vertex loads. For every
mesh of the files:

  a. its vertices fit the buffer (gevrMeshLight writes them all; past it the draw is refused)
  b. every load holds at most 16 vertices, its triangles index inside it, its vertices inside
     the mesh, and the counts the mesh states (loads, streamed vertices, triangles) are its own
  c. every vertex's part is one the mesh has a pose for, and every part has vertices

And the pad's lists: every control the flat game's default pad binds put on a button
(port/src/input.c pcjoybinds) is either worded by gevrPadCkWord or one play never reads (the
menus' and a spectator's), so a new default bind cannot drop out of the page unseen.
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def meshes(path, parts):
    """[(name, verts [(.., part)], batch words, stated (nverts, nbatches, nstream, ntris))]"""
    text = path.read_text(encoding='utf-8')
    verts = {m.group(1): [tuple(int(x) for x in v.split(','))
                          for v in re.findall(r'\{\s*(-?\d+(?:,\s*-?\d+){9})\s*\}', m.group(2))]
             for m in re.finditer(r'static const GevrTouchVert (\w+)Verts\[\d+\] = \{(.*?)\n\};', text, re.S)}
    batches = {m.group(1): [int(x, 0) for x in re.findall(r'0x[0-9a-f]+|\d+', m.group(2))]
               for m in re.finditer(r'static const u16 (\w+)Batches\[\d+\] = \{(.*?)\n\};', text, re.S)}
    out = []
    for m in re.finditer(r'(\w+)Verts, (\w+)Batches, (\d+), (\d+), (\d+), (\d+)', text):
        out.append((m.group(1), verts[m.group(1)], batches[m.group(2)], tuple(int(m.group(i)) for i in range(3, 7)), parts))
    return out


def check_mesh(name, verts, words, stated, parts, maxverts, failures):
    nverts, nbatches, nstream, ntris = stated
    if len(verts) != nverts:
        failures.append(f'{name}: {len(verts)} vertices, states {nverts}')
    if nverts > maxverts:
        failures.append(f'{name}: {nverts} vertices, the buffer holds {maxverts}')
    loads = streamed = tris = i = 0
    while i < len(words):
        nv, nt = words[i], words[i + 1]
        idx, packed = words[i + 2:i + 2 + nv], words[i + 2 + nv:i + 2 + nv + nt]
        if not 1 <= nv <= 16:
            failures.append(f'{name}: load {loads} has {nv} vertices')
        if any(v >= nverts for v in idx):
            failures.append(f'{name}: load {loads} reads a vertex past the mesh')
        for t in packed:
            if max(t & 15, (t >> 4) & 15, (t >> 8) & 15) >= nv:
                failures.append(f'{name}: load {loads} has a triangle outside it')
                break
        loads, streamed, tris, i = loads + 1, streamed + nv, tris + nt, i + 2 + nv + nt
    if (loads, streamed, tris) != (nbatches, nstream, ntris):
        failures.append(f'{name}: {loads} loads, {streamed} streamed, {tris} triangles; states {nbatches}, {nstream}, {ntris}')
    used = {v[6] for v in verts}
    if max(used) >= parts:
        failures.append(f'{name}: a vertex of part {max(used)}, the mesh poses {parts}')
    if used != set(range(parts)):
        failures.append(f'{name}: parts without vertices: {sorted(set(range(parts)) - used)}')


def main():
    failures = []
    touch = (ROOT / 'src/game/gevr_touch.c').read_text(encoding='utf-8')
    maxverts = int(re.search(r'#define GEVR_TOUCH_MAXVERTS (\d+)', touch).group(1))
    header = (ROOT / 'port/include/gevr_pad360_model.h').read_text(encoding='utf-8')
    padparts = len(re.findall(r'^\s+GEVR_PAD_\w+,', header[header.index('enum {'):header.index('GEVR_PAD_PARTS')], re.M))
    found = meshes(ROOT / 'port/src/gevr_touch_model_data.c', 7) + meshes(ROOT / 'port/src/gevr_pad360_model_data.c', padparts)
    kbmheader = (ROOT / 'port/include/gevr_kbm_model.h').read_text(encoding='utf-8')
    kbmdata = (ROOT / 'port/src/gevr_kbm_model_data.c').read_text(encoding='utf-8')
    keys = int(re.search(r'GEVR_KBM_PARTS = GEVR_KBM_KEYS \+ (\d+)', kbmheader).group(1))
    codes = re.findall(r'^    \{ (?:SDL_SCANCODE_\w+|0), (?:SDL_SCANCODE_\w+|0) \},$', kbmdata, re.M)
    if len(codes) != keys:
        failures.append(f'the keyboard: {len(codes)} keys with scancodes, {keys} parts')
    found += meshes(ROOT / 'port/src/gevr_kbm_model_data.c', 4 + keys)
    if len(found) != 10:
        failures.append(f'{len(found)} meshes found, want 8 Touch sides, the pad and the keyboard and mouse')
    for name, verts, words, stated, parts in found:
        check_mesh(name, verts, words, stated, parts, maxverts, failures)

    # the pad's lists: the flat game's default pad binds, each worded or deliberately unread
    inp = (ROOT / 'port/src/input.c').read_text(encoding='utf-8')
    flat = inp[inp.index('#if defined(GEVR_PC) || defined(GEVR_MOBILE)'):]
    joy = flat[flat.index('pcjoybinds[][2] = {'):]
    joy = joy[:joy.index('};')]
    bound = set(re.findall(r'\{\s*(CK_\w+)\s*,', joy))
    fn = touch[touch.index('static s32 gevrPadCkWord('):]
    fn = fn[:fn.index('\n}\n')]
    worded = set(re.findall(r'case (CK_\w+):', fn))
    unread = {'CK_ACCEPT', 'CK_CANCEL'} | {c for c in bound if c.startswith('CK_SPEC_')}
    missing = sorted(bound - worded - unread)
    if missing:
        failures.append(f'default pad binds the 360 pad\'s lists never word: {missing}')

    if failures:
        print('FAIL: ' + '; '.join(failures))
        return 1
    print(f'PASS: {len(found)} controller meshes fit the {maxverts}-vertex buffer and 16-vertex loads, every part posed; '
          f'every default pad bind ({len(bound)}) is worded or unread in play')
    return 0


if __name__ == '__main__':
    sys.exit(main())
