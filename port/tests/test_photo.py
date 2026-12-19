"""A player's photos (port/src/gevr_photo.c, docs/in-game-launcher.md step 6b):
photo_native.c runs the module on its own.

  decoding: a phone's JPEG comes out upright for each of EXIF's eight
     orientations (PIL's exif_transpose is the reference; stb_image alone
     ignores them), a PNG as it is, a big picture scaled to 1024 on its long side;
  a. the line-up: centred on the short side, the crop's pixels, the edges
     held, zoom;
  b-d. the seat's file: a front saved as the left half, read back, the side
     beside it, one cleared, both cleared removes the file;
  e-j. GE32's line-up: Size (100 the picture's height, the side's 1.15, 4% a step,
     20 to 800), the points' fit (where, how big, turned; the eyes in either order;
     a side looking right mirrored), the cut turned and mirrored, the fit as text,
     Done keeping the picture and the fit beside the cut, Line up opening them
     again (a cut changed elsewhere opens as itself), a removal taking them, the
     live photos made again as the fit changes;
  k-r. the saved faces (owner, 2026-12-05): the old seat files (photos/player<N>.png)
     made faces once the settings are read (a cut some face has already is that face),
     the cut's path, a new face (a free place, a cut left in one taken last), one
     chosen (its photos and look on the seat), renamed, the look kept on it, deleted,
     all ten used.
"""
import re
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
                str(ROOT / 'port/tests/photo_native.c'), str(ROOT / 'port/src/gevr_fsreplace.c'), '-lz', '-lm', '-o', str(exe)]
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

        # a picture in a folder named in Japanese, its path in UTF-8 as the PC's picker hands it on
        # (Windows' fopen reads the ANSI code page: not found there)
        cjk = tmp / '写真 フォルダ'
        cjk.mkdir()
        base.save(cjk / '顔.png')
        listing = tmp / 'pick.txt'
        listing.write_bytes(str(cjk / '顔.png').encode('utf-8'))
        out = tmp / 'cjk-out.png'
        run = subprocess.run([str(exe), 'decodelist', str(listing), str(out)], capture_output=True, text=True)
        check('decoding: a picture in a folder named in Japanese (a UTF-8 path)', run.returncode == 0 and out.exists(),
              run.stdout.strip())

        bad = tmp / 'bad.jpg'
        bad.write_bytes(b'not a picture')
        run = subprocess.run([str(exe), 'decode', str(bad), str(tmp / 'bad.png')], capture_output=True, text=True)
        check('decoding: not a picture is refused', run.returncode != 0)

        # a JPEG's EXIF is the file's own numbers: an IFD0 offset at the top of 32 bits
        # (ifd + 2 wrapped to 0 or 1 and passed the segment's bound: a read 4 GB on, a crash)
        # or an entry count past the segment is read no further than the segment; the
        # picture still decodes (stb_image skips APP1)
        import io
        import struct
        plain = io.BytesIO()
        base.save(plain, 'JPEG', quality=90)
        plain = plain.getvalue()
        for name, order, ifd, count in (('ifd-fffffffe', 'II', 0xFFFFFFFE, 1), ('ifd-ffffffff', 'MM', 0xFFFFFFFF, 1),
                                        ('ifd-at-end', 'II', 8, 0xFFFF)):
            e = '<' if order == 'II' else '>'
            tiff = order.encode() + struct.pack(e + 'HI', 42, ifd) + struct.pack(e + 'H', count) + bytes(6)
            app1 = b'Exif\0\0' + tiff
            crafted = tmp / f'{name}.jpg'
            crafted.write_bytes(plain[:2] + b'\xff\xe1' + struct.pack('>H', len(app1) + 2) + app1 + plain[2:])
            run = subprocess.run([str(exe), 'decode', str(crafted), str(tmp / f'{name}.png')], capture_output=True, text=True)
            check(f'decoding: an EXIF {name} stays in its segment', run.returncode == 0 and 'decoded 300x200' in run.stdout,
                  f'exit {run.returncode} {run.stdout.strip()}')

        # a peer's packed photo (gevrPhotoOtherSet): a 256x128 JPEG with halves 1..3 is set;
        # anything else is refused from its header, before a decode (a huge one would
        # take the memory and the time first)
        def peer(name, img, fmt, halves, **kw):
            path = tmp / name
            img.save(path, fmt, **kw)
            run = subprocess.run([str(exe), 'peer', str(path), str(halves)], capture_output=True, text=True)
            return run.returncode == 0, run.stdout.strip(), path.stat().st_size
        face = Image.new('RGB', (256, 128), (120, 80, 60))
        ok, out, _ = peer('peer-ok.jpg', face, 'JPEG', 3, quality=85)
        check('peer: a 256x128 JPEG is set', ok and 'decodes=1' in out, out)
        ok, out, size = peer('peer-big.jpg', Image.new('RGB', (1024, 512), (120, 80, 60)), 'JPEG', 3, quality=30)
        check('peer: a bigger JPEG is refused without decoding it', size <= 48 * 1024 and not ok and 'decodes=0' in out,
              f'{out}, {size} bytes')
        ok, out, _ = peer('peer.png', face, 'PNG', 3)
        check('peer: a PNG is refused without decoding it', not ok and 'decodes=0' in out, out)
        ok, out, _ = peer('peer-halves.jpg', face, 'JPEG', 7, quality=85)
        check('peer: halves beyond the two are refused', not ok and 'decodes=0' in out, out)

        # Android's picker answers from another thread through data/photo-pick.state: written
        # whole and renamed into place, never seen empty (an empty read was taken for a cancel);
        # the poll asks again on an empty one
        java = (ROOT / 'android/app/src/main/java/com/gevr/port/MainActivity.java').read_text(errors='replace')
        state = re.search(r'private void photoPickState\(File data, String state\) \{(.*?)\n    \}', java, re.S)
        body = state.group(1) if state else ''
        menus = (ROOT / 'port/vr/vr_menus.cpp').read_text(errors='replace')
        poll = re.search(r'extern "C" s32 gevrPhotoPickPoll\(char \*path, s32 size\)\n\{(.*?)\n\}', menus, re.S)
        check('picker: Android\'s state file is renamed into place, written whole',
              'photo-pick.state.tmp' in body and '.renameTo(new File(data, "photo-pick.state"))' in body
              and 'new FileOutputStream(new File(data, "photo-pick.state"))' not in body.replace('java.io.', ''))
        check('picker: an empty state file is not taken for a cancel',
              poll is not None and re.search(r'if \(n == 0\) return 0;', poll.group(1)) is not None)

        seat = tmp / 'save'
        seat.mkdir()
        run = subprocess.run([str(exe), 'seat', str(seat)], capture_output=True, text=True)
        print(run.stdout.strip())
        check('the line-up and the seat file', run.returncode == 0)
        faces = tmp / 'faces'
        faces.mkdir()
        run = subprocess.run([str(exe), 'faces', str(faces)], capture_output=True, text=True)
        print(run.stdout.strip())
        check('the saved faces', run.returncode == 0)

    print('PASS' if not failed else f'FAIL: {", ".join(failed)}')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
