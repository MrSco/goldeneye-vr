"""A hack's animation tables: every animation it declares gets a slot, and an id a
script names that the table does not hold is turned away, not read.

Reports 3abf6bed/46430b0d (#439): a hack with 210 guard animations (GoldenEye has 183)
had only 8 spare slots. Its cutscene's AI_PlayAnimation asked for id 191 and up:
191 read the end marker, 192 on the aircraft table after it, and the game crashed in
modelConstrainOrWrapAnimFrame. The aircraft table had no spare slots at all.

1. anim_table_native.c runs the binder's readAnimTable (gevr_romcampaign.c) on fake
   tables and the real initanitable.c over a fake animation segment (no ROM data):
   GoldenEye alone, Mario Characters' 186 and 3, the report's 210 and 3, 256 and 8,
   the caps, and tables longer than the caps. Every animation reaches its own record,
   gevrAnimTable1Has/2Has accept each, and every other id from -2 to 65535 (a null
   row, the end marker, past the table) is refused. Past a cap the binder says so.
2. The class: every read of animation_table_ptrs1/2 in the game's code at an index
   that is not a constant is listed below with what bounds it. A new one fails here
   until it is guarded and listed.
test_anim_table_play.py plays it in the game: a retail guard told to play such ids.
"""
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

from gevr_testcc import host_libc, sanitize
from test_reinforcements import block

ROOT = Path(__file__).resolve().parents[2]

# (guard records, aircraft records) the hack's tables hold
CASES = [(186, 3), (210, 3), (256, 8), (1024, 16), (1100, 20)]

# every read of the tables at an index that is not a constant, and what bounds it
BOUNDED = {
    ("src/game/initanitable.c", "animation_table_ptrs1[ge1]"): "the loader's walk to GoldenEye's end marker",
    ("src/game/initanitable.c", "animation_table_ptrs2[ge2]"): "the loader's walk to GoldenEye's end marker",
    ("src/game/initanitable.c", "animation_table_ptrs1[i]"): "i < GoldenEye's rows",
    ("src/game/initanitable.c", "animation_table_ptrs2[i]"): "i < GoldenEye's rows",
    ("src/game/initanitable.c", "animation_table_ptrs1[ge1 + i]"): "i < the slots left before the end marker",
    ("src/game/initanitable.c", "animation_table_ptrs2[ge2 + i]"): "i < the slots left before the end marker",
    ("src/game/chraction.c", "animation_table_ptrs1[animID]"): "gevrAnimTable1Has(animID) first",
    ("src/game/chrai.c", "animation_table_ptrs2[anim_id]"): "gevrAnimTable2Has(anim_id) first",
    ("src/game/chr.c", "animation_table_ptrs1[g_AnimationTablePointerCountRelated]"):
        "the debug walk, kept between 0 and the end marker",
    ("src/game/chr.c", "animation_table_ptrs1[g_AnimationTablePointerCountRelated+1]"):
        "the debug walk, kept between 0 and the end marker",
    ("port/src/net/net_coop.c", "animation_table_ptrs1[i]"): "a walk to the end marker",
    ("src/game/bondview2.c", "animation_table_ptrs1[k]"): "the test hook's walk to the end marker",
    ("src/game/front.c", "animation_table_ptrs1[intro_animation_table[randomly_selected_intro_animation]"):
        "the intro's compiled table of GoldenEye's ids (no hack binds it)",
}


def build(folder):
    campaign = (ROOT / "port/src/gevr_romcampaign.c").read_text(encoding="utf-8")
    binder = "\n".join(block(campaign, s) for s in (
        "static uint32_t be32at(", "static const uint8_t *atVram(", "static int readAnimTable("))
    fixture = (ROOT / "port/tests/anim_table_native.c").read_text(encoding="utf-8")
    source = folder / "anim_table_native.c"
    source.write_text(fixture.replace("/* INSERT_BINDER */", binder), encoding="utf-8")
    exe = folder / "anim_table_native.exe"
    cc = shutil.which("gcc") or "gcc"
    args = [cc, "-O1", "-g", "-fms-extensions", "-Wno-builtin-declaration-mismatch", *host_libc(),
            *sanitize("-fsanitize=address,undefined", "-fno-sanitize-recover=all", cc=cc)]
    args += ["-D" + v for v in ("GEVR=1", "PLATFORM_64BIT=1", "_LANGUAGE_C=1", "VERSION=2", "VERSION_US=1", "LANG_US=1")]
    args += ["-I" + str(ROOT / v) for v in (".", "port/include", "include", "src", "src/game", "port/src")]
    args += [str(source), str(ROOT / "src/game/initanitable.c"), str(ROOT / "port/src/gevr_romswap.c"), "-o", str(exe)]
    subprocess.run(args, check=True, cwd=ROOT)
    return exe


def run(exe, *argv):
    r = subprocess.run([str(exe), *argv], capture_output=True, text=True)
    checks = re.findall(r"^check (\S+) (ok|FAIL) (.*)$", r.stdout, re.M)
    return r.returncode, checks, r.stdout


def class_guard():
    """every index into the tables that is not a constant, against BOUNDED"""
    found, unlisted = set(), []
    for path in sorted(list((ROOT / "src").rglob("*.c")) + list((ROOT / "port/src").rglob("*.c"))):
        rel = path.relative_to(ROOT).as_posix()
        text = path.read_text(encoding="utf-8", errors="replace")
        for m in re.finditer(r"animation_table_ptrs[12]\[([^\]]*)\]", text):
            if re.fullmatch(r"\s*(\d*|ANIM_\w+)\s*", m.group(1)):   # a constant, or a declaration's []
                continue
            key = (rel, m.group(0))
            found.add(key)
            if key not in BOUNDED:
                line = text.count("\n", 0, m.start()) + 1
                unlisted.append("%s:%d %s" % (rel, line, m.group(0)))
    return found, unlisted


def main():
    failed = []

    def check(name, ok, detail=""):
        print(("PASS " if ok else "FAIL ") + name + (" (%s)" % detail if detail else ""), flush=True)
        if not ok:
            failed.append(name)

    folder = Path(tempfile.mkdtemp(prefix="gevr-anim-table-"))
    exe = build(folder)
    runs = [("GoldenEye alone", ("retail",))] + [
        ("%d guard and %d aircraft animations" % c, ("hack", str(c[0]), str(c[1]))) for c in CASES]
    for name, argv in runs:
        code, checks, out = run(exe, *argv)
        bad = [c for c in checks if c[1] != "ok"]
        check(name, code == 0 and checks and not bad, "; ".join("%s: %s" % (c[0], c[2]) for c in (bad or checks)))
        if code or bad:
            print("\n".join(out.splitlines()[-30:]))

    # the guards are where the scripts' ids are read
    action = (ROOT / "src/game/chraction.c").read_text(encoding="utf-8")
    perform = block(action, "void chrlvPerformAnimationForActor(ChrRecord *self")
    check("chrlvPerformAnimationForActor asks gevrAnimTable1Has before it reads the table",
          "gevrAnimTable1Has(animID)" in perform
          and perform.index("gevrAnimTable1Has(animID)") < perform.index("animation_table_ptrs1[animID]"))
    ai = (ROOT / "src/game/chrai.c").read_text(encoding="utf-8")
    at = ai.index("AiPlayAnimationRecord *ai")   # the command itself, not its size's case
    play = ai[at:ai.index("case AI_IFPlayingAnimation:", at)]
    check("AI_PlayAnimation asks gevrAnimTable2Has before it reads the aircraft's table",
          "gevrAnimTable2Has(anim_id)" in play
          and play.index("gevrAnimTable2Has(anim_id)") < play.index("animation_table_ptrs2[anim_id]"))

    found, unlisted = class_guard()
    check("every read of the tables at a script's or loop's index is bounded", not unlisted,
          "not listed in test_anim_table.py BOUNDED: " + ", ".join(unlisted) if unlisted else "%d reads" % len(found))
    stale = [k for k in BOUNDED if k not in found]
    check("the list names only reads that are there", not stale, ", ".join("%s %s" % k for k in stale))

    if failed:
        print("run folder kept: %s" % folder)
    else:
        shutil.rmtree(folder, ignore_errors=True)
    print("FAIL" if failed else "PASS: a hack's animation tables bind whole, and ids they lack are refused")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
