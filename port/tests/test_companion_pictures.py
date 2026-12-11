"""The Apple Watch's pictures and fonts from the game (owner 2026-12-08: "use
the multiplayer arena photos, the multiplayer character portraits, the
multiplayer radar, and the crosshair, and the game's own font, as an option";
the font "whatever version the player has enabled at the time"). The watch asks
as it asks for a model (GEVR_COMP_CMD_MODEL, its arg the kind: 1 a picture, 2 a
font, 3 a portrait); the game draws each as its own screens do and the renderer
captures it (gevr_companion_game.c companionOtherDraw, gfx_pc.cpp), the HD
pack's or XBLA's pictures in place of the N64's; a font's letters are traced
into a TrueType font (gevr_companion.c compFontBuild).

The hidden, muted PC game in Dam three times: the N64's art, the HD pack
(GEVR_HD_PACK) and Bean (GEVR_BEAN_FILES). Each ask as the watch asks (again
after 3 s until it comes):

1. Every answer comes, under its own kind (GevrCompanionModel.reserved): an
   older game's answer to an item would never pass for a picture.
2. The pictures put back together as the watch does (GamePicture): the
   crosshair and the radar's disc (its alpha the disc: a hole round it), the
   arena photos of Dam and Surface (Surface is not in the map grid's twelve:
   front.c frontStageSelectPhoto's whole table), the portraits of Bond and
   the "?" in four parts. The HD pack's crosshair, disc and photos are bigger
   than the N64's, and its portraits still fit one answer (GEVR_COMP_MODEL_MAX);
   Bean's Dam photo is XBLA's, not the N64's.
3. The fonts load as TrueType (FreeType, through PIL) with ink for every
   letter, digit and the common stops (the N64's Bank Gothic draws nothing for
   / = _ ` ~, nor does the font then), a width for the space; the square corners of E, F, L,
   T, H and D are ink (a traced loop once lost the corner it began at, cutting
   a slant across every letter), O and 0 have their holes, the % its slash
   through its middle (the N64's one-texel strokes, cut at half cover, were
   lost: a degree sign over a small o), and the HD pack's
   letters are another font than the N64's (its own hash in the name).

Needs a PC build, the ROM, GEVR_HD_PACK and GEVR_BEAN_FILES (tools/gevr_run_tests.py
gives them all).
"""
import io
import os
import struct
import sys
import tempfile
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFont

from companion_rig import CMD_MODEL, MODE_SOLO, Rig
from test_companion_icon_packs import link, unlink
from test_split_playtest import find_build, find_rom

PICTURE, FONT, PORTRAIT = 1, 2, 3
DAM, SURFACE = 33, 36
ASKS = [(PICTURE, 0x00, 'crosshair'), (PICTURE, 0x01, 'radar'), (PICTURE, 0x80 | DAM, 'arena-dam'),
        (PICTURE, 0x80 | SURFACE, 'arena-surface'), (PORTRAIT, 0, 'portrait-bond'),
        (PORTRAIT, 0xFF, 'portrait-random'), (FONT, 0, 'font-title'), (FONT, 1, 'font-text')]
# the letters a font must draw (the N64's Bank Gothic has nothing for / = _ ` ~: blank there too)
NEEDED = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789.,:!?-()'
SCRIPT = '5000 pad start 100\n6500 pad start 100\n180000 quit\n'


def picture(data):
    """the textures, and the rectangles put back together where they were drawn (GamePicture.swift)"""
    ntex, ngroups = data[2], data[3]
    cx, cy = struct.unpack_from('<2f', data, 4)
    radius = struct.unpack_from('<f', data, 16)[0]
    at, textures = 20, []
    for _ in range(ntex):
        w, h, flags = data[at], data[at + 1], data[at + 2]
        at += 4
        px = struct.unpack_from(f'<{w * h}H', data, at)
        at += w * h * 2
        im = Image.new('RGBA', (w, h))
        if flags & 16:
            im.putdata([((p >> 12) * 17, (p >> 8 & 15) * 17, (p >> 4 & 15) * 17, (p & 15) * 17) for p in px])
        else:
            im.putdata([((p >> 11) * 255 // 31, (p >> 6 & 31) * 255 // 31, (p >> 1 & 31) * 255 // 31, 255 * (p & 1))
                        for p in px])
        textures.append(im)
    rects = []
    for _ in range(ngroups):
        tex, count = data[at], struct.unpack_from('<H', data, at + 2)[0]
        at += 4
        verts = []
        for i in range(count):
            q = struct.unpack_from('<5h', data, at)
            at += 14
            verts.append((cx + q[0] / 32767 * radius, cy + q[1] / 32767 * radius, q[3] / 512, q[4] / 512))
        for i in range(0, len(verts) - 5, 6):
            vs, p = verts[i:i + 6], textures[tex]
            xs, ys = [v[0] for v in vs], [v[1] for v in vs]
            top = max(ys)
            box = tuple(round(min(max(f, 0), 1) * n) for f, n in (
                (min(v[2] for v in vs), p.width), (min(v[3] for v in vs), p.height),
                (max(v[2] for v in vs), p.width), (max(v[3] for v in vs), p.height)))
            crop = p.crop(box)
            mean = lambda l: sum(l) / max(1, len(l))
            if mean([v[3] for v in vs if v[1] == top]) > mean([v[3] for v in vs if v[1] != top]):
                crop = crop.transpose(Image.FLIP_TOP_BOTTOM)
            rects.append((min(xs), max(xs), min(ys), top, crop))
    if at != len(data) or not rects:
        return textures, None
    sx = max(r[4].width / max(1e-6, r[1] - r[0]) for r in rects)
    sy = max(r[4].height / max(1e-6, r[3] - r[2]) for r in rects)
    x0, y1 = min(r[0] for r in rects), max(r[3] for r in rects)
    canvas = Image.new('RGBA', (max(1, round((max(r[1] for r in rects) - x0) * sx)),
                                max(1, round((y1 - min(r[2] for r in rects)) * sy))))
    for a, b, c, d, crop in rects:
        canvas.paste(crop.resize((max(1, round((b - a) * sx)), max(1, round((d - c) * sy))), Image.NEAREST),
                     (round((a - x0) * sx), round((y1 - d) * sy)))
    return textures, canvas


def corner_ink(font, ch):
    """the share of a letter's top-left corner (a tenth of its ink's box) drawn in ink"""
    im = Image.new('L', (200, 200))
    ImageDraw.Draw(im).text((20, 20), ch, font=font, fill=255)
    box = im.getbbox()
    if box is None:
        return 0.0
    w, h = max(1, (box[2] - box[0]) // 10), max(1, (box[3] - box[1]) // 10)
    corner = im.crop((box[0], box[1], box[0] + w, box[1] + h))
    return sum(1 for v in corner.get_flattened_data() if v >= 128) / (w * h)


def middle_ink(font, ch):
    """the share of the middle fifth of a letter's ink box (both ways) drawn in ink"""
    im = Image.new('L', (200, 200))
    ImageDraw.Draw(im).text((20, 20), ch, font=font, fill=255)
    box = im.getbbox()
    if box is None:
        return 0.0
    w, h = box[2] - box[0], box[3] - box[1]
    mid = im.crop((box[0] + w * 2 // 5, box[1] + h * 2 // 5, box[0] + w * 3 // 5, box[1] + h * 3 // 5))
    return sum(1 for v in mid.get_flattened_data() if v >= 128) / max(1, mid.width * mid.height)


def holes(font, ch):
    """the letter's enclosed blank regions (its counters), drawn big"""
    im = Image.new('L', (220, 220))
    ImageDraw.Draw(im).text((30, 30), ch, font=font, fill=255)
    im = im.point(lambda v: 255 if v >= 128 else 0)
    ImageDraw.floodfill(im, (0, 0), 255)   # the outside joins the ink: what stays black is inside
    count, px, (w, h) = 0, im.load(), im.size
    for y in range(h):
        for x in range(w):
            if px[x, y] == 0:
                count += 1
                ImageDraw.floodfill(im, (x, y), 255)
                px = im.load()
    return count


def run(name, ini, links, build, rom):
    folder = Path(tempfile.mkdtemp(prefix=f'gevr-pics-{name}-'))
    made, got = [], {}
    try:
        for target, at in links:
            link(target, folder / at)
            made.append(folder / at)
        rig = Rig(build, rom, folder, SCRIPT, '[VR]\nFrameRate=60\nWatchCompanion=1\n' + ini,
                  args=['--no-launcher', '--boot-stage', str(DAM)])
        try:
            if rig.wait_for(lambda s: s['mode'] == MODE_SOLO, 60) is None:
                rig.fail(f'{name}: never in the mission ({rig.modes()})')
            for kind, ident, what in ASKS:
                key, data = kind << 8 | ident, None
                for _ in range(6):   # as the watch: again after 3 s if it never came
                    rig.send(CMD_MODEL, kind, ident)
                    data = rig.model(key, 3)
                    if data is not None:
                        break
                if data is None:
                    rig.fail(f'{name}: the {what} never came under kind {kind} (ask {kind}, {ident:#x})')
                got[what] = data
            for kind, ident, what in ASKS:
                data = got[what]
                if kind == FONT:
                    try:
                        font = ImageFont.truetype(io.BytesIO(data), 96)
                    except OSError as e:
                        rig.fail(f'{name}: the {what} is no TrueType font ({e}), {len(data)} bytes')
                    blank = [c for c in NEEDED if font.getmask(c).getbbox() is None]
                    if blank:
                        rig.fail(f'{name}: the {what} has no letters for {"".join(blank)}')
                    if font.getlength(' ') <= 0 or font.getlength('H H') <= 2 * font.getlength('H'):
                        rig.fail(f'{name}: the {what} has no width for its space')
                    thin = {c: corner_ink(font, c) for c in 'EFLTHD'}
                    if min(thin.values()) < 0.15:   # the N64's 8-row letters round theirs (0.27 up); a lost one is a slant, 0
                        rig.fail(f'{name}: the {what} has letters cut at their top-left corner: '
                                 f'{ {c: round(v, 2) for c, v in thin.items()} }')
                    counters = {c: holes(font, c) for c in 'O0'}
                    if any(v < 1 for v in counters.values()):
                        rig.fail(f'{name}: the {what} has filled counters: {counters}')
                    slash = middle_ink(font, '%')
                    if slash < 0.1:   # whole slashes 0.15 up; the lost one 0.02
                        rig.fail(f'{name}: the {what} lost the slash of its % (middle ink {slash:.2f})')
                    got[what] = (font.getname(), font)
                    print(f'{name}: {what} {len(data)} bytes, {font.getname()[0]}, corners '
                          f'{min(thin.values()):.2f}+, counters {counters}, % slash {slash:.2f}')
                    continue
                textures, image = picture(data)
                if image is None:
                    rig.fail(f'{name}: the {what} is no picture of rectangles ({len(textures)} textures)')
                biggest = max(max(t.size) for t in textures)
                got[what] = (textures, image, biggest)
                if what.startswith('portrait') and len(textures) != 4:
                    rig.fail(f'{name}: the {what} came in {len(textures)} parts, not the portrait\'s four')
                if what == 'radar':
                    a = image.getchannel('A')
                    w, h = image.size
                    if a.getpixel((w // 2, h // 2)) < 128 or a.getpixel((0, 0)) >= 128:
                        rig.fail(f'{name}: the radar disc\'s alpha is not a disc (centre '
                                 f'{a.getpixel((w // 2, h // 2))}, corner {a.getpixel((0, 0))})')
                if what.startswith('arena') and not 1.3 < image.width / image.height < 1.8:
                    rig.fail(f'{name}: the {what} is {image.width}x{image.height}, not the map grid\'s 68 x 44')
                print(f'{name}: {what} {len(data)} bytes, {len(textures)} textures up to {biggest}, '
                      f'{image.width}x{image.height}')
        finally:
            rig.close()
    finally:
        for at in made:
            unlink(at)
    return got


def main():
    build, rom = find_build(), find_rom()
    bean, hd = os.environ.get('GEVR_BEAN_FILES'), os.environ.get('GEVR_HD_PACK')
    if not build or not rom or not bean or not hd or not (Path(bean) / 'original').is_dir() \
            or not (Path(hd) / 'GOLDENEYE').is_dir():
        print('FAIL: needs a PC build, the ROM, the XBLA files and the HD pack '
              '(GEVR_PC_BUILD, GEVR_GE_ROM, GEVR_BEAN_FILES, GEVR_HD_PACK)')
        return 1
    n64 = run('n64', '', [], build, rom)
    hd_ = run('hd', 'ActiveTexturePack=ge007-hd\n', [(hd, Path('texture-packs') / 'ge007-hd')], build, rom)
    bean_ = run('bean', 'XblaVisualsMode=1\nActiveTexturePack=ge007-bean\n',
                [(bean, Path('texture-packs') / 'ge007-bean' / 'files')], build, rom)
    for what in ('crosshair', 'radar', 'arena-dam', 'arena-surface', 'portrait-bond'):
        if hd_[what][2] <= n64[what][2]:
            print(f'FAIL: the HD pack\'s {what} is no bigger than the N64\'s ({hd_[what][2]} against {n64[what][2]})')
            return 1
    if ImageChops.difference(bean_['arena-dam'][1].convert('RGB'), n64['arena-dam'][1].convert('RGB')).getbbox() is None:
        print('FAIL: Bean\'s Dam photo is the N64\'s, not XBLA\'s')
        return 1
    for what in ('font-title', 'font-text'):
        if hd_[what][0] == n64[what][0]:
            print(f'FAIL: the HD pack\'s {what} has the N64\'s name {n64[what][0]}: the watch would keep the old letters')
            return 1
    print('PASS')
    return 0


if __name__ == '__main__':
    sys.exit(main())
