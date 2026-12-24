# gevr_run_tests: hosts on the game's port
"""A level script's AI list ids, played in the game (report 4f291d40, #89).

GoldenEye: Tower Project 1.0 (GEVR_TOWER_PATCH) adds a 19th global AI list, 00fd, in the
retail table's end row. Its Runway (stage 35) has a background list that waits for chr 16
to die, sets its return list to 0001 and jumps to 00fd, which returns. 0.6.4 bound only the
global ids GoldenEye has, so the jump found no list and the co-op host read its next
command at address 0.

1. The player's import of the Tower zip (test_anim_table_play.import_pack).
2. Retail Dam, one copy, with an imported hack's fallbacks (GEVR_TEST_HACK_FALLBACK; plain
   GoldenEye stops there as v0.6.4 did): a guard runs a list of its own that jumps to a list no table holds
   (cheat hook "chrjump<chr>x<id>", 0300), returns to one (0301, "...r") and jumps to 00fd,
   which GoldenEye lacks: each is logged once, the guard's AI stops, and the game plays on.
   The stage's own lists name no list the tables lack (chrai.c gevrAiListAudit).
3. Tower's Runway, one copy: the binder adds 00fd, no list names a missing one, and with
   the guards killed (cheat hook "kill") the background list jumps to 00fd, finds it and
   returns to 0001 (cheat hook "jumptrace"); the game plays on 10 s past it.
4. The same in co-op, two copies (tools/gevr_coop_playtest.py --scenario hacklist).
Windows hidden and silent; nothing goes online (127.0.0.1, GEVR_TEST_LOOPBACK).
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from test_split_playtest import find_build, find_rom
from test_anim_table_play import TOWER_PACK, drive, hack_kept, import_pack

ROOT = Path(__file__).resolve().parents[2]

MISSING = (0x0300, 0x0301, 0x00fd)   # a jump, a return, and Tower's own list, all absent from GoldenEye
JUMPED_RX = re.compile(r'hack data: chr (-?\d+) jumped to AI list (\w+), which neither the stage nor the global table holds; '
                       r'its AI stops')
NAMES_RX = re.compile(r'hack note: AI list \w+ names AI list \w+')   # the load audit: a note (chrai.c)
JUMP_RX = re.compile(r'jumptrace: (chr|object) (-?\d+) (switches to|returns to) AI list (\w+) \((found|missing)\)')


def retail_guard(build, rom, folder):
    """retail Dam: a guard told to jump to 0300, return to 0301 and jump to 00fd"""
    state = {"at": 0.0, "n": 0}

    def step(log, cheat):
        now = time.time()
        if now - state["at"] < 2.0:
            return False
        state["at"] = now
        chr_ = re.findall(r'cheathook: chrs: chr (\d+) body \d+ list \S+ \+\d+ at .*, alive, alpha 255', log)
        if "chosen" not in state:
            if chr_:
                state["chosen"] = chr_[0]
            else:
                cheat("invincible chrs")
            return False
        c = state["chosen"]
        plan = ["chrjump%sx%d" % (c, MISSING[0]), "chrjump%sx%dr" % (c, MISSING[1]),
                "chrjump%sx%d" % (c, MISSING[2]), "where"]
        if state["n"] < len(plan):
            cheat(plan[state["n"]])
            state["n"] += 1
            return False
        return "cheathook: where:" in log

    code, done, log = drive(build, rom, folder, 60, step, hack_fallback=True)   # plain GoldenEye stops (v0.6.4)
    return code, done, log, state.get("chosen")


def tower_runway(build, rom, folder, pack):
    """Tower's Runway alone: the guards killed, the background list's jump traced"""
    state = {"seen": None}

    def step(log, cheat):
        if "cheathook: jumptrace 1" not in log:
            cheat("jumptrace invincible")
            return False
        if "cheathook: kill" not in log:
            cheat("kill100000")
            return False
        if state["seen"] is None and re.search(r'jumptrace: \w+ -?\d+ switches to AI list 00fd', log):
            state["seen"] = time.time()
        if state["seen"] and time.time() - state["seen"] > 10:
            cheat("where")
            return True
        return False

    return drive(build, rom, folder, 90, step, pack=pack, stage="35")


def main():
    build, rom = find_build(), find_rom()
    need = [v for v in ("GEVR_GE_ROM", "GEVR_TOWER_PATCH") if not os.environ.get(v)]
    if not build or not rom or need:
        print("FAIL: needs a PC build, the ROM and GoldenEye Tower.zip (%s; tools/gevr_run_tests.py sets them)"
              % ", ".join(need or ["GEVR_PC_BUILD"]))
        return 1
    temp = Path(tempfile.mkdtemp(prefix="gevr-ai-lists-play-"))
    failed = []

    def check(name, ok, detail=""):
        print(("PASS " if ok else "FAIL ") + name + (" (%s)" % detail if detail else ""), flush=True)
        if not ok:
            failed.append(name)

    # 1. the player's import
    (temp / "import").mkdir()
    r, pack = import_pack(temp / "import")
    check("1. the game's picker installs the Tower zip's xdelta as the report's pack",
          r.returncode == 0 and (pack / "mod.json").is_file(), (r.stdout + r.stderr).strip()[-300:])

    # 2. retail: jumps to lists no table holds
    code, done, log, chosen = retail_guard(build, rom, temp / "retail")
    check("2. a retail Dam guard is chosen and every step ran", bool(chosen) and done, "chr %s" % chosen)
    jumped = {(c, int(i, 16)) for c, i in JUMPED_RX.findall(log)}   # the game's log and its output both carry it
    check("2. a jump, a return and 00fd to lists no table holds are each logged",
          jumped == {(chosen, i) for i in MISSING}, str(sorted((c, "%04x" % i) for c, i in jumped)))
    check("2. retail Dam's own lists name no list the tables lack", not NAMES_RX.search(log),
          str(NAMES_RX.findall(log)[:3]))
    check("2. the game plays on and quits cleanly", code == 0 and "FATAL" not in log, "exit %s" % code)

    # 3. Tower's Runway, one copy
    if (pack / "mod.json").is_file():
        code, done, log = tower_runway(build, rom, temp / "tower", pack)
        check("3. the pack plays", "mods: built %s's cartridge" % TOWER_PACK in log)
        check("3. the binder adds the hack's global AI list 00fd",
              "rom: global AI list 00fd is the hack's own" in log and "rom: 1 global AI lists added from the hack" in log)
        check("3. no list names one the tables lack", not NAMES_RX.search(log), str(NAMES_RX.findall(log)[:3]))
        check("3. it plays as the imported hack throughout", *hack_kept(temp / "tower", pack))
        hits = JUMP_RX.findall(log)
        who = next((h[1] for h in hits if h[3] == "00fd"), None)
        seq = [h[2:] for h in hits if h[1] == who]
        at = seq.index(("switches to", "00fd", "found")) if ("switches to", "00fd", "found") in seq else -1
        check("3. the background list jumps to 00fd, finds it and returns to 0001",
              at >= 0 and ("returns to", "0001", "found") in seq[at:], "%s: %s" % (who, seq[:4]))
        check("3. nothing jumps to a list no table holds", not JUMPED_RX.search(log), str(JUMPED_RX.findall(log)[:3]))
        check("3. it plays on 10 s past it and quits cleanly", done and code == 0 and "FATAL" not in log,
              "exit %s" % code)

        # 4. co-op: the host runs the background list, the client plays on beside it
        r = subprocess.run([sys.executable, str(ROOT / "tools/gevr_coop_playtest.py"), str(build),
                            "--rom", str(rom), "--rom-pack", str(pack), "--level", "35",
                            "--scenario", "hacklist", "--timeout", "400", "--work", str(temp / "hacklist")],
                           capture_output=True, text=True, errors="replace")
        tail = [l for l in r.stdout.splitlines() if re.search(r"^(PASS|FAIL) |NOT OK|checks passed", l)]
        check("4. co-op hacklist", r.returncode == 0, "; ".join(tail[-10:]) or r.stderr[-400:])
    else:
        check("3. Tower's Runway played", False, "no pack")

    if failed:
        print("run folder kept: %s" % temp)
    else:
        shutil.rmtree(temp, ignore_errors=True)
    print("FAIL" if failed else "PASS: every global AI list a hack declares is bound, and a jump to one no table "
          "holds is logged and stops that AI, alone and in co-op")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
