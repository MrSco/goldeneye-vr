"""A player's photos (port/src/gevr_photo.c, docs/in-game-launcher.md step 6b):
photo_native.c runs the module on its own.

  decoding: a phone's JPEG comes out upright for each of EXIF's eight
     orientations (PIL's exif_transpose is the reference; stb_image alone
     ignores them), a PNG as it is, a big picture scaled to 1024 on its long side;
  a. the line-up: centred on the short side, the crop's pixels, the edges
     held, zoom;
  b-d. the seat's file: a front saved as the left half, read back, the side
     beside it, one cleared, both cleared removes the file.
"""
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image, ImageOps

ROOT = Path(__file__).resolve().parents[2]


def main():
    compiler = shutil.which('gcc') or 'gcc'
    failed = []

    def check(name, ok, detail=''):
        print(('PASS ' if ok else 'FAIL ') + name + (f' ({detail})' if detail else ''), flush=True)
        if not ok:
            failed.append(name)

    with tempfile.TemporaryDirectory(prefix='gevr-photo-') as tmp:
        tmp = Path(tmp)
        exe = tmp / 'photo_native.exe'
        args = [compiler, '-std=c11', '-O1', '-g', '-DPLATFORM_64BIT=1', '-D_LANGUAGE_C=1',
                '-I' + str(ROOT / 'port/include'), '-I' + str(ROOT / 'include'), '-I' + str(ROOT / 'port/src'),
                str(ROOT / 'port/tests/photo_native.c'), '-lz', '-lm', '-o', str(exe)]
        result = subprocess.run(args, capture_output=True, text=True)
        if result.returncode:
            print('FAIL: build\n' + result.stderr[-4000:])
            return 1

        # a picture with a mark in each corner, so a turn or a mirror shows
        base = Image.new('RGB', (300, 200), (90, 90, 90))
        for (x, y), colour in (((0, 0), (255, 0, 0)), ((250, 0), (0, 255, 0)), ((0, 150), (0, 0, 255)),
                               ((250, 150), (255, 255, 0))):
            base.paste(colour, (x, y, x + 50, y + 50))
        for o in range(1, 9):
            src = tmp / f'o{o}.jpg'
            exif = Image.Exif()
            exif[0x0112] = o
            base.save(src, quality=95, exif=exif)
            out = tmp / f'o{o}.png'
            run = subprocess.run([str(exe), 'decode', str(src), str(out)], capture_output=True, text=True)
            want = ImageOps.exif_transpose(Image.open(src)).convert('RGB')
            got = Image.open(out).convert('RGB') if out.exists() else None
            ok = got is not None and got.size == want.size
            if ok:
                diff = sum(abs(a - b) for p, q in zip(got.get_flattened_data(), want.get_flattened_data()) for a, b in zip(p, q))
                ok = diff / (got.size[0] * got.size[1] * 3) < 4
            check(f'decoding: EXIF orientation {o} upright', ok, run.stdout.strip())

        png = tmp / 'plain.png'
        base.save(png)
        out = tmp / 'plain-out.png'
        subprocess.run([str(exe), 'decode', str(png), str(out)], capture_output=True)
        check('decoding: a PNG as it is', out.exists() and list(Image.open(out).convert('RGB').getdata()) == list(base.getdata()))

        big = tmp / 'big.png'
        Image.new('RGB', (3000, 2000), (10, 200, 30)).save(big)
        out = tmp / 'big-out.png'
        subprocess.run([str(exe), 'decode', str(big), str(out)], capture_output=True)
        size = Image.open(out).size if out.exists() else (0, 0)
        check('decoding: a big picture scaled to 1024 at most', 0 < max(size) <= 1024 and size[0] > size[1], f'{size}')

        bad = tmp / 'bad.jpg'
        bad.write_bytes(b'not a picture')
        run = subprocess.run([str(exe), 'decode', str(bad), str(tmp / 'bad.png')], capture_output=True, text=True)
        check('decoding: not a picture is refused', run.returncode != 0)

        seat = tmp / 'save'
        seat.mkdir()
        run = subprocess.run([str(exe), 'seat', str(seat)], capture_output=True, text=True)
        print(run.stdout.strip())
        check('the line-up and the seat file', run.returncode == 0)

    print('PASS' if not failed else f'FAIL: {", ".join(failed)}')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
