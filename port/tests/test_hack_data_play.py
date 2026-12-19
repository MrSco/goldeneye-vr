"""Broken hack data of every kind, played in one game: no fatal, one line of its kind each.

A hack's ROM data can name what GoldenEye's tables lack: animations, AI lists, music
tracks and slots, text ids, prop models, characters, pads, texture formats, RDP loads past
TMEM or the vertex buffer. The cartridge reads past its tables or carries on with what it
finds; 0.6.4 stopped with a fatal error or crashed. Each site now keeps playing with the
N64's fallback (or a stand-in where the cartridge has none) and logs one line (system.h):
"hack data: " where the port stands something in, which ends an imported hack's session
(gevr_modpack.h); "hack note: " where it does what the cartridge or the RDP does (a texture
format read as the RDP reads it), which plays on; and plain "music: " for a script's music
slot past the four, which a retail script could ask for too.

Retail Dam, one hidden, silent copy, with an imported hack's fallbacks (GEVR_TEST_HACK_FALLBACK:
GoldenEye and the built-in campaigns stop where v0.6.4 did, test_hack_reports.py f) and
GEVR_TEST_BAD_SETUP set (prop.c gevrTestBadSetup):
the first prop's model is past the prop table, the first guard's body and the second's head
are past the character table, and the third guard's pad is past the pads. Then the cheat
hooks ask, as a hack's scripts and display lists would, for a text id past the banks and
one in a bank not loaded ("langget"), music slot 7 ("tune7"), animation 9999 and AI list
0321 for a guard ("chranim", "chrjump"), a texture in format 7 ("texfmt7x16") and TMEM,
vertex and tile loads GoldenEye never makes ("rdppast").

1. Each is exactly one line of its kind naming it, and there are no others.
2. The game keeps ticking after them all (the "where" hook answers) and quits cleanly.
3. The same spoiled setup in an imported hack's run (Store, GEVR_STORE_PATCH): its first
   "hack data:" line ends the run once, the game restarts to GoldenEye, and the saved
   campaign is GoldenEye's. The restart inherits GEVR_TEST_BAD_SETUP, so GoldenEye loads
   the same spoiled setup: it stops with v0.6.4's fatal, no "hack data:" line (owner
   2026-12-19: only an imported hack plays on; system.h sysFatalUnlessHack).
"""
import os
import re
import shutil
import sys
import tempfile
import time
from pathlib import Path

from test_split_playtest import find_build, find_rom
from test_anim_table_play import drive, import_pack

EXPECT = [
    ("a prop's model past the prop table", r'hack data: setup object \d+ \(type \d+\) is model \d+, past the \d+ props; it is left out'),
    ("a guard's body past the characters", r'hack data: guard -?\d+ \(setup object \d+\) has body \d+, past the \d+ characters; body \d+ stands in'),
    ("a guard's head past the characters", r'hack data: guard -?\d+ \(setup object \d+\) has head \d+, past the \d+ characters; head -?\d+ stands in'),
    ("a guard's pad past the pads", r'hack data: guard -?\d+ \(setup object \d+\) stands at pad 9999, past the stage\'s \d+ pads; it is left out'),
    ("a text id past the banks", r'hack data: text 0x7FFF0 \(bank 511, entry 1008\) is past the text banks; an empty string stands in'),
    ("a text id in a bank not loaded", r'hack data: text 0x8805 \(bank 34, entry 5\) asks for a bank that is not loaded; an empty string stands in'),
    ("music slot 7", r'music: slot 7 asked for by a level script; there are 4 \(0-3\), so it is ignored'),
    ("animation 9999", r'hack data: chr -?\d+ asked for animation 9999, which the table does not hold; skipped'),
    ("AI list 0321", r'hack data: chr -?\d+ jumped to AI list 0321, which neither the stage nor the global table holds; its AI stops'),
    ("texture format 7", r'hack note: texture format 7 at 16 bits in tile 0 \(TLUT off\), which GoldenEye never draws'),
    ("a TLUT load past the palette", r'hack data: a TLUT load of 256 colours at TMEM 384 runs past the palette'),
    ("a vertex load past the buffer", r'hack data: a display list loads 200 vertices at 0; the vertex buffer holds 128'),
    ("a tile no list declared", r'hack note: texture format RGBA at 4 bits in tile 6 \(TLUT off\), which GoldenEye never draws; drawn as the RDP reads it, as I4'),
]


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print("FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM; tools/gevr_run_tests.py sets them)")
        return 1
    temp = Path(tempfile.mkdtemp(prefix="gevr-hack-data-play-"))
    failed = []

    def check(name, ok, detail=""):
        print(("PASS " if ok else "FAIL ") + name + (" (%s)" % detail if detail else ""), flush=True)
        if not ok:
            failed.append(name)

    state = {"at": 0.0, "n": 0, "done": None}

    def step(log, cheat):
        now = time.time()
        if now - state["at"] < 1.5:
            return False
        state["at"] = now
        if "chosen" not in state:
            alive = re.findall(r'cheathook: chrs: chr (\d+) body \d+ list \S+ \+\d+ at .*, alive, alpha 255', log)
            if alive:
                state["chosen"] = alive[0]
            else:
                cheat("invincible chrs")
            return False
        c = state["chosen"]
        plan = ["langget7fff0", "langget8805", "tune7", "chranim%sx9999" % c, "chrjump%sx%d" % (c, 0x0321),
                "texfmt7x16", "rdppast"]
        if state["n"] < len(plan):
            cheat(plan[state["n"]])
            state["n"] += 1
            return False
        if state["done"] is None:
            state["done"] = now
            return False
        if now - state["done"] > 5:
            cheat("where")
            return True
        return False

    os.environ["GEVR_TEST_BAD_SETUP"] = "1"
    try:
        code, done, _ = drive(build, rom, temp / "dam", 120, step, hack_fallback=True)
    finally:
        os.environ.pop("GEVR_TEST_BAD_SETUP", None)
    log = (temp / "dam" / "gevr.log").read_text(errors="replace")
    lines = re.findall(r'hack (?:data|note): .*|music: slot \d+ .*', log)
    check("0. the setup was spoiled and every hook ran", "testhook: setup spoiled" in log and state["n"] == 7,
          "%d of 7 hooks" % state["n"])
    claimed = set()
    for name, rx in EXPECT:
        hits = [i for i, l in enumerate(lines) if re.search(rx, l)]
        claimed.update(hits)
        check("1. %s is one line" % name, len(hits) == 1, "%d lines" % len(hits))
    others = [l for i, l in enumerate(lines) if i not in claimed]
    check("1. no other line of these kinds", not others, "; ".join(others[:3]))
    where = log.rfind("cheathook: where:")
    check("2. the game keeps ticking after them all", where > max(log.rfind(l) for l in lines) if lines else False)
    check("2. it quits cleanly", done and code == 0 and "FATAL" not in log, "exit %s" % code)

    # 3. an imported hack's run: a real site's "hack data:" line ends it, once
    if not os.environ.get("GEVR_STORE_PATCH"):
        check("3. Store's zip (GEVR_STORE_PATCH; tools/gevr_run_tests.py sets it)", False)
    else:
        r, store = import_pack(temp / "import", "GEVR_STORE_PATCH")
        check("3. the picker installs Store", r.returncode == 0 and (store / "mod.json").is_file(),
              (r.stdout + r.stderr).strip()[-300:])
        os.environ["GEVR_TEST_BAD_SETUP"] = "1"
        try:
            code, done, _ = drive(build, rom, temp / "hack", 45, lambda log, cheat: False, pack=store)
        finally:
            os.environ.pop("GEVR_TEST_BAD_SETUP", None)
        read = lambda name: (temp / "hack" / name).read_text(errors="replace") \
            if (temp / "hack" / name).is_file() else ""
        # the stop starts a new copy of the game and the first exits (with no "shutdown"
        # line), so drive returns while the new one plays: wait for it to quit on the same
        # script, its "shutdown" line
        until = time.time() + 120
        while (read("gevr.prev.log") + read("gevr.log")).count(" shutdown") < 1 and time.time() < until:
            time.sleep(1)
        # the stop starts the game again, which goes on in the same log (gevr.prev.log keeps
        # older runs): the restart's own "version:" line divides the two
        log, vr, ini = read("gevr.prev.log") + read("gevr.log"), read("vr_debug.txt"), read("goldeneye-vr.ini")
        starts = [m.start() for m in re.finditer(r'^\S+ \S+ version: ', log, re.M)]
        first, later = (log[:starts[1]], log[starts[1]:]) if len(starts) >= 2 else (log, "")
        data = re.findall(r'hack data: .*', first)
        check("3. the hack's run logs a spoiled object as hack data",
              "mods: community ROM hack run: " in first and data and any(re.search(rx, data[0]) for _, rx in EXPECT[:4]),
              data[0] if data else "no line")
        stops = re.findall(r'hack stop: .*unsupported hack data; ending the run', vr)
        check("3. its first hack data line ends the run, once, with the notice",
              len(stops) == 1 and vr.count("notice: a community ROM hack stopped") == 1, "%d stops" % len(stops))
        check("3. the game starts again as GoldenEye, saved",
              len(starts) == 2 and "mods: community ROM hack run" not in later and "mods: playing rom-" not in later
              and not re.search(r'^CampaignMod=\S', ini, re.M), "%d starts; ini CampaignMod %s" % (
                  len(starts), (re.findall(r'^CampaignMod=.*', ini, re.M) or ["none"])[0]))
        check("3. the hack's run ends cleanly", code == 0 and "FATAL" not in first, "exit %s" % code)
        check("3. the restart, GoldenEye on the same spoiled setup, stops with v0.6.4's fatal",
              re.search(r'FATAL: guard 0 \(setup object \d+\) has body \d+, past the \d+ characters', later)
              is not None and "hack data:" not in later,
              (re.findall(r'FATAL: .*', later) or ["no fatal"])[0])

    if failed:
        print("run folder kept: %s" % temp)
    else:
        shutil.rmtree(temp, ignore_errors=True)
    print("FAIL" if failed else "PASS: broken hack data of every kind plays on, one hack data line each")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
