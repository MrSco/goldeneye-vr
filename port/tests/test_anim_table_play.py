# gevr_run_tests: hosts on the game's port
"""A level script's animation ids, played in the game (reports #87/#88, #439).

GoldenEye: Tower Project 1.0 (an xdelta in a zip, GEVR_TOWER_PATCH) has 210 guard
animations; GoldenEye has 183 and 0.6.4 had 8 spare slots. Its stage 33 (Dam's slot)
opens on a cutscene whose list plays 189-192: 0.6.4 read 191 past the table and
crashed, on the host and then on the co-op client that took the match over.

1. The player's import: the zip goes through the game's own picker code
   (gevrRomHackImport, as test_romimport_pack builds it) and makes the pack the
   reports played (rom-f38f3435efed5339a70329efef3b).
2. Retail Dam, one copy, with an imported hack's fallbacks (GEVR_TEST_HACK_FALLBACK; plain
   GoldenEye stops there as v0.6.4 did, test_hack_reports.py f): a guard runs a list of
   PlayAnimation, Yield and EndList (cheat hook "chranim<chr>x<id>") through chrai.c. id 1
   plays; a null row (50), the end marker (183), past the table (300, 1025) and 65535 are
   each skipped and logged, the guard keeps the animation it had, and the game plays on.
3. Tower's stage 33, one copy: the binder's 210 records all get a slot (no "have no
   slot"), the cutscene's list plays 189-192 from the table (cheat hook "animtrace"),
   nothing is skipped, and the game plays on 15 s past it.
4. The same in co-op, two copies (tools/gevr_coop_playtest.py --scenario cutscene),
   and with the host's game ending at the hack's first own animation: the client
   takes the match over and plays 191 and 192 itself (cutscenehostleave).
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

from test_boot_straight import prepare, logs
from test_split_playtest import find_build, find_rom
import test_romcampaign

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import gevr_romhack as rh  # noqa: E402

TOWER_PACK = "rom-f38f3435efed5339a70329efef3b"   # the CampaignMod of reports 3abf6bed/46430b0d
BAD_IDS = (50, 183, 300, 1025, 65535)   # a null row, the end marker, past the table, past the cap, the most
ANIM_RX = re.compile(r'animtrace: chr -?\d+ plays (\d+) \((held|not held)\)')
SKIP_RX = re.compile(r'hack data: chr (-?\d+) asked for animation (-?\d+), which the table does not hold; skipped')


def import_pack(work, env="GEVR_TOWER_PATCH", choice=None):
    """a hack's zip as its players download it (the Tower zip by default) through the game's
    picker, choice the patch picked when it holds several: (the picker's run, the pack folder)"""
    exe = test_romcampaign.build("port/tests/romimport_pack_native.c",
                                 extra=("port/src/gevr_modpack.c", "port/src/gevr_sha256.c", "port/src/gevr_patch.c",
                                        "port/vr/miniz/miniz.c", "port/tests/rompack_stubs.c",
                                        "port/src/gevr_romhack.c", "port/src/gevr_rommeasure.c"),
                                 defines=("GEVR_TEST_ROMPACK=1",))
    work.mkdir(parents=True, exist_ok=True)
    try:
        base, _ = rh.normalise_rom_order(Path(os.environ["GEVR_GE_ROM"]).read_bytes())
        (work / "ge.z64").write_bytes(base)
        name = Path(os.environ[env]).name
        shutil.copyfile(os.environ[env], work / name)
        r = subprocess.run([str(exe), name] + ([str(choice)] if choice is not None else []),
                           cwd=work, capture_output=True, text=True)
    finally:
        shutil.rmtree(exe.parent, ignore_errors=True)
    mods = work / "$S/texture-packs/mods"   # rompack_stubs.c's data folder
    if env == "GEVR_TOWER_PATCH":
        return r, mods / TOWER_PACK
    packs = sorted(mods.glob("rom-*")) if mods.is_dir() else []
    return r, packs[0] if len(packs) == 1 else mods / "(no single pack)"


def hack_kept(folder, pack):
    """an imported hack's run that played on as the hack: no "hack data: " line (whose first
    ends an imported hack's session, gevr_modpack.h), no restart, no stop record or notice, and
    the saved campaign still the pack: (ok, what went wrong)"""
    folder = Path(folder)
    read = lambda name: (folder / name).read_text(errors="replace") if (folder / name).is_file() else ""
    log, vr = read("gevr.log"), read("vr_debug.txt")
    mod = re.search(r'^CampaignMod=(.*)$', read("goldeneye-vr.ini"), re.M)
    wrong = [w for w, bad in (
        ("not run as an imported hack", "mods: community ROM hack run: " not in log),
        ("a hack data line: " + "; ".join(re.findall(r'hack data: .*', log)[:2]), "hack data: " in log),
        ("restarted (gevr.prev.log)", (folder / "gevr.prev.log").exists()),
        ("the run was stopped", "hack stop:" in vr or (folder / "gevr_hack_stopped.txt").exists()),
        ("a stopped-hack notice", "notice: a community ROM hack stopped" in vr),
        ("the campaign is %s" % (mod.group(1).strip() if mod else "none"),
         not mod or mod.group(1).strip() != Path(pack).name)) if bad]
    return not wrong, "; ".join(wrong)


def drive(build, rom, folder, secs, step, pack=None, stage="33", hack_fallback=False):
    """one hidden, silent copy on stage, step(log, cheat) called twice a second until it returns True.
    hack_fallback: retail data plays the fallbacks an imported hack's run gets (system.h
    GEVR_TEST_HACK_FALLBACK); without it GoldenEye stops where v0.6.4 did"""
    folder = Path(folder)
    cmd, env, flags = prepare(build, rom, folder, "%d quit\n" % int(secs * 1000))
    env["SDL_AUDIODRIVER"] = "dummy"
    if hack_fallback:
        env["GEVR_TEST_HACK_FALLBACK"] = "1"
    if pack:
        shutil.copytree(pack, folder / "texture-packs/mods" / pack.name)
        (folder / "goldeneye-vr.ini").write_text("[VR]\nFrameRate=60\nCampaign=0\nCampaignMod=%s\n" % pack.name)
    cmd += ["--no-launcher", "--boot-stage", stage]

    def cheat(text):
        tmp = folder / "gevr_cheat.txt.tmp"
        tmp.write_text(text + "\n")
        tmp.replace(folder / "gevr_cheat.txt")

    with open(folder / "out.txt", "wb") as out:
        game = subprocess.Popen(cmd, cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags)
        start, done = time.time(), False
        try:
            while game.poll() is None and time.time() - start < secs + 30:
                if not done and (folder / "gevr.log").exists() and not (folder / "gevr_cheat.txt").exists():
                    done = step((folder / "gevr.log").read_text(errors="replace"), cheat)
                time.sleep(0.5)
        finally:
            if game.poll() is None:
                game.kill()
            game.wait()
    return game.returncode, done, logs(folder)


def retail_guard(build, rom, folder):
    """retail Dam: a guard told to play id 1, then each of BAD_IDS, through its own list"""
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
        plan = ["chranim%sx1" % c, "chract%s" % c] + ["chranim%sx%d" % (c, i) for i in BAD_IDS] + \
               ["chract%s" % c, "where"]
        if state["n"] < len(plan):
            cheat(plan[state["n"]])
            state["n"] += 1
            return False
        return "cheathook: where:" in log

    code, done, log = drive(build, rom, folder, 75, step, hack_fallback=True)
    return code, done, log, state.get("chosen")


def tower_solo(build, rom, folder, pack):
    """Tower's stage 33 alone: the cutscene's list, traced"""
    state = {"seen": None}

    def step(log, cheat):
        if "cheathook: animtrace 1" not in log:
            cheat("animtrace invincible")
            return False
        if state["seen"] is None and re.search(r'animtrace: chr -?\d+ plays (19[1-9]|2\d\d)', log):
            state["seen"] = time.time()
        if state["seen"] and time.time() - state["seen"] > 15:
            cheat("where")
            return True
        return False

    return drive(build, rom, folder, 120, step, pack=pack)


def main():
    build, rom = find_build(), find_rom()
    need = [v for v in ("GEVR_GE_ROM", "GEVR_TOWER_PATCH") if not os.environ.get(v)]
    if not build or not rom or need:
        print("FAIL: needs a PC build, the ROM and GoldenEye Tower.zip (%s; tools/gevr_run_tests.py sets them)"
              % ", ".join(need or ["GEVR_PC_BUILD"]))
        return 1
    temp = Path(tempfile.mkdtemp(prefix="gevr-anim-table-play-"))
    failed = []

    def check(name, ok, detail=""):
        print(("PASS " if ok else "FAIL ") + name + (" (%s)" % detail if detail else ""), flush=True)
        if not ok:
            failed.append(name)

    # 1. the player's import
    (temp / "import").mkdir()
    r, pack = import_pack(temp / "import")
    check("1. the game's picker installs the Tower zip's xdelta as the reports' pack",
          r.returncode == 0 and (pack / "mod.json").is_file(), (r.stdout + r.stderr).strip()[-300:])

    # 2. retail: ids the table does not hold, from a guard's list
    code, done, log, chosen = retail_guard(build, rom, temp / "retail")
    check("2. a retail Dam guard is chosen and every step ran", bool(chosen) and done, "chr %s" % chosen)
    acts = re.findall(r'cheathook: chract %s: (\w+), animation (-?\d+)' % chosen, log)
    check("2. id 1 plays from the table", len(acts) >= 1 and acts[0] == ("anim", "1"), str(acts))
    skipped = {int(i) for c, i in SKIP_RX.findall(log) if c == chosen}
    check("2. a null row, the end marker, ids past the table and 65535 are each skipped and logged",
          skipped == set(BAD_IDS), "skipped %s" % sorted(skipped))
    check("2. the guard keeps the animation it had", len(acts) >= 2 and acts[1] == ("anim", "1"), str(acts))
    check("2. the game plays on and quits cleanly", code == 0 and "FATAL" not in log, "exit %s" % code)

    # 3. Tower's stage 33, one copy
    if (pack / "mod.json").is_file():
        code, done, log = tower_solo(build, rom, temp / "tower", pack)
        check("3. the pack plays", "rom: 210 guard and 3 aircraft animation records from the hack" in log
              and "mods: built %s's cartridge" % TOWER_PACK in log)
        m = re.search(r'hack note: the hack\'s animation tables hold (\d+) and (\d+) records, GoldenEye\'s (\d+) and (\d+); '
                      r'(\d+) and (\d+) added(.*)', log)
        check("3. all 210 guard animations get a slot, none dropped",
              m is not None and m.groups()[:6] == ("210", "3", "183", "3", "27", "0") and not m.group(7).strip()
              and "have no slot" not in log, m.group(0) if m else "no line")
        played = [(int(i), h == "held") for i, h in ANIM_RX.findall(log)]
        own = [p for p in played if p[0] >= 183]
        check("3. the cutscene plays its own animations past 190, each from the table",
              any(i >= 191 for i, _ in own) and all(h for _, h in own), str(own))
        check("3. nothing is skipped", not SKIP_RX.search(log), str(SKIP_RX.findall(log)))
        check("3. it plays on 15 s past them and quits cleanly", done and code == 0 and "FATAL" not in log,
              "exit %s" % code)
        check("3. it plays as the imported hack throughout: no hack data line, the run not ended, the campaign kept",
              *hack_kept(temp / "tower", pack))

        # 4. co-op: both play it; then the host leaves at the hack's first own animation
        for scenario in ("cutscene", "cutscenehostleave"):
            r = subprocess.run([sys.executable, str(ROOT / "tools/gevr_coop_playtest.py"), str(build),
                                "--rom", str(rom), "--rom-pack", str(pack), "--level", "33",
                                "--scenario", scenario, "--timeout", "480", "--work", str(temp / scenario)],
                               capture_output=True, text=True, errors="replace")
            tail = [l for l in r.stdout.splitlines() if re.search(r"^(PASS|FAIL) |NOT OK|checks passed", l)]
            check("4. co-op %s" % scenario, r.returncode == 0, "; ".join(tail[-12:]) or r.stderr[-400:])
    else:
        check("3. Tower's stage 33 played", False, "no pack")

    if failed:
        print("run folder kept: %s" % temp)
    else:
        shutil.rmtree(temp, ignore_errors=True)
    print("FAIL" if failed else "PASS: a script's animation ids the table lacks are skipped, and Tower's "
          "cutscene plays its own from the table, alone and in co-op")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
