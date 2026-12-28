"""The gun barrel behind the file select and in the eye intro is one picture, not 299 (report #100: a stop of
0.97 s on a Quest 2 as the folders came back after a mission, with an HD pack; 0.27 s measured on a Quest 3).

The cartridge draws that 440 x 299 picture a line at a time, each line its own texture (title2.c
titleRenderFolderMenuBackgroundLines): 299 textures made in the one frame the screen appeared, each with its own
mipmaps when an HD pack has the lines, and packs do. The game now loads the picture whole, and the pack's
lines are put together as one (gfx_pc.cpp gevr_backdrop_import). Three hidden PC copies at once go through the
intro to the file select: no pack, a pack with every line, a pack that lacks lines 100 to 199. The pack is made
here, from the ROM's own lines: red down to line 149, green below.

  a. the intro and the file select make few textures (over 600 with a texture a line);
  b. no pack: the backdrop is the cartridge's, line for line, to the pixel's rounding;
  c. the pack: red and green change at line 150, and the lines a pack lacks are the cartridge's;
  d. tools/texai's dump (gevr_packdump, in the third copy) still writes each line the pack lacks by its own name.

Needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM).
"""
import re
import struct
import sys
import tempfile
import zlib
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_boot_straight import prepare, run, title_starts  # noqa: E402,F401
from test_house_holes import read_bmp  # noqa: E402
from test_split_playtest import find_build, find_rom  # noqa: E402

GUNBARREL = 0x002A4D50        # gevr_rom_manifest.c GEVR_SEG_GUNBARREL (NTSC-U)
W, H, TOP = 440, 299, 16      # the picture, and the screen's row its first line is on (of 330)
SPLIT = 150                   # the pack's lines: red above, green from here
LACKS = range(100, 200)       # the third copy's pack has none of these
STRIP = (6, 22)               # screen columns beside the folders, nothing but the backdrop in them
SCRIPT = title_starts(4) + ['12500 wait after menu=5 sched', '14500 shot files', '23000 quit']
MOST = 160                    # textures, for the whole run: each line its own made 299 for the intro and again here


def picture(rom):
    """the ROM's run-length picture (title.c rle_expand_8bit), a list of lines"""
    data = Path(rom).read_bytes()[GUNBARREL:]
    assert struct.unpack('>HH', data[:4]) == (W, H), 'not the retail ROM'
    out, at = bytearray(), 10
    while len(out) < W * H:
        out += bytes([data[at + 1]]) * data[at]
        at += 2
    return [bytes(out[W * y:W * (y + 1)]) for y in range(H)]


def crc(line):
    """a pack's name for a line (gfx_pc.cpp tp_rice, 8-bit, one row)"""
    c = 0
    for x in range(W - 4, -1, -4):
        e = struct.unpack('>I', line[x:x + 4])[0] ^ x
        c = (((c << 4) | (c >> 28)) + e) & 0xFFFFFFFF
    return (c + e) & 0xFFFFFFFF


def png(path, w, h, rgba):
    def chunk(kind, data):
        return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data))
    rows = b''.join(b'\0' + bytes(rgba) * w for _ in range(h))
    path.write_bytes(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 6, 0, 0, 0))
                     + chunk(b'IDAT', zlib.compress(rows)) + chunk(b'IEND', b''))


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print('FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)')
        return 1
    temp = Path(tempfile.mkdtemp(prefix='gevr-menu-backdrop-'))
    lines, failed = picture(rom), []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    def play(tag, lacks):
        folder = temp / tag
        ini = '[VR]\nFrameRate=60\nXblaVisualsMode=0\n'
        if lacks is not None:
            ini += 'ActiveTexturePack=backdrop\n'
            at = folder / 'texture-packs' / 'backdrop' / 'GOLDENEYE'
            at.mkdir(parents=True)
            for y in range(H):
                if y not in lacks:
                    png(at / f'GOLDENEYE#{crc(lines[y]):08X}#4#1_all.png', 2 * W, 2,
                        (255, 0, 64, 255) if y < SPLIT else (0, 255, 64, 255))
        files = {'goldeneye-vr.ini': ini, **({'gevr_packdump': ''} if lacks else {})}
        code, _ = run(build, rom, folder, '\n'.join(SCRIPT) + '\n', files)
        log = (folder / 'gevr.log').read_text(errors='replace')
        shot = folder / 'shots' / 'files.bmp'
        return code, log, read_bmp(shot) if shot.is_file() else None

    names = {'no pack': None, 'the pack': (), 'lines missing': LACKS}
    with ThreadPoolExecutor(3) as pool:
        runs = dict(zip(names, pool.map(lambda t: play(t.replace(' ', '-'), names[t]), names)))

    for tag, (code, log, shot) in runs.items():
        said = [(m.start(), int(m.group(1)), int(m.group(2)))
                for m in re.finditer(r'texcache: \d+ entries; last 5 s: (\d+) loads, \d+ evicted, (\d+) pack uploads', log)]
        opened = log.find('after menu=5 sched')
        check(f'{tag}: at the file select, its textures counted', code == 0 and shot and opened >= 0
              and any(at > opened for at, _, _ in said), f'exit {code}, {len(said)} counts')
        if not shot:
            continue
        made, packs = sum(n for _, n, _ in said), sum(n for _, _, n in said)
        check(f'a. {tag}: few textures made', made <= MOST, f'{made}, at most {MOST}')
        if names[tag] is not None:
            check(f'a. {tag}: the pack\'s lines went up as one picture', 1 <= packs <= 8, f'{packs} pack uploads')

        w, h, rows = shot
        scale = h / 330.0
        left = (w - W * scale) / 2
        cols = range(round(left + STRIP[0] * scale), round(left + STRIP[1] * scale))
        wrong = []
        for y in range(2, H - 2):
            if abs(y - SPLIT) < 2 or any(abs(y - e) < 2 for e in (LACKS[0], LACKS[-1])):
                continue
            row = rows[int((TOP + y + 0.5) * scale)]
            got = [sum(row[x][c] for x in cols) / len(cols) for c in range(3)]
            prim = 20 + 30 * y / 299
            if names[tag] is None or y in names[tag]:
                # the screen's column 0 is the picture's 27 (its offset, -80 / 1280 of the width)
                tex = [lines[y][min(W - 1, int((x + 0.5 - left) / scale) + 28)] for x in cols]
                want = [prim + (sum(tex) / len(tex) - prim) * 20 / 255] * 3
            else:
                want = [prim + (t - prim) * 20 / 255 for t in ((255, 0, 64) if y < SPLIT else (0, 255, 64))]
            if any(abs(a - b) > 2.5 for a, b in zip(got, want)):
                wrong.append((y, [round(v) for v in got], [round(v) for v in want]))
        check(f'{"b" if names[tag] is None else "c"}. {tag}: every line of the backdrop is as it should be', not wrong,
              f'{len(wrong)} wrong: {wrong[:4]}' if wrong else f'{H - 4} lines')
    index = temp / 'lines-missing' / 'texture-dump' / 'index.tsv'
    dumped = [line.split('\t')[:3] for line in index.read_text().splitlines()] if index.is_file() else []
    wide = {(n, h) for n, w, h in dumped if int(w) == W}
    want = {(f'GOLDENEYE#{crc(lines[y]):08X}#4#1_all.png', '1') for y in LACKS}
    check("d. the dump has the missing lines, each by its name", wide == want and all((index.parent / n).is_file() for n, _ in want),
          f'{len(wide & want)} of {len(want)}, {len(wide - want)} others')
    print('PASS: the backdrop is one picture' if not failed else f'FAIL: {len(failed)}; the copies are in {temp}')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
