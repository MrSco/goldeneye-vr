# gevr_run_tests: timeout 1800
"""Every stage of every built-in campaign, played in the game: no fatal, no crash, no hack data.

GoldenEye and the built-in campaigns stop where v0.6.4 did (system.h sysFatalUnlessHack,
owner 2026-12-19): a bad texture format, a vertex or TLUT load past its buffer, a sound
bank, a music track, a guard's body or head, a prop model, an AI list or an animation past
its table. Some of those were unchecked reads in v0.6.4 that played on; a built-in campaign
whose shipped data tripped one would now die. This sweep proves none does.

Each run is one hidden, silent copy of the game on one campaign and art set, booted on Dam
(--boot-stage 33), driven by the cheat hooks (bondview2.c): "stages" logs the campaign's own
solo stages (its mission folder, then Cuba) and the Deathmatch list's maps, those its
cartridge has the setup for (every map list offers them, net_core.c netStageEligible) and
those it lacks; "stage<N>" loads
each solo stage at 00 Agent, its guards spawning, animating and running their AI lists, its
music bank and textures and props loaded and drawn, and plays it PLAY seconds ("chrs" logs
the guards); then "practice<N>" starts Practice (three bots) on the first map and "stage<N>"
takes it through every other, the bots fighting PLAY seconds on each, then asks it for each
map the campaign lacks, which Practice must refuse ("not offered"). A copy that dies (a
fatal or a crash) is started again on the next stage (Practice on the next map), so one bad
stage hides no other.

Runs: GoldenEye (0), Goldfinger 64 (1), TND64 (2), Mirror (3) and Mario Characters (4) on
the N64 art; GoldenEye on Bean (the XBLA files, GEVR_BEAN_FILES), on GE-X (gex-6a.z64 as
data/gex.z64, GEVR_GEX_ROM) and on Bean with the Community Edition (CommunityEditionUpdaterV6.zip,
GEVR_CE_PATCH, applied to the XBLA files as the Mods page applies it: hdpglue.c's overlay).

Fails on: a "FATAL" line (sysFatalError, sysFatalUnlessHack, the crash handler), a copy that
exits before its sweep ends, a "hack data:" line, a stage that does not load
(or loads another), a solo stage with no guard (other than Cuba, the credits), the art set
not in use. A "hack note:" line (the cartridge's own way, which plays on: Mario Characters'
level table and animation count) is listed, not failed. Also fails on: a campaign offering a
map its cartridge has no setup for, or hiding one it has (LACKS: the hacks' own file tables;
v0.6.4 offered them and crashed), Practice taking a map the campaign lacks, a start with no
floor tile under it, and GoldenEye or Mario Characters leaving out a start pad (their pads all
stand on a floor: those campaigns play exactly as before), or a door not reset. A hack's map
whose start pads or doors have no floor under them (its leftover multiplayer setup on a level
it rebuilt) is listed.
GEVR_TEST_HACK_FALLBACK is never set: these are the shipped campaigns' own rules.
GEVR_SWEEP_RUNS (names, comma separated) plays only those runs: a check's own proof.
Windows hidden and silent; nothing goes online (127.0.0.1, GEVR_TEST_LOOPBACK).
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import time
import zipfile
from pathlib import Path

from gevr_testcc import link_dir, unlink_dir
from test_boot_straight import prepare
from test_oddjob_hats_play import bean_files
from test_split_playtest import find_build, find_rom

ROOT = Path(__file__).resolve().parents[2]
BOOT = 33          # Dam: every campaign has a stage in its slot
PLAY = 6.0         # seconds on each stage once it has drawn its first frame
LOAD_WAIT = 90.0   # a stage that has not loaded by then is a failure
CUBA = 54
INI = ('[VR]\nFrameRate=60\nCampaign={campaign}\nMpScenario=0\nMpBotCount=3\nMpBotDifficulty=1\n'
       'MpLength=0\nXblaVisualsMode={bean}\nBeanCommunityEdition={ce}\nGexGuns={gex}\n')
# name: campaign, its ROM (env, the file name the game loads), art set
RUNS = {
    "GoldenEye": (0, None, None, "n64"),
    "Goldfinger 64": (1, "GEVR_GF64_ROM", "goldfinger64.z64", "n64"),
    "TND64": (2, "GEVR_TND64_ROM", "tnd64.z64", "n64"),
    "Mirror": (3, "GEVR_MIRROR_ROM", "mirror.z64", "n64"),
    "Mario Characters": (4, "GEVR_MARIO_ROM", "mario.z64", "n64"),
    "GoldenEye Bean": (0, None, None, "bean"),
    "GoldenEye GE-X": (0, None, None, "gex"),
    "GoldenEye Bean CE": (0, None, None, "ce"),
}
PARALLEL = 4
BAD_RX = re.compile(r'FATAL[: ].*|hack data: .*|Crash!.*')
# the cartridge's own way, played on (system.h): listed, not a failure
NOTE_RX = re.compile(r'hack note: .*')
FRAME = "stage: loading: first frame waited"
# The Deathmatch maps a campaign's cartridge has no setup file for, which no list offers
# (net_match.c netStagePlayable), as the game reads its file table (2026-12-19). Goldfinger 64:
# no multiplayer setup for Statue, Archives, Bunker II, Stack or Basement. TND64: none for
# Statue, Bunker II or Facility; Caverns' a row with no bytes; no mission setup for Control,
# Jungle (a row with no bytes) or Aztec. None is on the hack's own multiplayer menu (front.c
# multi_stage_setups in each cartridge). v0.6.4 offered them in Practice: most crashed, and
# Goldfinger 64's Stack and Basement played on whatever setup memory held.
LACKS = {"Goldfinger 64": [22, 24, 27, 45, 46], "TND64": [22, 23, 27, 28, 34, 37, 39]}
# a start with no floor tile under its start pads (bondview_r.c gevrFloorStartPads)
FLOORLESS_RX = re.compile(r'spawn: (\d+) start pad\(s\) have no floor tile under them: (.*)')
# doors on no floor tile, not reset and taken out of their links (prop.c gevrUnlinkUnresetDoors)
UNRESET_RX = re.compile(r'setup: (\d+) door\(s\) on no floor tile')
ASSETS = Path(os.environ.get("GEVR_TEST_ASSETS") or Path.home() / "OneDrive" / "GoldenEyeVR")


def stage_part(log, kind, stage):
    """the log from the stage's own cheat hook line on"""
    at = max(log.rfind("cheathook: stage %d (" % stage), log.rfind("cheathook: practice on %d:" % stage))
    return log[at:] if at >= 0 else ""


def null_starts(part):
    """the starts on no floor tile in a stage's log: bondview_r.c's spawn probe, start_stan NULL"""
    return [m for m in re.findall(r'start_stan=(\S+)', part) if m.strip("0x") in ("", "(nil)") or m == "(nil)"]


def asset(var, name):
    path = os.environ.get(var) or str(ASSETS / name)
    return Path(path) if Path(path).is_file() else None


def ce_overlay(xbla, work):
    """The Community Edition overlay of the XBLA files, as gevr_bean_ce.c applyUpdate makes it:
    files.diff out of the updater's zip, hdpglue.c's hdpApplyOverlay into files/, the levels'
    _hits left out, the "applied" marker last. The folder that holds it (ce/), or a reason."""
    zpath = asset("GEVR_CE_PATCH", "CommunityEditionUpdaterV6.zip")
    if not zpath:
        return None, "no CommunityEditionUpdaterV6.zip (GEVR_CE_PATCH)"
    hdp = ROOT / "port/external/hdiffpatch"
    exe = work / "ce_apply.exe"
    srcs = ["hdpglue.c", "file_for_patch.c", "libHDiffPatch/HPatch/patch.c",
            "libHDiffPatch/HDiff/private_diff/limit_mem_diff/adler_roll.c"] + \
           ["dirDiffPatch/dir_patch/%s.c" % n for n in ("dir_patch", "dir_patch_tools", "new_dir_output",
                                                         "new_stream", "ref_stream", "res_handle_limit")]
    main = work / "ce_apply.c"
    main.write_text('#include "hdpglue.h"\n#include <stdio.h>\nint main(int c, char **v) { int n; if (c != 4) return 2;\n'
                    '    n = hdpApplyOverlay(v[1], v[2], v[3]); printf("%d\\n", n); return n > 0 ? 0 : 1; }\n')
    # CMakeLists.txt SRC_HDP's flags
    r = subprocess.run([shutil.which("gcc") or "gcc", "-O2", "-w", "-D_GNU_SOURCE", "-D_FILE_OFFSET_BITS=64",
                        "-D_IS_USED_MULTITHREAD=0", "-D_IS_NEED_WINDOW_DIFF=0", "-I" + str(hdp), str(main)] +
                       [str(hdp / s) for s in srcs] +
                       [str(ROOT / "port/external/lzma" / s) for s in ("LzmaDec.c", "Lzma2Dec.c")] +
                       ["-o", str(exe)], capture_output=True, text=True)
    if r.returncode:
        return None, "the overlay tool did not build: " + r.stderr[-300:]
    ce = work / "ce"
    (ce / "files.new").mkdir(parents=True)
    with zipfile.ZipFile(zpath) as z:
        entry = [n for n in z.namelist() if n.endswith("CEUpdate/files.diff")]
        if not entry:
            return None, "the zip has no CEUpdate/files.diff"
        (ce / "files.diff").write_bytes(z.read(entry[0]))
    r = subprocess.run([str(exe), str(xbla).replace("\\", "/") + "/", str(ce / "files.diff"),
                        str(ce / "files.new").replace("\\", "/") + "/"], capture_output=True, text=True)
    (ce / "files.diff").unlink()
    if r.returncode:
        return None, "the update does not fit the XBLA files (step %s)" % r.stdout.strip()
    for hit in sorted((ce / "files.new").rglob("*_hits"), key=lambda p: -len(p.parts)):
        shutil.rmtree(hit) if hit.is_dir() else hit.unlink()
    (ce / "files.new").rename(ce / "files")
    (ce / "applied").write_text("%d\n" % zpath.stat().st_size)
    return ce, "%s files" % r.stdout.strip()


class Sweep:
    """one campaign and art set: its copies of the game, one after another, until every stage is played"""

    def __init__(self, name, build, rom, root, extras):
        self.name, self.build, self.rom = name, build, rom
        self.campaign, self.romvar, self.romfile, self.art = RUNS[name]
        self.root, self.extras = root / re.sub(r'\W+', '-', name), extras
        self.results = {}       # ("solo"|"mp", stage) -> (ok, detail)
        self.lists = None       # (solo, mp, the maps the cartridge lacks)
        self.problems = []      # outside any stage
        self.notes = {}         # "hack note:" lines, the cartridge's own way (system.h): listed
        self.floorless = {}     # ("solo"|"mp", stage) -> its start pads with no floor tile
        self.copies = 0
        self.links = []
        self.secs = 0.0

    def folder(self, n):
        folder = self.root / ("copy%d" % n)
        cmd, env, flags = prepare(self.build, self.rom, folder, "7200000 quit\n")
        env["SDL_AUDIODRIVER"] = "dummy"
        env.pop("GEVR_TEST_HACK_FALLBACK", None)
        env["GEVR_TEST_NO_PRESS_START"] = "1"
        art = self.art
        (folder / "goldeneye-vr.ini").write_text(INI.format(
            campaign=self.campaign, bean=int(art in ("bean", "ce")), ce=int(art == "ce"), gex=int(art == "gex")))
        if self.romfile:
            shutil.copy2(os.environ.get(self.romvar) or ASSETS / self.romfile, folder / "data" / self.romfile)
        if art == "gex":
            shutil.copy2(self.extras["gex"], folder / "data" / "gex.z64")
        if art in ("bean", "ce"):
            pack = folder / "texture-packs" / "ge007-bean"
            pack.mkdir(parents=True)
            link_dir(self.extras["bean"], pack / "files")
            self.links.append(pack / "files")
            if art == "ce":
                link_dir(self.extras["ce"], pack / "ce")
                self.links.append(pack / "ce")
        return folder, cmd + ["--no-launcher", "--boot-stage", str(BOOT)], env, flags

    def run(self):
        start = time.time()
        try:
            self._run()
        finally:
            for link in self.links:   # the junction only, never the files behind it
                unlink_dir(link)
            self.secs = time.time() - start

    def todo(self):
        if self.lists is None:
            return None
        return [("solo", s) for s in self.lists[0] if ("solo", s) not in self.results] + \
               [("mp", s) for s in self.lists[1] if ("mp", s) not in self.results] + \
               [("lacks", s) for s in self.lists[2] if ("lacks", s) not in self.results]

    def _run(self):
        while self.copies < 40:
            left = self.todo()
            if left == []:
                return
            self.copies += 1
            self.copy(self.copies)
            if self.lists is None:
                self.problems.append("copy %d never listed the stages" % self.copies)
                return
        self.problems.append("gave up after %d copies" % self.copies)

    def fail(self, key, log, bad, code=None):
        self.results[key] = (False, "; ".join(dict.fromkeys(bad))[:400] if bad else "the copy exited (%s) on it" % code)

    def copy(self, n):
        folder, cmd, env, flags = self.folder(n)
        log_path = folder / "gevr.log"

        def read():
            for _ in range(20):
                try:
                    return log_path.read_text(errors="replace") if log_path.exists() else ""
                except PermissionError:
                    time.sleep(0.1)
            return ""

        def cheat(text):
            tmp = folder / "gevr_cheat.txt.tmp"
            tmp.write_text(text + "\n")
            tmp.replace(folder / "gevr_cheat.txt")

        def taken():
            return not (folder / "gevr_cheat.txt").exists()

        current = None            # (kind, stage, frames before, sent at, loaded at)
        # "solo" stages first, then Practice ("mp"): from one solo stage to its first map
        practice = False
        out = open(folder / "out.txt", "wb")
        game = subprocess.Popen(cmd, cwd=folder, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=flags)
        started, mark = time.time(), 0
        try:
            while game.poll() is None:
                time.sleep(0.5)
                log = read()
                bad = BAD_RX.findall(log)
                if bad and current:
                    self.fail(current[:2], log, bad)
                    current = None
                if bad:
                    break   # the copy stops (a fatal) or its stage failed: the next copy goes on
                frames = log.count(FRAME)
                if self.lists is None or mark == 0:
                    if frames < 1:
                        if time.time() - started > LOAD_WAIT:
                            self.problems.append("copy %d: the boot stage never drew" % n)
                            break
                        continue
                    if mark == 0 and taken():
                        cheat("invincible stages")
                        mark = 1
                    m = re.search(r'cheathook: stages: solo([\d ]*)\n', log)
                    p = re.search(r'cheathook: stages: mp([\d ]*)\n', log)
                    q = re.search(r'cheathook: stages: mp-lacks([\d ]*)\n', log)
                    if m and p and q and self.lists is None:
                        self.lists = (list(dict.fromkeys(int(x) for x in m.group(1).split())),
                                      list(dict.fromkeys(int(x) for x in p.group(1).split())),
                                      list(dict.fromkeys(int(x) for x in q.group(1).split())))
                    if self.lists is None:
                        continue
                if current is None:
                    left = self.todo()
                    if not left:
                        break
                    if not taken():
                        continue
                    kind, stage = left[0]
                    if kind == "solo" and practice:
                        break   # a new copy plays solo again
                    if kind == "lacks" and not practice:
                        # Practice on its first map, to ask it for the maps the campaign lacks
                        kind, stage = "mp", self.lists[1][0]
                        self.results.pop(("mp", stage), None)
                    # Practice starts on the map itself: one that fails at once is that map's
                    cheat(("practice%d" if kind == "mp" and not practice else "stage%d") % stage)
                    practice = practice or kind == "mp"
                    current = (kind, stage, frames, time.time(), None)
                    continue
                kind, stage, before, sent, loaded = current
                if kind == "lacks":
                    # a map the campaign lacks: Practice must not take it (net_core.c netPracticeLoadStage)
                    if "cheathook: stage %d (practice): not offered" % stage in log:
                        self.results[(kind, stage)] = (True, "not offered")
                        current = None
                    elif "cheathook: stage %d (practice): loading" % stage in log:
                        self.results[(kind, stage)] = (False, "Practice took it")
                        current = None
                        break
                    elif time.time() - sent > LOAD_WAIT:
                        self.results[(kind, stage)] = (False, "no answer in %.0f s" % LOAD_WAIT)
                        current = None
                        break
                    continue
                if loaded is None:
                    if frames > before:
                        current = (kind, stage, before, sent, time.time())
                        cheat("invincible chrs" if kind == "solo" else "chrs")
                    elif "cheathook: stage %d (practice): not offered" % stage in log or \
                            "cheathook: practice on %d: could not start" % stage in log:
                        self.results[(kind, stage)] = (False, "refused")
                        current = None
                    elif time.time() - sent > LOAD_WAIT:
                        self.results[(kind, stage)] = (False, "did not load in %.0f s" % LOAD_WAIT)
                        current = None
                        break
                    continue
                if time.time() - loaded < PLAY or not taken():
                    continue
                part = stage_part(log, kind, stage)
                guards = len(set(re.findall(r'cheathook: chrs: chr (\d+) body', part)))
                switched = "stage: switching to %d\n" % stage in part
                floor = FLOORLESS_RX.search(part)
                if floor:
                    self.floorless[(kind, stage)] = "%s start pad(s), %s" % floor.groups()
                doors = UNRESET_RX.search(part)
                if doors:
                    what = self.floorless.get((kind, stage))
                    self.floorless[(kind, stage)] = (what + "; " if what else "") + \
                        "%s door(s), out of their links" % doors.group(1)
                nulls = null_starts(part)
                ok = switched and (guards > 0 or kind == "mp" or stage == CUBA) and not nulls
                self.results[(kind, stage)] = (ok, "%d chrs" % guards if ok else
                                               "%d start(s) on no floor tile" % len(nulls) if nulls else
                                               "no guard" if switched else "another stage loaded")
                current = None
        finally:
            if game.poll() is None:
                game.kill()
            game.wait()
            out.close()
        log = read()
        for note in NOTE_RX.findall(log):
            self.notes.setdefault(note, n)
        bad = BAD_RX.findall(log)
        if current and current[:2] not in self.results:
            self.fail(current[:2], log, bad, game.returncode)
        elif bad and not any(not ok and b[:60] in d for ok, d in self.results.values() for b in bad):
            self.problems.append("copy %d: %s" % (n, "; ".join(dict.fromkeys(bad))[:400]))
        # the art set's own files drawn: Bean's release, the CE overlay before it, GE-X's ROM
        art_ok = {"n64": "gevr bean: texture-packs/ge007-bean/" not in log and "gex: GoldenEye X ROM loaded" not in log,
                  "bean": "gevr bean: texture-packs/ge007-bean/files/" in log,
                  "ce": "gevr bean: texture-packs/ge007-bean/ce/files/" in log,
                  "gex": "gex: GoldenEye X ROM loaded" in log}[self.art]
        if not art_ok:
            self.problems.append("copy %d: the %s art set was not in use" % (n, self.art))
        want = "rom: loaded data/%s " % (self.romfile or "ge.z64")
        if want not in log:
            self.problems.append("copy %d: campaign %d's ROM not loaded (no \"%s\")" % (n, self.campaign, want.strip()))


def main():
    build, rom = find_build(), find_rom()
    need = []
    if not build or not rom:
        need.append("a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM)")
    wanted = [n.strip() for n in os.environ.get("GEVR_SWEEP_RUNS", "").split(",") if n.strip()] or list(RUNS)
    for name in wanted:
        _, var, file, art = RUNS[name]
        if var and not asset(var, file):
            need.append("%s (%s)" % (file, var))
    extras = {}
    temp = Path(tempfile.mkdtemp(prefix="gevr-campaign-sweep-"))
    if any(RUNS[n][3] in ("bean", "ce") for n in wanted):
        extras["bean"] = bean_files()
        if not extras["bean"]:
            need.append("Bean's files (GEVR_BEAN_FILES, or the main checkout's build/xbla-files)")
    if any(RUNS[n][3] == "gex" for n in wanted):
        extras["gex"] = asset("GEVR_GEX_ROM", "gex-6a.z64")
        if not extras["gex"]:
            need.append("gex-6a.z64 (GEVR_GEX_ROM)")
    if any(RUNS[n][3] == "ce" for n in wanted) and extras.get("bean"):
        extras["ce"], note = ce_overlay(extras["bean"], temp)
        print("Community Edition overlay: %s" % note, flush=True)
        if not extras["ce"]:
            need.append("the Community Edition overlay: " + note)
    if need:
        print("FAIL: needs " + "; ".join(need))
        return 1

    start = time.time()
    sweeps = [Sweep(n, build, rom, temp, extras) for n in wanted]
    queue = list(sweeps)
    lock = threading.Lock()

    def worker():
        while True:
            with lock:
                if not queue:
                    return
                s = queue.pop(0)
            s.run()

    threads = [threading.Thread(target=worker) for _ in range(min(PARALLEL, len(sweeps)))]
    for t in threads:
        t.start()
    for t in threads:
        t.join()

    failed = []

    def check(label, ok, detail=""):
        print(("PASS " if ok else "FAIL ") + label + (" (%s)" % detail if detail else ""), flush=True)
        if not ok:
            failed.append(label)

    for s in sweeps:
        if s.lists is None:
            check("%s: the stages were listed" % s.name, False, "; ".join(s.problems))
            continue
        bad = 0
        lacks = LACKS.get(s.name, []) if s.art == "n64" else []
        if sorted(s.lists[2]) != sorted(lacks):
            bad += 1
            check("%s: the maps offered are those its cartridge has the setup for" % s.name, False,
                  "lacks %s, want %s" % (sorted(s.lists[2]), sorted(lacks)))
        for kind, stages in (("solo", s.lists[0]), ("mp", s.lists[1]), ("lacks", s.lists[2])):
            row = []
            for st in stages:
                ok, detail = s.results.get((kind, st), (False, "not played"))
                row.append("%d%s" % (st, "" if ok else "!"))
                if not ok:
                    bad += 1
                    check("%s: %s %s %d" % (s.name, kind, "map" if kind != "solo" else "stage", st), False, detail)
            print("     %s %s: %s" % (s.name, {"lacks": "not offered (Practice refused)"}.get(kind, kind),
                                     " ".join(row) or "none"), flush=True)
        for (kind, st), what in sorted(s.floorless.items()):
            print("     %s %s %d: no floor tile under %s" % (s.name, kind, st, what), flush=True)
        if s.floorless and s.campaign in (0, 4):
            bad += 1
            check("%s: every start pad and door stands on a floor, as before" % s.name, False,
                  ", ".join("%s %d" % k for k in sorted(s.floorless)))
        for note in s.notes:
            print("     %s: %s" % (s.name, note), flush=True)
        check("%s: %d solo stages and %d maps, no fatal, crash or hack line (%d copies, %.0f s)"
              % (s.name, len(s.lists[0]), len(s.lists[1]), s.copies, s.secs), not bad and not s.problems,
              "; ".join(s.problems))
    print("run time %.0f s" % (time.time() - start))
    if failed:
        print("run folder kept: %s" % temp)
    else:
        shutil.rmtree(temp, ignore_errors=True)
    print("FAIL" if failed else "PASS: every built-in campaign's stages and maps play on every art set with no "
          "fatal, crash or hack data")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
