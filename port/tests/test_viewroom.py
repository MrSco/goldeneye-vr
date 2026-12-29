"""Rooms nothing leads out of are looked out of from the room that sees them (#448).

What is drawn starts at the room Bond stands in: its portals, and what the level's own list adds for
it. Dam's island has no portal and the list never names it as a place to look from, so the boat took
him to a room that drew itself and nothing else. gevr_viewroom.c finds such rooms as a level loads.

a. the rule on small levels made here: who sees the room (the list carried out for each room, its
   blocks, else, not, and), which of them is taken, and rooms that have a way out left alone;
b. every level on the player's ROM (GEVR_GE_ROM): of all rooms with floor in them, only Dam's island
   (81, seen from the lake, 71) and Depot's shut closet (87 and 88, seen from nowhere) are cut off.
   A new one in a level fails here: go there and look.

bg.c's use of it is checked by eye in the running game: test_dam_boat_play.py.
"""
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PUSH, AND, OR, NOT, IN, SHOW, PORTAL, ADD, HIDE, IF, ELSE, ENDIF, END = 1, 3, 4, 5, 0x14, 0x1e, 0x1f, 0x20, 0x21, 0x5a, 0x5b, 0x5c, 0
HIDE_UNLESS, OFF, OFFS, BLOCK, STOP, ENDIF_GO, UNKNOWN = 0x23, 0x24, 0x25, 0x50, 0x51, 0x52, 0x70
OWN, ALL = 0, -1


def cmds(*ops):
    """[(type, args...)] as the list holds them: a command, and one more for each argument"""
    out = []
    for op, *args in ops:
        out.append((op, 1 + len(args), 0))
        out += [(0, 0, a) for a in args]
    return out + [(END, 1, 0)]


def level(rooms, portals, script, boxes):
    lines = [f'level {rooms} {len(portals)} {len(script)}']
    lines += [f'{a} {b}' for a, b in portals] + [f'{t} {n} {a}' for t, n, a in script]
    lines += [' '.join(repr(float(v)) for v in boxes.get(r, (0,) * 6)) for r in range(1, rooms)]
    return '\n'.join(lines) + '\n'


def small():
    """(what, level, room, wanted)"""
    box = {1: (0, 0, 0, 100, 10, 100), 2: (0, 0, 0, 50, 10, 50), 3: (200, 0, 0, 300, 10, 100), 4: (20, 0, 20, 30, 10, 30),
           5: (0, 0, 0, 1000, 10, 1000)}
    ways = [(1, 2), (2, 3)]
    see = lambda *rooms: [x for r in rooms for x in ((IN, r, r), (IF,), (SHOW,), (ADD, 4), (ENDIF,), (HIDE,))]
    return [
        ('a room with a portal is its own', level(6, ways, cmds(*see(1)), box), 2, OWN),
        ('one the list names as a place to look from is its own', level(6, ways, cmds((IN, 4, 4), (IF,), (SHOW,), (ADD, 5), (ENDIF,)), box), 4, OWN),
        ('a level without portals keeps its own way', level(6, [], cmds(*see(1)), box), 4, OWN),
        ('cut off, and seen from one room', level(6, ways, cmds(*see(3)), box), 4, 3),
        ('seen from several: the smallest it lies in', level(6, ways, cmds(*see(1, 2, 3)), box), 4, 2),
        ('a room without a portal does not see for it', level(6, ways, cmds(*see(5)), box), 4, ALL),
        ('no list at all', level(6, ways, [], box), 4, ALL),
        ('seen only through a portal is no view of it', level(6, ways, cmds((IN, 1, 3), (IF,), (PORTAL, 0), (ADD, 4), (ENDIF,)), box), 4, ALL),
        ('hidden again before it is added', level(6, ways, cmds((IN, 1, 3), (IF,), (SHOW,), (HIDE,), (ADD, 4), (ENDIF,)), box), 4, ALL),
        ('the other half of a condition', level(6, ways, cmds((IN, 1, 2), (IF,), (HIDE,), (ELSE,), (SHOW,), (ADD, 4), (ENDIF,)), box), 4, 3),
        ('and, or, not', level(6, ways, cmds((IN, 1, 3), (IN, 2, 2), (NOT,), (AND,), (IN, 9, 9), (OR,), (IF,), (SHOW,), (ADD, 4), (ENDIF,)), box), 4, 1),
        ('a block inside one not carried out', level(6, ways, cmds((IN, 9, 9), (IF,), (PUSH, 1), (IF,), (ADD, 4), (ENDIF,), (ENDIF,)), box), 4, ALL),
        ('added with no condition (the list starts out showing)', level(6, ways, cmds((ADD, 4)), box), 4, 2),
        # the commands no retail level's list has, a hack's may: as bg.c carries them out (0.6.8 review)
        ('stopped before it is added', level(6, ways, cmds((SHOW,), (STOP,), (ADD, 4)), box), 4, ALL),
        ('a stop in a block stops the list around it', level(6, ways, cmds((IN, 1, 3), (IF,), (STOP,), (ENDIF,), (ADD, 4)), box), 4, ALL),
        ('one in a block not carried out does not', level(6, ways, cmds((IN, 9, 9), (IF,), (STOP,), (ENDIF,), (ADD, 4)), box), 4, 2),
        ('a block that ends its own stop', level(6, ways, cmds((IN, 1, 3), (IF,), (STOP,), (ENDIF_GO,), (ADD, 4)), box), 4, 2),
        ('an unknown command ends the list', level(6, ways, cmds((UNKNOWN,), (ADD, 4)), box), 4, ALL),
        ('a plain block takes the command after it along', level(6, ways, cmds((BLOCK,), (SHOW,), (ENDIF,), (HIDE,), (ADD, 4)), box), 4, 2),
        ('disabled before it is added', level(6, ways, cmds((OFF, 4), (ADD, 4)), box), 4, ALL),
        ('disabled with others', level(6, ways, cmds((OFFS, 3, 5), (ADD, 4)), box), 4, ALL),
        ('hidden unless a portal is on screen', level(6, ways, cmds((HIDE_UNLESS, 0), (ADD, 4)), box), 4, ALL),
        ('Bond in no room of the level', level(6, ways, cmds(*see(1)), box), 6, OWN),
    ]


def rom_levels(rom):
    """(name, level, rooms with floor)"""
    def inflate(b):
        return zlib.decompressobj(-15).decompress(b[2:]) if b[:2] == b'\x11\x72' else b
    manifest = (ROOT / 'port/src/gevr_rom_manifest.c').read_text(encoding='utf-8')
    entry = {n: (int(o, 16), int(s)) for o, s, n in re.findall(r'\{\s*0x([0-9a-fA-F]+),\s*(\d+),\s*\d\s*\},\s*/\*\s*\S+\s+(\S+)', manifest)}
    table = re.findall(r'\{LEVELID_(\w+),\s*"(bg/\w+\.seg)",\s*"(\w+)"', (ROOT / 'src/game/bg.c').read_text(encoding='utf-8', errors='replace'))
    for name, seg, stan in table:
        if entry.get(seg, (0, 0))[1] < 64 or entry.get(stan, (0, 0))[1] < 16:
            continue        # a level retail left out
        o, s = entry[seg]
        d = rom[o:o + s]
        u = lambda a: struct.unpack_from('>I', d, a)[0]
        ro, po, vo = (u(k) & 0xffffff for k in (4, 8, 12))
        portals, script, rooms = [], [], []
        while u(po + 8 * len(portals)):
            portals.append(tuple(d[po + 8 * len(portals) + 4:po + 8 * len(portals) + 6]))
        while vo:
            t, n = d[vo + 8 * len(script)], d[vo + 8 * len(script) + 1]
            for k in range(max(n, 1)):
                at = vo + 8 * len(script)
                script.append((d[at] if not k else 0, n if not k else 0, struct.unpack_from('>i', d, at + 4)[0]))
            if t == END:
                break
        while not rooms or u(ro + 24 * len(rooms) + 4):
            rooms.append(struct.unpack_from('>IIIfff', d, ro + 24 * len(rooms)))
        boxes = {}
        for i, (points, _, _, *at) in enumerate(rooms):
            if i and points:
                near = [x & 0xffffff for r in rooms for x in r[:3] if (x & 0xffffff) > (points & 0xffffff)]
                raw = d[points & 0xffffff:min(near, default=len(d))]
                v = inflate(raw) if raw[:2] == b'\x11\x72' else raw
                xyz = [struct.unpack_from('>hhh', v, 16 * k) for k in range(len(v) // 16)]
                if not xyz:
                    continue        # an empty room
                boxes[i] = [min(p[k] for p in xyz) + at[k] for k in range(3)] + [max(p[k] for p in xyz) + at[k] for k in range(3)]
        for i, pair in enumerate(portals):      # a room's box takes in its portals (sub_GAME_7F0B95D8)
            at = u(po + 8 * i) & 0xffffff
            for p in (struct.unpack_from('>fff', d, at + 4 + 12 * k) for k in range(d[at])):
                for r in pair:
                    b = boxes.setdefault(r, [*p, *p])
                    boxes[r] = [min(b[k], p[k]) for k in range(3)] + [max(b[k + 3], p[k]) for k in range(3)]
        o, s = entry[stan]
        t = inflate(rom[o:o + s])
        i, floors = struct.unpack_from('>I', t, 4)[0], set()
        while struct.unpack_from('>I', t, i)[0]:
            floors.add(t[i + 3])
            i += 8 + max(struct.unpack_from('>H', t, i + 6)[0] >> 12, 3) * 8
        yield name, level(len(rooms), portals, script, boxes), sorted(floors)


def main():
    failed = 0
    with tempfile.TemporaryDirectory(prefix='gevr-viewroom-') as temp:
        exe = Path(temp) / 'test.exe'
        subprocess.run([shutil.which('gcc') or 'cc', '-std=c11', '-O1', '-Wall', '-Wextra', '-Werror', '-I' + str(ROOT / 'port/include'),
                        str(ROOT / 'port/tests/viewroom_native.c'), str(ROOT / 'port/src/gevr_viewroom.c'), '-o', str(exe)], check=True)

        def run(levels):
            out = subprocess.run([str(exe)], input=''.join(levels), capture_output=True, text=True, check=True).stdout.splitlines()
            assert len(out) == len(levels), (len(out), len(levels))
            return [[int(v) for v in line.split()] for line in out]

        cases = small()
        for (what, _, room, wanted), got in zip(cases, run([c[1] for c in cases])):
            ok = got[room] == wanted
            failed += not ok
            print(('PASS a. ' if ok else 'FAIL a. ') + what + ('' if ok else f': {got[room]}, not {wanted}'))

        rom = os.environ.get('GEVR_GE_ROM')
        if not rom:
            print('FAIL: every level needs the ROM (GEVR_GE_ROM)')
            return 1
        levels = list(rom_levels(Path(rom).read_bytes()))
        cut = {}
        for (name, _, floors), got in zip(levels, run([lv[1] for lv in levels])):
            if name in ('CRADLE', 'STATUE'):
                continue        # drawn without the portal walk (bgDetermineVisibleRooms)
            for r in floors:
                if r < len(got) and got[r] != OWN:
                    cut.setdefault(name, {})[r] = got[r]
        ok = cut == {'DAM': {81: 71}, 'DEPOT': {87: ALL, 88: ALL}} and len(levels) >= 24
        failed += not ok
        print(('PASS' if ok else 'FAIL') + f" b. {len(levels)} levels on the ROM: the rooms with floor that nothing leads out of are {cut}")
    print('FAIL' if failed else 'PASS: rooms nothing leads out of are looked out of from the room that sees them')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
