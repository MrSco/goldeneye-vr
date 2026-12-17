"""The game's patch applier (port/src/gevr_patch.c) against the converter's
(tools/gevr_romhack.py, tools/gex/vcdiff_apply.py): a "rom" mod pack's
cartridge is built in the game from the player's GoldenEye and the pack's
patch, so both must build the same bytes.

Built here: IPS, BPS and VCDIFF patches that use every kind of step (VCDIFF:
each address mode, runs, copies that overlap what they write, a window
copying from the target so far, Adler-32), then damaged and random ones,
which must fail with a sentence and never crash (the sanitizers where the
compiler has them).

With GEVR_GE_ROM and GEVR_XENIAS_PATCH (the .xdelta or the n64vault zip):
Enemy Xenias built by both. Run: python port/tests/test_patch.py
"""
import hashlib
import os
import random
import shutil
import struct
import subprocess
import sys
import tempfile
import zipfile
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
sys.path.insert(0, str(ROOT / "tools" / "gex"))
import gevr_romhack as rh  # noqa: E402
import vcdiff_apply  # noqa: E402

FAILS = []


def check(cond, what):
    if not cond:
        FAILS.append(what)
        print("FAIL:", what)


def build(temp):
    exe = temp / ("patch_native.exe" if os.name == "nt" else "patch_native")
    cc = shutil.which("gcc") or "cc"
    sanitize = [] if os.name == "nt" else ["-fsanitize=address,undefined", "-fno-omit-frame-pointer"]
    subprocess.run([cc, "-std=gnu11", "-O1", "-Wall", *sanitize,
                    "-I" + str(ROOT / "port/include"), str(ROOT / "port/tests/patch_native.c"),
                    str(ROOT / "port/src/gevr_patch.c"), str(ROOT / "port/vr/miniz/miniz.c"), "-o", str(exe)],
                   check=True)
    return exe


def run(exe, temp, source, patch, max_mb=64):
    (temp / "src.bin").write_bytes(source)
    (temp / "patch.bin").write_bytes(patch)
    out = temp / "out.bin"
    if out.exists():
        out.unlink()
    r = subprocess.run([str(exe), str(temp / "src.bin"), str(temp / "patch.bin"), str(out), str(max_mb)],
                       capture_output=True, text=True)
    check(r.returncode in (0, 1), "applier crashed (exit %d): %s" % (r.returncode, r.stderr[-400:]))
    return (out.read_bytes() if r.returncode == 0 else None), r.stdout.strip()


# ---- patch writers ----

def ips(records, trunc=None):
    body = bytearray(b"PATCH")
    for off, data in records:
        if isinstance(data, tuple):   # (run length, byte)
            body += off.to_bytes(3, "big") + b"\0\0" + data[0].to_bytes(2, "big") + bytes([data[1]])
        else:
            body += off.to_bytes(3, "big") + len(data).to_bytes(2, "big") + data
    body += b"EOF"
    if trunc is not None:
        body += trunc.to_bytes(3, "big")
    return bytes(body)


def bps_number(n):
    out = bytearray()
    while True:
        x = n & 0x7F
        n >>= 7
        if n == 0:
            out.append(0x80 | x)
            return bytes(out)
        out.append(x)
        n -= 1


def bps(source, target, actions):
    body = bytearray(b"BPS1") + bps_number(len(source)) + bps_number(len(target)) + bps_number(3) + b"abc"
    for kind, arg in actions:
        if kind == "sr":
            body += bps_number(((arg - 1) << 2) | 0)
        elif kind == "tr":
            body += bps_number(((len(arg) - 1) << 2) | 1) + arg
        else:
            length, rel = arg
            body += bps_number(((length - 1) << 2) | (2 if kind == "sc" else 3))
            body += bps_number((abs(rel) << 1) | (1 if rel < 0 else 0))
    body += struct.pack("<II", zlib.crc32(source) & 0xFFFFFFFF, zlib.crc32(target) & 0xFFFFFFFF)
    body += struct.pack("<I", zlib.crc32(bytes(body)) & 0xFFFFFFFF)
    return bytes(body)


def vc_number(n):
    out = [n & 0x7F]
    n >>= 7
    while n:
        out.append(0x80 | (n & 0x7F))
        n >>= 7
    return bytes(reversed(out))


class VcWindow:
    """One target window. Steps: ("add", bytes), ("run", n, byte), ("copy", addr, size, mode)."""

    def __init__(self, source=None, from_target=False, adler=True):
        self.source, self.from_target, self.adler = source, from_target, adler
        self.data, self.inst, self.addr = bytearray(), bytearray(), bytearray()
        self.near, self.near_i, self.same = [0] * 4, 0, [0] * 768

    def add(self, b):
        self.inst += bytes([1]) + vc_number(len(b))
        self.data += b

    def run(self, n, byte):
        self.inst += bytes([0]) + vc_number(n)
        self.data += bytes([byte])

    def copy(self, a, size, here, mode):
        if mode == 0:
            self.addr += vc_number(a)
        elif mode == 1:
            self.addr += vc_number(here - a)
        elif mode < 6:
            self.addr += vc_number(a - self.near[mode - 2])
        else:
            assert self.same[(mode - 6) * 256 + (a % 256)] == a and a % 768 // 256 == mode - 6
            self.addr += bytes([a % 256])
        self.inst += bytes([19 + mode * 16]) + vc_number(size)
        self.near[self.near_i] = a
        self.near_i = (self.near_i + 1) % 4
        self.same[a % 768] = a

    def encode(self, target_len, target):
        win = 0
        head = b""
        if self.source is not None:
            win |= 0x02 if self.from_target else 0x01
            head = vc_number(self.source[1]) + vc_number(self.source[0])
        if self.adler:
            win |= 0x04
        body = vc_number(target_len) + b"\0" + vc_number(len(self.data)) + vc_number(len(self.inst)) \
            + vc_number(len(self.addr))
        if self.adler:
            body += struct.pack(">I", zlib.adler32(target) & 0xFFFFFFFF)
        body += bytes(self.data) + bytes(self.inst) + bytes(self.addr)
        return bytes([win]) + head + vc_number(len(body)) + body


def vcdiff(windows, app=b"x.z64//y.z64/"):
    out = bytearray(b"\xd6\xc3\xc4\x00")
    out.append(0x04)
    out += vc_number(len(app)) + app
    for w in windows:
        out += w
    return bytes(out)


def synthetic(exe, temp):
    rnd = random.Random(7)
    source = bytes(rnd.randrange(256) for _ in range(5000))

    # IPS: a record, a run, a record past the end (grows), then a shorter size
    p = ips([(10, b"hello"), (100, (300, 0xAB)), (5100, b"tail")])
    got, _ = run(exe, temp, source, p)
    check(got == rh.apply_ips(source, p), "IPS: C and Python agree")
    p = ips([(10, b"hello")], trunc=4000)
    got, _ = run(exe, temp, source, p)
    check(got == rh.apply_ips(source, p) and len(got) == 4000, "IPS: the size after EOF cuts the target")
    got, why = run(exe, temp, source, ips([(10, b"x")])[:-3])
    check(got is None and "EOF" in why, "IPS: no EOF fails (%s)" % why)

    # BPS: every action, a TargetCopy overlapping what it writes
    target = bytearray(source[:100]) + b"NEW BYTES" + source[3000:3400] + source[50:80]
    target += target[-5:] * 3
    target = bytes(target)
    acts = [("sr", 100), ("tr", b"NEW BYTES"), ("sc", (400, 3000)), ("sc", (30, -3350)),
            ("tc", (15, len(target) - 15 - 5))]
    p = bps(source, target, acts)
    check(rh.apply_bps(source, p) == target, "BPS: the Python applier builds the target (test's own check)")
    got, _ = run(exe, temp, source, p)
    check(got == target, "BPS: C builds the target")
    got, why = run(exe, temp, source[:-1] + b"\0", p)
    check(got is None and "different cartridge" in why, "BPS: another source is refused (%s)" % why)
    bad = bytearray(p)
    bad[20] ^= 1
    got, why = run(exe, temp, source, bytes(bad))
    check(got is None and "damaged" in why, "BPS: a damaged patch is refused (%s)" % why)

    # VCDIFF: window 1 from the source with each address mode; window 2 from the target so far
    w = VcWindow(source=(0, 5000))
    t = bytearray()
    w.add(b"head")
    t += b"head"
    w.copy(1000, 64, 5000 + len(t), 0)
    t += source[1000:1064]
    w.copy(1000 + 64, 32, 5000 + len(t), 2)        # near[0] + 64
    t += source[1064:1096]
    w.copy(2000, 20, 5000 + len(t), 1)             # back from here
    t += source[2000:2020]
    w.run(40, 0x5A)
    t += b"\x5a" * 40
    w.copy(1000, 10, 5000 + len(t), 6 + 1000 % 768 // 256)   # the same cache
    t += source[1000:1010]
    # a copy from this window's own target, overlapping the bytes it writes
    here = 5000 + len(t)
    w.copy(here - 3, 30, here, 0)
    for _ in range(30):
        t.append(t[-3])
    w1 = bytes(t)
    win1 = w.encode(len(w1), w1)

    w = VcWindow(source=(10, len(w1) - 20), from_target=True)
    w.copy(0, 50, 0, 0)
    w2 = w1[10:60] + b"end"
    w.add(b"end")
    win2 = w.encode(len(w2), w2)
    win3w = VcWindow(adler=False)
    win3w.add(b"plain")
    win3 = win3w.encode(5, b"plain")
    p = vcdiff([win1, win2, win3])
    want, nwin = vcdiff_apply.apply(source, p)
    check(nwin == 3 and want == w1 + w2 + b"plain", "VCDIFF: the Python applier builds the target (test's own check)")
    got, _ = run(exe, temp, source, p)
    check(got == want, "VCDIFF: C builds the target")
    got, why = run(exe, temp, source[:1010] + bytes([source[1010] ^ 1]) + source[1011:], p)
    check(got is None and "checksum" in why, "VCDIFF: another source fails its Adler-32 (%s)" % why)
    got, why = run(exe, temp, source, b"\xd6\xc3\xc4\x00\x01\x02")
    check(got is None and "secondary compression" in why, "VCDIFF: secondary compression is named (%s)" % why)
    got, why = run(exe, temp, source, p, max_mb=0)
    check(got is None, "VCDIFF: the size limit holds (%s)" % why)

    # damaged and random patches: a sentence, never a crash
    for name, good in (("ips", ips([(10, b"hello"), (100, (300, 0xAB))])), ("bps", bps(source, target, acts)),
                       ("vcdiff", p)):
        for i in range(60):
            bad = bytearray(good)
            for _ in range(rnd.randrange(1, 6)):
                bad[rnd.randrange(4 if name != "ips" else 5, len(bad))] = rnd.randrange(256)
            if i % 3 == 0:
                bad = bad[:rnd.randrange(5, len(bad))]
            got, why = run(exe, temp, source, bytes(bad))
            check(got is not None or why, "%s fuzz %d: a failure says why" % (name, i))
    print("synthetic patches: done")


def xenias(exe, temp):
    base = os.environ.get("GEVR_GE_ROM")
    patch = os.environ.get("GEVR_XENIAS_PATCH")
    if not (base and patch and Path(base).is_file() and Path(patch).is_file()):
        print("SKIP: set GEVR_GE_ROM and GEVR_XENIAS_PATCH for Enemy Xenias")
        return
    data = Path(patch).read_bytes()
    if data[:2] == b"PK":
        with zipfile.ZipFile(patch) as z:
            name = next(n for n in z.namelist() if n.lower().endswith(".xdelta"))
            data = z.read(name)
    source, _ = rh.normalise_rom_order(Path(base).read_bytes())
    want, _ = vcdiff_apply.apply(source, data)
    got, why = run(exe, temp, source, data)
    check(got is not None, "Enemy Xenias: C applies it (%s)" % why)
    check(got == want, "Enemy Xenias: C and Python build the same cartridge")
    if got:
        print("Enemy Xenias: %d bytes, sha256 %s" % (len(got), hashlib.sha256(got).hexdigest()[:16]))


def main():
    with tempfile.TemporaryDirectory() as td:
        temp = Path(td)
        exe = build(temp)
        synthetic(exe, temp)
        xenias(exe, temp)
    if FAILS:
        print("%d FAILED" % len(FAILS))
        sys.exit(1)
    print("PASS")


if __name__ == "__main__":
    main()
