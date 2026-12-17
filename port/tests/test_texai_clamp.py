"""tools/texai keeps a clamped picture's far edge out of its sides (owner report 2026-12-17: thin
lines down the HD + AI pack's Copy and Erase icons, their opposite edges wrapped in).

A picture's clamped axis (the dump's cms/cmt bit 1, test_texdump_wrap) must not reach round to
its far side anywhere in the pipeline; a wrapped one must:

  a. texai.bleed fills a transparent edge texel from its own side only when clamped;
  b. texai.up (bicubic, the alpha and the back-projection) pads a clamped edge with itself;
  c. comfy.native_input (what the upscaler is sent) pads the same way.

Pure Python on made-up texels: no ROM, build or ComfyUI.
"""
import os
import sys
import tempfile
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools' / 'texai'))
import comfy  # noqa: E402
import texai  # noqa: E402


def main():
    fails = 0

    def check(name, ok, detail):
        nonlocal fails
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {detail}")
        fails += 0 if ok else 1

    # white opaque left column, black opaque middle, the right column transparent
    rgb = np.zeros((3, 5, 3))
    alpha = np.zeros((3, 5))
    rgb[:, 0] = 255
    alpha[:, 0] = alpha[:, 2] = 255
    clamped = texai.bleed(rgb, alpha, (False, False))[0, 4, 0]
    wrapped = texai.bleed(rgb, alpha, (True, True))[0, 4, 0]
    check('a. bleed', clamped == 0 and wrapped == 255,
          f'right edge {clamped:.0f} clamped (its own side, black), {wrapped:.0f} wrapped (the far side, white)')

    lo = np.zeros((4, 4, 1))
    lo[:, 0] = 255
    c = texai.up(lo, 8, (False, False))[:, -1, 0].max()
    w = texai.up(lo, 8, (True, True))[:, -1, 0].max()
    check('b. up', c < 1 and w > 20, f'right edge {c:.1f} clamped, {w:.1f} wrapped')

    with tempfile.TemporaryDirectory() as d:
        px = np.zeros((4, 4, 4), np.uint8)
        px[:, 0] = (255, 255, 255, 255)
        px[:, 1:, 3] = 255
        Image.fromarray(px, 'RGBA').save(os.path.join(d, 't.png'))
        m = dict(flip=False, keyed=False, wrap=[False, False])
        c = np.asarray(comfy.native_input(d, 't', m))[:, comfy.PAD + 4, 0].max()   # the first texel past the right edge
        m['wrap'] = [True, True]
        w = np.asarray(comfy.native_input(d, 't', m))[:, comfy.PAD + 4, 0].max()
    check('c. native_input', c == 0 and w == 255, f'right pad {c} clamped, {w} wrapped')

    print('PASS' if not fails else 'FAIL')
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
