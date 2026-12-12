"""Measure a GoldenEye 007 (USA) ROM hack's gevrRomLayout fields from its own bytes.

tools/gevr_romhack.py convert writes them to a "rom" pack's rom/layout.json
(docs/rom-hack-converter.md). Nothing here branches on which hack it reads:

- measure_tables(): the tables and segments the binder reads (Expansion Pak
  pieces, characters, props, hats, multiplayer characters, head pools, the
  Footsteps patch, random tracks, the animation and global image segments).
- measure_code(): values the port takes from the hack's code instead of
  running it (Bond's outfits, held props, mission counts, item rules), read
  at retail's code sites by instruction shape with a few words of slack.
- layout_rows(): g_Layouts (port/src/gevr_romlayout.c) by struct field, for
  the tests that hold convert to the hand-measured rows.

A field that can't be read comes back None.
"""
import re
import struct
import zlib
from pathlib import Path

from gevr_romhack import (DATA_VRAM, BOOT_ROM, BOOT_END, BOOT_VA, GAME_ROM, GAME_END, GAME_VA,  # noqa: F401
                          RETAIL_ANIMDATA, RETAIL_GLOBALIMAGES, _va_to_rom, inflate_data_segment)

ROOT = Path(__file__).resolve().parent.parent


class MeasureError(ValueError):
    pass


# ------------------------------------------------------------------ tables, pieces, counts

LO_OPS = (0x09, 0x0D, 0x20, 0x21, 0x23, 0x24, 0x25, 0x28, 0x29, 0x2B, 0x31)
RETAIL = {"chrs": 0x8003DE10, "props": 0x8003A228, "explosions": 0x8003B224, "hats": 0x8003E464,
          "mpchars": 0x8002B198}
MUSIC_AT = 0x8004EB10            # music_setup_entries (8-byte rows, stage 0 ends)
MPCOUNT_AT = 0x7F011D50          # front.c: li $at, <mp character count>
HAT_LO_AT, HAT_HI_AT = 0x7F0215C8, 0x7F0215D0   # chrRender: slti $at,$v0,first / end
CHOOSEHEAD_AT = 0x7F0235AC       # bodyChooseHead entry
PI_CART = 0xB0000000


def u32(b, o):
    return struct.unpack_from(">I", b, o)[0]


def word(rom, va):
    off = _va_to_rom(va)
    return u32(rom, off)


def s16(x):
    return x - 0x10000 if x & 0x8000 else x


def lo_value(hi, w):
    return ((hi << 16) | (w & 0xFFFF)) if (w >> 26) == 0x0D else ((hi << 16) + s16(w & 0xFFFF)) & 0xFFFFFFFF


def code_words():
    for rs, re_, vb in ((BOOT_ROM, BOOT_END, BOOT_VA), (GAME_ROM, GAME_END, GAME_VA)):
        for off in range(rs, re_, 4):
            yield off, vb + off - rs


def pairs(rom, reach=24):
    """(lui_off, lo_off, value) for each lui and the first lo16 op based on its register."""
    out = []
    for off, va in code_words():
        w = u32(rom, off)
        if w >> 26 != 0x0F:
            continue
        rt = (w >> 16) & 31
        for k in range(1, reach):
            w2 = u32(rom, off + 4 * k)
            if (w2 >> 26) in LO_OPS and ((w2 >> 21) & 31) == rt:
                out.append((off, off + 4 * k, lo_value(w & 0xFFFF, w2)))
                break
            if (w2 >> 26) == 0x0F and ((w2 >> 16) & 31) == rt:
                break
    return out


def pair_at(rom, lui_off, lo_off):
    w, w2 = u32(rom, lui_off), u32(rom, lo_off)
    if w >> 26 != 0x0F or (w2 >> 26) not in LO_OPS or ((w2 >> 21) & 31) != ((w >> 16) & 31):
        return None
    return lo_value(w & 0xFFFF, w2)


def follow(base, hack, base_pairs, target):
    """The hack's values at the retail sites that point at `target`."""
    vals = {pair_at(hack, a, b) for a, b, v in base_pairs if v == target}
    vals.discard(None)
    return vals


def imm_at(rom, va, op):
    w = word(rom, va)
    return s16(w & 0xFFFF) if (w >> 26) == op else None


def find_pieces(hack, data):
    """Expansion Pak loaders in the data segment: lw/sw word loops from cartridge (PI) space."""
    pieces, seen = [], set()
    for off, va in code_words():
        w = u32(hack, off)
        if (w >> 26) not in (2, 3):
            continue
        tgt = (((w & 0x3FFFFFF) << 2) | 0x80000000) & 0x8FFFFFFF   # TLB mirror 0x70.. -> 0x80..
        at = tgt - DATA_VRAM
        if not (0 <= at < len(data)) or tgt in seen:
            continue
        seen.add(tgt)
        regs, i = {}, at
        while i + 4 <= len(data) and i - at < 0x400:
            x = u32(data, i)
            op, rs, rt, imm = x >> 26, (x >> 21) & 31, (x >> 16) & 31, x & 0xFFFF
            if op == 0x0F:
                regs[rt] = imm << 16
            elif op == 0x0D and rs in regs:
                regs[rt] = regs[rs] | imm
            elif op == 0x09 and rs in regs:
                regs[rt] = (regs[rs] + s16(imm)) & 0xFFFFFFFF
            elif op == 0x05 and s16(imm) < 0 and rs in regs and rt in regs:   # bne src, last, loop
                body = [u32(data, i + 4 + 4 * s16(imm) + 4 * k) for k in range(-s16(imm) - 1)]

                def start(r):   # the register before this pass's increments
                    return regs[r] - sum(s16(b & 0xFFFF) for b in body
                                         if b >> 26 == 0x09 and (b >> 21) & 31 == r and (b >> 16) & 31 == r)
                lw = [b for b in body if b >> 26 == 0x23 and (b >> 21) & 31 == rs]
                sw = [b for b in body if b >> 26 == 0x2B and (b >> 21) & 31 in regs]
                if lw and sw and start(rs) >= PI_CART:
                    # do { *dst++ = *src; } while (src++ != last): last - first + 4 bytes
                    pieces.append((start((sw[0] >> 21) & 31), start(rs) - PI_CART, regs[rt] - start(rs) + 4))
            elif op in (2, 3) or (op == 0 and (x & 0x3F) == 8):
                break
            i += 4
    return pieces


def window(hack, data, pieces):
    def rd(va, n):
        o = va - DATA_VRAM
        if 0 <= o and o + n <= len(data):
            return data[o:o + n]
        for v, r, l in pieces:
            if v <= va and va + n <= v + l:
                return hack[r + va - v:r + va - v + n]
        return None
    return rd


def count_rows(rd, at, stride, cap=1024):
    """Rows before the first whose first word (model header pointer) is 0: the game's end row."""
    for n in range(cap):
        row = rd(at + stride * n, 4)
        if row is None:
            return None
        if u32(row, 0) == 0:
            return n
    return None


def music_rows(rd):
    n = 0
    while rd(MUSIC_AT + 8 * n, 2) and struct.unpack(">H", rd(MUSIC_AT + 8 * n, 2))[0]:
        n += 1
    return n


def dma_size(rom, site_va):
    """texInitGlobalImageTable's copy length: the last subu of two 0x02xxxxxx segment addresses
    in the function holding the global image table's ROM address."""
    va = site_va
    while (word(rom, va) >> 16) != 0x27BD or not (word(rom, va) & 0x8000):   # addiu $sp,$sp,-N
        va -= 4
    regs, size = {}, None
    for a in range(va, site_va, 4):
        x = word(rom, a)
        op, rs, rt, imm = x >> 26, (x >> 21) & 31, (x >> 16) & 31, x & 0xFFFF
        if op == 0x0F:
            regs[rt] = imm << 16
        elif op == 0x09 and rs in regs:
            regs[rt] = (regs[rs] + s16(imm)) & 0xFFFFFFFF
        elif op == 0 and (x & 0x3F) == 0x23 and rs in regs and rt in regs:
            if regs[rs] >> 24 == 2 and regs[rt] >> 24 == 2:
                size = regs[rs] - regs[rt]
    return size


def head_pools(base, hack):
    """Lowest game-code address the hack reads bytes from (lui 0x7Fxx + lbu), new against retail."""
    found = []
    for off, va in code_words():
        w = u32(hack, off)
        if w >> 26 != 0x0F or (w & 0xFFFF) >> 8 != 0x7F:
            continue
        rt = (w >> 16) & 31
        for k in range(1, 8):
            w2 = u32(hack, off + 4 * k)
            if (w2 >> 26) == 0x24 and ((w2 >> 21) & 31) == rt:
                v = lo_value(w & 0xFFFF, w2)
                if GAME_VA <= v < GAME_VA + GAME_END - GAME_ROM and (u32(base, off) != w or u32(base, off + 4 * k) != w2):
                    found.append(v)
                break
    return min(found) if found else 0


def head_offset(hack, pools):
    """bodyChooseHead's pool offset: andi mask, and whether a branch skips its add for women."""
    va = CHOOSEHEAD_AT
    while va < pools and word(hack, va) >> 26 != 0x0C:      # first andi
        va += 4
    if va >= pools:
        return 0, 0
    x = word(hack, va)
    mask, reg = x & 0xFFFF, (x >> 16) & 31
    add = va + 4
    while add < pools and not (word(hack, add) >> 26 == 0 and word(hack, add) & 0x3F == 0x21
                               and reg in ((word(hack, add) >> 21) & 31, (word(hack, add) >> 16) & 31)):
        add += 4
    skips = any(word(hack, b) >> 26 in (4, 5) and b + 4 + 4 * s16(word(hack, b) & 0xFFFF) > add
                for b in range(va, add, 4))
    return (0 if mask == 3 else mask), (0 if skips else 1)


def measure_tables(base, hack, data, rep):
    rel = {f: i["new_int"] for f, i in rep.get("relocations", {}).items()}
    for f, i in rep.get("relocations", {}).items():
        if not i.get("consistent", False):
            raise MeasureError("its code moves %s to more than one place" % f)
    fam = rep.get("known_patches", {})
    bdata = inflate_data_segment(base)
    bp = pairs(base)
    out = {}

    pieces = find_pieces(hack, data)
    out["pieces"] = [list(p) for p in pieces]
    rd, brd = window(hack, data, pieces), window(base, bdata, [])

    for f, stride in (("chrs", 20), ("props", 12)):
        out[f] = rel.get(f, RETAIL[f])
        out["num" + f] = count_rows(rd, out[f], stride)
    out["explosions"] = rel.get("explosions", RETAIL["explosions"])

    assert imm_at(base, HAT_LO_AT, 0x0A) == 42 and imm_at(base, HAT_HI_AT, 0x0A) == 70
    out["hats"] = rel.get("hats", RETAIL["hats"])
    first, end = imm_at(hack, HAT_LO_AT, 0x0A), imm_at(hack, HAT_HI_AT, 0x0A)
    out["hatfirst"], out["hatcount"] = first, end - first

    assert word(base, MPCOUNT_AT) >> 16 == 0x2401                 # li $at, n
    bcount = imm_at(base, MPCOUNT_AT, 0x09)
    count = imm_at(hack, MPCOUNT_AT, 0x09) if word(hack, MPCOUNT_AT) >> 16 == 0x2401 else bcount
    at = rel.get("mpchars", RETAIL["mpchars"])
    same = at == RETAIL["mpchars"] and count == bcount and rd(at, 12 * count) == brd(at, 12 * count)
    out["mpchars"], out["mpcharcount"] = (0, 0) if same else (at, count)

    pools = head_pools(base, hack)
    out["headpools"] = pools
    out["headmask"], out["headwomen"] = head_offset(hack, pools) if pools else (0, 0)

    steps = any(f.startswith("footsteps_") for f in fam)
    out["footsteps"], out["aihooks"] = int(steps), 0

    btracks = MUSIC_AT + 8 * (music_rows(brd) + 1)
    vals = follow(base, hack, bp, btracks)
    own = MUSIC_AT + 8 * (music_rows(rd) + 1)
    out["randomtracks"] = 0
    if len(vals) == 1 and vals != {own}:
        out["randomtracks"] = vals.pop()

    for f in ("memstrings", "animtable1", "animtable2", "rarelogo"):
        out[f] = rel.get(f, 0)
    gsite = [b for a, b, v in bp if v == RETAIL_GLOBALIMAGES[0]]
    size, bsize = dma_size(hack, GAME_VA + gsite[0] - GAME_ROM), dma_size(base, GAME_VA + gsite[0] - GAME_ROM)
    out["animdata"] = out["globalimages"] = out["globalbytes"] = 0
    if "animdata" in rel or "globalimages" in rel or size != bsize:
        out["animdata"] = rel.get("animdata", RETAIL_ANIMDATA)
        out["globalimages"] = rel.get("globalimages", RETAIL_GLOBALIMAGES[0])
        # the code's copy length; retail's (0x1400) reads on into the logo, GoldenEye's segment is 2760
        out["globalbytes"] = RETAIL_GLOBALIMAGES[1] if size == bsize else size
    return out

# ------------------------------------------------------------------ values from the hack's code

DATA_ROM = 0x21990
ITEMS_AT, ITEM_ROW = 0x12B94, 56          # gitem_structs (data-segment offset): header, file name, ...
G_CURRENTPLAYER, BONDTYPE = 0x8007A0B0, 0x41C
PROP_TANK = 288
ITEM_LASER, ITEM_WATCHLASER, ITEM_TASER = 22, 23, 31
WATCH_GREENS = (0x00FF00B0, 0xA0FFA0F0)   # the watch's greens (lui/ori pairs, 7F069C3C, 7F0A3420-7F0AD000)
_c_RA = 0x0BADC0DE                           # return address the interpreter stops at


def _c_s32(x):
    return x - ((x & 0x80000000) << 1)


def _c_imm(w, signed=True):
    return (w & 0xFFFF) - (0x10000 if signed and w & 0x8000 else 0)


class _c_Img:
    def __init__(self, rom, data=None):
        self.rom = rom
        self.data = data if data is not None else zlib.decompressobj(-15).decompress(rom[DATA_ROM + 2:])

    def word(self, va):
        if GAME_VA <= va < GAME_VA + GAME_END - GAME_ROM:
            return struct.unpack_from(">I", self.rom, va - GAME_VA + GAME_ROM)[0]
        return self.load(va, 4)

    def load(self, va, n=4, signed=False):
        """Data segment, also through its 0x70.. TLB alias (code a hack put there). None outside."""
        off = (va & 0x0FFFFFFF | 0x80000000) - DATA_VRAM
        if va >> 28 not in (7, 8) or off < 0 or off + n > len(self.data):
            return None
        return int.from_bytes(self.data[off:off + n], "big", signed=signed) & 0xFFFFFFFF

    def item_files(self):
        out = []
        for i in range(32):
            off = struct.unpack_from(">I", self.data, ITEMS_AT + ITEM_ROW * i + 4)[0] - DATA_VRAM
            end = self.data.find(b"\0", off) if 0 <= off < len(self.data) else -1
            out.append(self.data[off:end].decode("latin-1").rsplit("/", 1)[-1] if end > off else None)
        return out


# ------------------------------------------------------------------ code sites by _c_shape

def _c_shape(w):
    """The instruction less its immediate (I-type) or target (J-type)."""
    o = w >> 26
    return w if o == 0 else o << 26 if o in (2, 3) else w & 0xFFFF0000


def _c_find(b, h, va, around=6, slack=8):
    """The hack's address of retail's instruction at va: the same _c_shape, within slack words, whose
    neighbourhood matches retail's shapes best (more than half of it). None when there is none."""
    sig = [_c_shape(b.word(va + 4 * k)) for k in range(-around, around + 1)]
    best = None
    for d in sorted(range(-slack, slack + 1), key=abs):
        at = va + 4 * d
        if _c_shape(h.word(at)) == sig[around]:
            score = sum(_c_shape(h.word(at + 4 * (k - around))) == s for k, s in enumerate(sig))
            if best is None or score > best[0]:
                best = (score, at)
    return best[1] if best and 2 * best[0] > len(sig) else None


def _c_imm_at(b, h, va, signed=True):
    at = _c_find(b, h, va)
    return None if at is None else _c_imm(h.word(at), signed)


def _c_relative(b, h, va):
    """0 where the hack keeps GoldenEye's immediate, else its own (the engine's 0 = GoldenEye's)."""
    v = _c_imm_at(b, h, va)
    return None if v is None else 0 if v == _c_imm(b.word(va)) else v


# ------------------------------------------------------------------ a small MIPS interpreter

class _c_Stop(Exception):
    pass


def _c_run(img, pc, regs=None, calls=None, ram=None, stop=(), limit=500):
    """Interpret from pc while every branch condition is known. jal: v0 = calls.get(target).
    Loads: stores made here, then ram, then the data segment. Ends at a stop address or a
    jr to _c_RA; returns (regs, stores)."""
    r = [0] + [None] * 31
    r[29], r[31] = 0x10000000, _c_RA
    for k, v in (regs or {}).items():
        r[k] = v
    st, calls, ram = {}, calls or {}, ram or {}

    def step(pc):
        """Execute one instruction; return a control transfer (kind, target, taken, likely)."""
        w = img.word(pc)
        if w is None:
            raise _c_Stop("no code at %08X" % pc)
        o, rs, rt, rd, sa, fn = w >> 26, (w >> 21) & 31, (w >> 16) & 31, (w >> 11) & 31, (w >> 6) & 31, w & 63
        a, t, si = r[rs], r[rt], _c_imm(w)
        dest, res = None, None
        if o == 0:
            if fn == 8:
                return ("jr", a, True, False)
            dest = rd if fn not in (0x18, 0x19, 0x1A, 0x1B) else None
            if fn in (0, 2, 3) and t is not None:
                res = (t << sa) if fn == 0 else (t >> sa) if fn == 2 else _c_s32(t) >> sa
            elif fn in (0x21, 0x23, 0x24, 0x25, 0x26, 0x2A, 0x2B) and None not in (a, t):
                res = {0x21: a + t, 0x23: a - t, 0x24: a & t, 0x25: a | t, 0x26: a ^ t,
                       0x2A: _c_s32(a) < _c_s32(t), 0x2B: a < t}[fn]
        elif o in (2, 3):
            return ("jal" if o == 3 else "j", (pc & 0xF0000000) | (w & 0x3FFFFFF) << 2, True, False)
        elif o in (4, 5, 6, 7, 0x14, 0x15, 0x16, 0x17) or (o == 1 and rt < 4):
            if a is None or (o & 0xE) == 4 and t is None:
                raise _c_Stop("unknown branch at %08X" % pc)
            c = {4: a == t, 5: a != t, 6: _c_s32(a) <= 0, 7: _c_s32(a) > 0}[o & 7] if o != 1 else (_c_s32(a) < 0) == (rt in (0, 2))
            return ("b", (pc + 4 + (si << 2)) & 0xFFFFFFFF, c, o >= 0x14 or (o == 1 and rt >= 2))
        elif o in (8, 9, 0xA, 0xB, 0xC, 0xD, 0xE, 0xF):
            dest = rt
            if o == 0xF:
                res = (w & 0xFFFF) << 16
            elif a is not None:
                u = w & 0xFFFF
                res = {8: a + si, 9: a + si, 0xA: _c_s32(a) < si, 0xB: a < (si & 0xFFFFFFFF),
                       0xC: a & u, 0xD: a | u, 0xE: a ^ u}[o]
        elif o in (0x20, 0x21, 0x23, 0x24, 0x25):
            dest, addr = rt, None if a is None else (a + si) & 0xFFFFFFFF
            n = {0x20: 1, 0x21: 2, 0x23: 4, 0x24: 1, 0x25: 2}[o]
            res = None if addr is None else st.get(addr, ram.get(addr, img.load(addr, n, o in (0x20, 0x21))))
        elif o in (0x28, 0x29, 0x2B):
            if a is not None:
                st[(a + si) & 0xFFFFFFFF] = t
        elif o not in (0x11, 0x31, 0x39):          # COP1 and FPU loads/stores: no integer state
            raise _c_Stop("op %02X at %08X" % (o, pc))
        if dest:
            r[dest] = None if res is None else int(res) & 0xFFFFFFFF
        return None

    for _ in range(limit):
        if pc in stop:
            return r, st
        ev = step(pc)
        if ev is None:
            pc += 4
            continue
        kind, tgt, taken, likely = ev
        if taken or not likely:
            step(pc + 4)                            # the delay slot
        if kind == "jal":
            r[2], pc = calls.get(tgt), pc + 8
        elif kind == "jr" and tgt in (_c_RA, None):
            if tgt is None:
                raise _c_Stop("jr to an unknown address at %08X" % pc)
            return r, st
        else:
            pc = tgt if taken else pc + 8
    raise _c_Stop("no end within %d steps" % limit)


# ------------------------------------------------------------------ fields

def item_map(b, h):
    """hack item -> US item by gun file; 0, non-guns and files no GoldenEye gun has stay themselves."""
    us = {f: i for i, f in enumerate(b.item_files()) if f and i}
    files = h.item_files()
    return lambda x: us.get(files[x], x) if x is not None and 0 < x < 32 and files[x] else x


def held_props(img):
    """getPropForHeldItem (7F09B244): its jump table (data segment) and the cases' immediates."""
    return [_c_s32(_c_run(img, 0x7F09B244, {4: item})[0][2]) for item in range(32)]


def bond_outfits(img):
    """solo_char_load (7F079D94-7F079F84): body (sp+0x44) and head (sp+0x40) by cuff, solo play,
    the folder's Bond Brosnan (fileGetBondForCurrentFolder is always 0), through both jump tables."""
    out = []
    for cuff in range(9):
        _, st = _c_run(img, 0x7F079D94, calls={0x7F09A464: 1, 0x7F01D56C: 0},
                    ram={G_CURRENTPLAYER: 0x90000000, 0x90000000 + BONDTYPE: cuff}, stop=(0x7F079F84,))
        out.append([st[0x10000044], st[0x10000040]])
    return out


def item_tests(b, h, item):
    """Retail's compares against `item` (addiu rX,$zero,item beside a beq/bne on rX) and what the
    hack compares there: (kept, retargeted values). Renumbered items count as kept."""
    tr, kept, other = item_map(b, h), 0, []
    for va in range(GAME_VA, GAME_VA + GAME_END - GAME_ROM, 4):
        w = b.word(va)
        if w >> 26 != 9 or (w >> 21) & 31 or w & 0xFFFF != item:
            continue
        rx = (w >> 16) & 31
        if not any(b.word(va + 4 * k) >> 26 in (4, 5, 0x14, 0x15) and rx in ((b.word(va + 4 * k) >> 21) & 31,
                   (b.word(va + 4 * k) >> 16) & 31) for k in (-1, 1, 2)):
            continue
        v = _c_imm_at(b, h, va)
        if v is None or v == item:
            continue
        if tr(v) == item:
            kept += 1
        else:
            other.append(tr(v))
    return kept, other


def patched_out(b, h, item):
    kept, other = item_tests(b, h, item)
    return len(other) >= 2 and len(other) > kept


def watch_tint(b, h):
    """0: GoldenEye's greens; 1: red raised to green (yellow); 2: blue. None: something else."""
    seen = set()
    for va in range(0x7F069C00, 0x7F0AD000, 4):
        w = b.word(va)
        if w >> 26 != 0xF:
            continue
        for k in range(1, 6):
            o = b.word(va + 4 * k)
            if o >> 26 == 0xD and (o >> 16) & 31 == (o >> 21) & 31 == (w >> 16) & 31:
                if (w & 0xFFFF) << 16 | o & 0xFFFF in WATCH_GREENS:
                    hc = (h.word(va) & 0xFFFF) << 16 | h.word(va + 4 * k) & 0xFFFF
                    gc = (w & 0xFFFF) << 16 | o & 0xFFFF
                    R, G, B = hc >> 24, hc >> 16 & 255, hc >> 8 & 255
                    seen.add(0 if hc == gc else 1 if R == G and hc & 0xFFFF == gc & 0xFFFF else 2 if B > G else None)
                break
    return seen.pop() if len(seen) == 1 else None


def drives_cars(b, h):
    """The tank's mount (7F082AC0-7F082AF0) diverted (j) to code that tests the record's model
    against PROP_TANK: a tank record on another model is a car."""
    for va in range(0x7F082AC0, 0x7F082AF0, 4):
        w = h.word(va)
        if w >> 26 == 2 and w != b.word(va):
            tgt = (va & 0xF0000000) | (w & 0x3FFFFFF) << 2
            code = [h.word(tgt + 4 * k) for k in range(32)]
            return int(any(c is not None and c >> 26 in (9, 0xD) and (c >> 21) & 31 == 0 and c & 0xFFFF == PROP_TANK
                           for c in code))
    return 0


def measure_code(base, hack, data=None):
    b, h = _c_Img(base), _c_Img(hack, data)
    tr = item_map(b, h)
    held = held_props(h)
    maleheads = _c_imm_at(b, h, 0x7F0235E4, signed=False)  # bodyChooseHead's `andi v0, 3`
    butt = tr(_c_imm_at(b, h, 0x7F065B14))                  # gunTickHandState; gunUpdateAndFire must agree
    itemas = []
    for item in (ITEM_TASER, ITEM_WATCHLASER, ITEM_LASER):
        if patched_out(b, h, item):
            mine = [i for i in range(1, 32) if tr(i) == item]
            prop = held[mine[0]] if mine else None
            like = [i for i, p in enumerate(held_props(b)) if p == prop and p >= 0]
            if like and like[0] != item:
                itemas.append([item, like[0]])
    return {
        "bond": bond_outfits(h),
        "heldprops": held,
        "nummissions": _c_relative(b, h, 0x7F01F4C8),         # addiu s2, 20 (missions counted for 007)
        "creditsafter": _c_relative(b, h, 0x7F0168BC),        # addiu at, 17 (the credits' mission)
        "advancebelow": _c_relative(b, h, 0x7F0168D4),        # slti at, v0, 18
        "watchtint": watch_tint(b, h),
        "maleheads": 0 if maleheads in (None, _c_imm(b.word(0x7F0235E4), False)) else maleheads + 1,
        "nolaser": int(patched_out(b, h, ITEM_LASER)),
        "titlebody": _c_imm_at(b, h, 0x7F009088),             # addiu a0 / a1 before setup_chr_instance
        "titlehead": _c_imm_at(b, h, 0x7F00908C),
        "itemas": itemas + [[0, 0]] * (4 - len(itemas)),
        "bgcradle": _c_imm_at(b, h, 0x7F0B8B50),
        "bgdam": _c_imm_at(b, h, 0x7F0B8D84),
        "gadgetuse": [_c_imm_at(b, h, 0x7F066D6C), _c_imm_at(b, h, 0x7F066D74)],
        "autogunmask": _c_imm_at(b, h, 0x7F04935C, signed=False),
        "glasspen": [tr(_c_imm_at(b, h, 0x7F03BC34)), tr(_c_imm_at(b, h, 0x7F03BC3C))],
        "timedcase": tr(_c_imm_at(b, h, 0x7F043F18)),
        "caseammo": _c_imm_at(b, h, 0x7F066F10),
        "buttmelee": butt if butt == tr(_c_imm_at(b, h, 0x7F060A0C)) else None,
        "cars": drives_cars(b, h),
        "bonusmissions": [_c_imm_at(b, h, 0x7F01EA68), _c_imm_at(b, h, 0x7F01EAB0)],
    }

# ------------------------------------------------------------------ g_Layouts, for the tests

def _split(body):
    out, depth, cur = [], 0, ""
    for ch in body:
        if ch == "," and depth == 0:
            out.append(cur.strip()); cur = ""; continue
        depth += (ch == "{") - (ch == "}")
        cur += ch
    return out + ([cur.strip()] if cur.strip() else [])


def _value(tok):
    tok = tok.strip()
    if tok.startswith("{"):
        inner = _split(tok[1:-1])
        return [_value(t) for t in inner]
    return tok.strip('"') if tok.startswith('"') else int(tok.rstrip("uU"), 0)


def struct_fields():
    """Field names (with array dims) of struct gevrRomLayout, in order."""
    h = open(ROOT / "port/include/gevr_romlayout.h", encoding="utf-8").read()
    h = re.sub(r"/\*.*?\*/", "", h, flags=re.S)
    body = re.search(r"struct gevrRomLayout \{(.*?)\};", h, re.S).group(1)
    names = []
    for decl in body.split(";"):
        decl = decl.strip()
        if not decl:
            continue
        for part in decl.split(",") if "(" not in decl else [decl]:
            m = re.search(r"\**(\w+)((?:\[\d+\])*)\s*$", part.strip())
            names.append(m.group(1))
    return names


def layout_rows():
    src = open(ROOT / "port/src/gevr_romlayout.c", encoding="utf-8").read()
    src = re.sub(r"/\*.*?\*/", "", src, flags=re.S)
    src = re.sub(r"//[^\n]*", "", src)
    start = src.index("{", src.index("g_Layouts[GEVR_LAYOUT_COUNT]"))
    depth = 0
    for i in range(start, len(src)):
        depth += (src[i] == "{") - (src[i] == "}")
        if depth == 0:
            break
    names = struct_fields()
    out = {}
    for row in _split(src[start + 1:i]):
        vals = [_value(t) for t in _split(row.strip()[1:-1])]
        assert len(vals) == len(names), (len(vals), len(names))
        d = dict(zip(names, vals))
        out[d["tag"]] = d
    return out


def shaped(want, like):
    """A row's brace-initialised value padded to like's shape ({ { 0 } } is every element 0)."""
    if isinstance(like, list):
        want = want if isinstance(want, list) else [want]
        return [shaped(want[k] if k < len(want) else 0, like[k]) for k in range(len(like))]
    while isinstance(want, list):
        want = want[0] if want else 0
    return want


GUNBARREL_END_AT = 0x7F008E18    # the intro's gunbarrel load: lui t3 / addiu t3 (its ROM end), then subu


def gunbarrel_bytes(base, hack, start):
    """The gunbarrel bank's length as the hack's code loads it (end - start, ROM addresses at
    7F008E18/7F008E24); None when its code there isn't the lui/addiu pair retail has."""
    end = pair_at(hack, _va_to_rom(GUNBARREL_END_AT), _va_to_rom(GUNBARREL_END_AT + 12))
    retail = pair_at(base, _va_to_rom(GUNBARREL_END_AT), _va_to_rom(GUNBARREL_END_AT + 12))
    if end is None or retail is None or end <= start:
        return None
    return end - start
