"""Unit tests for Discussion #409: Drop Weapon host rule, zero-duping ammo math,
1.5s self-pickup cooldown, PC/Gamepad defaults, and contextual Touch DROP layout."""
import math
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

from gevr_testcc import sanitize

ROOT = Path(__file__).resolve().parents[2]


def read(rel):
    return (ROOT / rel).read_text(encoding='utf-8', errors='replace')


def body(text, start, end):
    i = text.index(start)
    return text[i:text.index(end, i)]


def kb_rows(block):
    return [(ck, [k for k in (a, b) if k != '0']) for ck, a, b in
            re.findall(r'\{\s*(CK_\w+),\s*(\w+),\s*(\w+)\s*\}', block)]


def pad_rows(block):
    return re.findall(r'\{\s*(CK_\w+),\s*([\w ]+?)\s*,?\s*\}', block)


def main():
    # 1. Compile and execute native C unit tests (ammo conservation, filters, cooldown, touch helper)
    cc = shutil.which('gcc') or 'cc'
    with tempfile.TemporaryDirectory(prefix='gevr-weapon-drop-') as tmp:
        exe = Path(tmp) / ('weapon_drop_native.exe' if sys.platform == 'win32' else 'weapon_drop_native')
        cmd = [
            cc, '-std=c11', '-O1', '-Wall', '-Wextra',
            *sanitize('-fsanitize=address,undefined'),
            '-I', str(ROOT / 'port/include'),
            '-I', str(ROOT / 'port/src/net'),
            str(ROOT / 'port/tests/weapon_drop_native.c'),
            '-o', str(exe),
        ]
        res = subprocess.run(cmd, capture_output=True, text=True)
        if res.returncode != 0:
            raise RuntimeError(f'Compile failed:\n{res.stderr}')
        run = subprocess.run([str(exe)], capture_output=True, text=True)
        print(run.stdout, end='')
        if run.returncode != 0:
            raise RuntimeError(f'Native test failed:\n{run.stderr}')

    # 2. Verify CK_DROP_WEAPON default bindings (G on KBM, R3 on Gamepad) with zero collisions
    inputc = read('port/src/input.c')
    defaults = body(inputc, 'void inputSetDefaultKeyBinds(s32 cidx, s32 n64mode)', 'static const u32 n64kbbinds')
    flat = body(defaults, '#if defined(GEVR_PC) || defined(GEVR_MOBILE)', '#else')
    kb = kb_rows(body(flat, 'pckbbinds', 'pcjoybinds'))
    pad = pad_rows(body(flat, 'pcjoybinds', '};'))
    drop_kb = [k for ck, ks in kb if ck == 'CK_DROP_WEAPON' for k in ks]
    drop_pad = [b for ck, b in pad if ck == 'CK_DROP_WEAPON']
    assert drop_kb == ['SDL_SCANCODE_G'], f'expected G for CK_DROP_WEAPON, got {drop_kb}'
    assert drop_pad == ['SDL_CONTROLLER_BUTTON_RIGHTSTICK'], f'expected R3 for CK_DROP_WEAPON, got {drop_pad}'
    others_kb = {k: ck for ck, ks in kb if ck != 'CK_DROP_WEAPON' for k in ks}
    others_pad = {b: ck for ck, b in pad if ck != 'CK_DROP_WEAPON'}
    assert 'SDL_SCANCODE_G' not in others_kb, f'G collides with {others_kb["SDL_SCANCODE_G"]}'
    assert 'SDL_CONTROLLER_BUTTON_RIGHTSTICK' not in others_pad, f'R3 collides with {others_pad["SDL_CONTROLLER_BUTTON_RIGHTSTICK"]}'
    print('PASS: CK_DROP_WEAPON defaults (G on KBM, R3 on Gamepad) with zero collisions')

    # 2b. The Co-op sheet (gevr_online.c ONLINE_COOP) shows the host's rules where it shows the
    # others: online, not on This Screen (couch). Drop Weapon is gated as Faces and Who Can Join are.
    online = read('src/game/gevr_online.c')
    coop = body(online, 'case ONLINE_COOP:', 'case ONLINE_HOSTING:')
    gated = body(coop, 'if (!here)\n', '}')
    for row in ('ROW_WHO', 'ROW_VRONLY', 'ROW_HANDONLY', 'ROW_SPECTATORS', 'ROW_FACES', 'ROW_DROP_WEAPON'):
        line = next(l for l in coop.splitlines() if 'add(rows, &n, %s,' % row in l)
        assert 'if (!here)' in line or line in gated, f'Co-op sheet: {row} shows on This Screen: {line.strip()}'
    order = [r for r in re.findall(r'add\(rows, &n, (ROW_\w+),', coop)]
    assert order.index('ROW_FACES') < order.index('ROW_DROP_WEAPON') < order.index('ROW_CANCEL'), order
    print('PASS: Co-op sheet: Drop Weapon is a host rule like Faces (online only), Cancel last')

    # 3. Verify Touch DROP button exists and clears every other button & editor bar across all aspect ratios
    touch = read('port/flat/window/flat_touch.cpp')
    buttons = [(n, float(x), float(y), float(r)) for n, x, y, r in
               re.findall(r'\{\s*"(\w+)",\s*TOUCH_\w+,\s*([\d.]+)f,\s*([\d.]+)f,\s*([\d.]+)f,',
                          body(touch, 'kButtons[] = {', '};'))]
    slop = float(re.search(r'kHitSlop = ([\d.]+)f', touch).group(1))
    stick = float(re.search(r'kStickRegionFrac = ([\d.]+)f', touch).group(1))
    bar = re.search(r'bw = ([\d.]+)f \* s_ptPx, bh = ([\d.]+)f \* s_ptPx, gap = ([\d.]+)f \* s_ptPx', touch)
    bw, gap = float(bar.group(1)), float(bar.group(3))
    names = [b[0] for b in buttons]
    assert 'DROP' in names, f'DROP missing from kButtons: {names}'
    d = buttons[names.index('DROP')]
    fire = buttons[names.index('FIRE')]
    spots = [b for b in buttons if b[0] != 'DROP'] + [('FIRE_L', 1.0 - fire[1], fire[2], fire[3])]
    for label, aspect in (('phone 19.5:9', 19.5 / 9), ('16:9', 16 / 9), ('tablet 4:3', 4 / 3), ('21:9', 21 / 9)):
        h = 390.0
        w = h * aspect
        for o in spots:
            dist = math.hypot((d[1] - o[1]) * w, (d[2] - o[2]) * h)
            assert dist > (d[3] + o[3]) * slop, f'DROP overlaps {o[0]} on {label}: {dist:.1f} pt'
        assert d[3] * slop <= d[1] * w <= w - d[3] and d[3] <= d[2] * h <= h - d[3], f'DROP off screen on {label}'
        bar_l, bar_r = (w - (3 * bw + 2 * gap)) / 2, (w + (3 * bw + 2 * gap)) / 2
        near_x = max(bar_l - d[1] * w, 0, d[1] * w - bar_r)
        near_y = max(d[2] * h - 80.0, 0)
        assert math.hypot(near_x, near_y) > d[3] * slop, f'DROP overlaps layout editor bar on {label}'
    assert d[1] - d[3] * slop / (390 * 4 / 3) > stick, 'DROP enters move stick region'
    print('PASS: Touch DROP layout clears all buttons and editor bar on phone, 16:9, tablet & 21:9')


if __name__ == '__main__':
    main()
