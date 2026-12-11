"""Tomorrow Never Dies 64's script hooks on a real cartridge (#400), the class guard.

Its lists say "2B FE" (TRYFindCover, label 0xFE) and a PRINT that spells a poke
of the N64's memory; its code runs them (DAB geconvert.c tndHookConvert). Most
are its Girl Power Mode's own memory, which the port leaves out. Four kinds are
the game's, and the binder dropped them with the rest: Party's bouncer then
fought Bond from the start and its door stayed locked (#400), Bazaar's jet stood
still in its ending, Parkhaus's BMW did not back out, and City's tank kept its
shells in Bond's hands.

Every list of every setup goes through the production binder
(gevrRomAiPrepareSetup, as gevr_setup.c calls it) and its kept hooks run through
the production poke code (gevr_footsteps.c), as chrai.c's TRYFindCover runs them
(footsteps_native.c's TND branch). This checks that the game's hooks stay and
work, and that every hook it drops is memory reviewed as Girl Power Mode's: a
hook of a new kind fails here until it is ported or reviewed. No ROM is in the
repo: set GEVR_TND64_ROM to the player's own Tomorrow Never Dies 64 Expanded
06-22 .z64 (gevr_run_tests.py does).
"""
import os
import re
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import test_romcampaign as rc  # noqa: E402
import test_footsteps as fs  # noqa: E402

ROOT = rc.ROOT
FILES = 0x252C4   # the file table in the data segment, as GoldenEye has it

# The pokes it drops: its Girl Power Mode's own memory and Bond's fields that mode
# sets, as Dab's Mod drops them (geconvert.c tndHookConvert). Reviewed 2026-12-04.
GIRL_POWER = [
    (0x8004E5F0, 0x8004E800, "its mode's own switches and timers"),
    (0x80054FF8, 0x8005501C, "its mode's bonus words"),
    (0x80030AF0, 0x80030AF4, "its mode's counter"),
    (0x80044DD4, 0x80044DD8, "its clock"),
    (0x80075D08, 0x80075D0C, "the setup's paths (Dab: not converted)"),
]
GIRL_POWER_PLAYER = {0x0DC: "health", 0x0E0: "armour", 0x0E4: "old health", 0x148: "its speed",
                     0x41C: "outfit", 0x48C: "its mode's word", 0x494: "its mode's word"}


def prop_words():
    """gevr_setup.c's n64_prop_words: each record type's N64 size in words."""
    src = (ROOT / "port/src/gevr_setup.c").read_text(encoding="utf-8")
    body = src[src.index("static int n64_prop_words"):]
    body = body[body.index("{", body.index("words[]")) + 1:body.index("};")]
    body = re.sub(r"/\*.*?\*/", "", body)
    words = [int(x, 0) for x in re.findall(r"0x[0-9a-fA-F]+|\d+", body)]
    assert len(words) == 49, len(words)
    return words


def setups(rom):
    """Each solo setup of the cartridge: (name, file bytes, record starts and the end, [(list id, bytes)])."""
    d = rc.window(rom, dict(pieces=[]))
    words = prop_words()
    rows = 0
    while struct.unpack_from(">I", d, FILES + 12 * rows)[0] == rows:
        rows += 1
    out = []
    for k in range(1, rows - 1):
        _, nptr, addr = struct.unpack_from(">III", d, FILES + 12 * k)
        nxt = struct.unpack_from(">I", d, FILES + 12 * (k + 1) + 8)[0]
        name = rc.cstr(d, nptr)
        if not name.startswith("Usetup"):
            continue
        s = zlib.decompressobj(-15).decompress(rom[addr + 2:nxt])
        hdr = struct.unpack_from(">10I", s, 0)
        starts, at = [], hdr[3]
        while at and at + 4 <= len(s):
            kind = s[at + 3]
            n = words[kind] if kind < len(words) else 0
            if not n or at + 4 * n > len(s):
                break
            starts.append(at)
            at += 4 * n
            if kind == 48:
                break
        starts.append(at)
        table, lists, i = hdr[5], [], 0
        ptrs = []
        while table + 8 * (i + 1) <= len(s):
            p, lid = struct.unpack_from(">II", s, table + 8 * i)
            ptrs.append(p)
            i += 1
            if not p:
                break
            lists.append((p, lid))
        # as gevr_setup.c copies them: each to the next list's start, or the file's end
        cut = [(lid, s[p:min([q for q in ptrs if q > p] + [len(s)])]) for p, lid in lists]
        out.append((name, s, starts, cut))
    return out


def hooks(body, lens):
    """The hooks a list runs: (arg, text) of each 2B FB-FE, to its end (0x04)."""
    found, at = [], 0
    while at < len(body):
        op = body[at]
        if op >= 253:
            break
        n = lens[op] or body.index(b"\0", at + 1) - at + 1
        if op == 0x2B and 0xFB <= body[at + 1] <= 0xFE:
            text = body[at + 3:body.index(b"\0", at + 3)].decode("latin1") if body[at + 2] == 0xAD else ""
            found.append((body[at + 1], text))
        if op == 4:
            break
        at += n
    return found


def is_game(arg, text):
    """Dab's four kinds: the take of an item, Bond's right hand, a setup record (a check, a move)."""
    return arg == 0xFC or arg == 0xFE and (text.startswith("8007A0B0+P00000870+E") or text.startswith("80075D0C+P"))


def girl_power(arg, text):
    if arg in (0xFB, 0xFD):
        return True   # its kill and its copies: all its mode's (Dab drops them too)
    m = re.match(r"([0-9A-F]{8})(?:\+P([0-9A-F]{8}))?", text)
    if not m:
        return False
    base = int(m.group(1), 16)
    if base == 0x8007A0B0:
        return m.group(2) is not None and int(m.group(2), 16) in GIRL_POWER_PLAYER
    return any(lo <= base < hi for lo, hi, _ in GIRL_POWER)


def main():
    path = os.environ.get("GEVR_TND64_ROM")
    if not path or not Path(path).is_file():
        print("SKIP: set GEVR_TND64_ROM to a Tomorrow Never Dies 64 Expanded 06-22 .z64 to check its hooks")
        return
    rom = Path(path).read_bytes()
    lens = fs.ai_lengths()
    every = setups(rom)
    bad = []

    def check(cond, what):
        if not cond:
            bad.append(what)

    # the cartridge's own hooks, sorted
    game, dropped, unknown, checks = [], 0, [], {}
    for name, _, starts, lists in every:
        for lid, body in lists:
            for arg, text in hooks(body, lens):
                if is_game(arg, text):
                    game.append((name, lid, arg, text))
                    if "+E" in text and text.startswith("80075D0C"):
                        checks[name] = checks.get(name, 0) + 1
                elif girl_power(arg, text):
                    dropped += 1
                else:
                    unknown.append("%s %04x 2B %02X %s" % (name, lid, arg, text))
    check(not unknown, "hooks of no reviewed kind (port them, or review them as Girl Power Mode's):\n  "
          + "\n  ".join(unknown[:20]))

    listing = Path(tempfile.mkdtemp(prefix="gevr-tnd-hooks-")) / "lists.txt"
    with open(listing, "w", encoding="latin1") as f:
        for name, s, starts, lists in every:
            f.write("S %s %s\n" % (name, s.hex()))
            f.write("R %d %s\n" % (len(starts) - 1, " ".join(map(str, starts))))
            for lid, body in lists:
                f.write("L %x %s\n" % (lid, body.hex()))
    exe = rc.build("port/tests/footsteps_native.c", ("src/game/gevr_footsteps.c",))
    out = subprocess.run([str(exe), path, "2", str(listing)], capture_output=True, text=True, check=True).stdout
    keep, hand, nudge, take, goto, lists = [], [], {}, [], {}, 0
    unmapped = [line for line in out.splitlines() if "is no memory the port has" in line]
    for line in out.splitlines():
        f = line.split()
        if f[:2] == ["tnd", "keep"]:
            keep.append((f[2], int(f[3], 16), int(f[4], 16), f[5] if len(f) > 5 else ""))
        elif f[:2] == ["tnd", "hand"]:
            hand.append((f[2], int(f[3], 16), int(f[4]), int(f[5])))
        elif f[:2] == ["tnd", "nudge"]:
            nudge[f[2]] = (int(f[3]), tuple(float(x) for x in f[4:7]))
        elif f[:2] == ["tnd", "take"]:
            take.append((f[2], int(f[3])))
        elif f[:2] == ["tnd", "goto"]:
            goto[f[2]] = goto.get(f[2], 0) + int(f[4])
        elif f[:2] == ["tnd", "lists"]:
            lists = int(f[2])

    check(lists == sum(len(x[3]) for x in every) and lists > 300, "every list through the binder: %d" % lists)
    # what stays is the game's, all of it but the record checks (decided by the binder)
    want = [(n, lid, arg) for n, lid, arg, text in game if not ("+E" in text and text.startswith("80075D0C"))]
    check(sorted(want) == sorted((n, lid, arg) for n, lid, arg, _ in keep),
          "kept hooks: want %s, kept %s" % (want, [(n, lid, arg, t) for n, lid, arg, t in keep]))
    check(not unmapped, "kept hooks on memory the port lacks:\n  " + "\n  ".join(unmapped[:10]))

    # Party (#400): the bouncer lets Bond in with nothing drawn, his fists, the watch laser or the phone
    party = [h for h in hand if h[0] == "UsetuparkZ"]
    check(len(party) == 5 and all(held == 4 and other == -1 for _, _, held, other in party),
          "Party's bouncer checks Bond's right hand (label 4 when it holds the item, none for a gun): %s" % party)
    original = sorted(int(t[20:28], 16) for n, _, arg, t in game if n == "UsetuparkZ" and arg == 0xFE)
    check(original == [0, 1, 0x17, 0x1E, 0x1F], "Party's five items in the cartridge: %s" % original)
    check(len(hand) == len(party), "Bond's right hand is checked only in Party: %s" % hand)

    # Bazaar's jet rolls down the runway (20 a tick on z), Parkhaus's BMW backs out (0.75 a tick);
    # each list first checks the record is the one it placed (true of the file: a GotoNext)
    jet = nudge.get("UsetupdamZ")
    check(jet is not None and jet[1] == (0.0, 0.0, 40.0), "Bazaar's jet, two ticks: %s" % (jet,))
    bmw = nudge.get("UsetupsiloZ")
    check(bmw is not None and sorted(bmw[1]) == [-1.5, 0.0, 0.0], "Parkhaus's BMW, two ticks: %s" % (bmw,))
    for name, (index, _) in nudge.items():
        s, starts = next((x[1], x[2]) for x in every if x[0] == name)
        check(0 <= index < len(starts) - 1 and starts[index + 1] - starts[index] >= 0x64,
              "%s moves an object record (index %d)" % (name, index))
    check(goto == checks and sum(checks.values()) == 2,
          "record checks decided as GotoNexts: %s, the cartridge has %s" % (goto, checks))

    # City's tank: its shells taken from Bond while he rides it
    check(len(take) == 1 and take[0][1] == 1, "the item take runs: %s" % take)

    if bad:
        print("\n".join(bad))
        print("FAIL: Tomorrow Never Dies 64's hooks, %d mismatches" % len(bad))
        sys.exit(1)
    print("PASS: Tomorrow Never Dies 64's hooks: Party's bouncer reads Bond's right hand (#400), Bazaar's jet and "
          "Parkhaus's BMW move, City's tank takes its shells, and its %d other hooks are Girl Power Mode's (%d lists)"
          % (dropped, lists))


if __name__ == "__main__":
    main()
