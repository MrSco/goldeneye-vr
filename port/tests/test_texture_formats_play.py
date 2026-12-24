"""Texture formats and RDP loads GoldenEye never makes, drawn in the game (RickrollEye).

A player's hack ("RickRollEye 64" 2.0) stopped with "Fatal error: Bad size for RGBA texture
in tile 0: 00" on its first boot screen: its display list draws with a tile it never
declared, whose descriptor is all zeros (RGBA at 4 bits). A declared RGBA 4/8-bit or IA 32-bit tile was always redrawn by
gfx_dp_set_tile's rule (GoldenEye submits those), so only an undeclared tile reached the
fatal. gfx_pc.cpp now draws every format and size as the RDP reads TMEM for it (after
angrylion-rdp-plus fetch_texel and fetch_texel_entlut) and says so in one "hack note:" line
each: the RDP's own reading is no "hack data:" (system.h), so an imported hack's run plays
on (gevr_modpack.h ends one at its first "hack data:" line). The TLUT and vertex loads
past the end are clamped, which the hardware does not do: those stay "hack data:".

R. The hack itself, as its players get it (GEVR_RICKROLL_PATCH, the zip from n64vault.com;
   the game's picker takes its first patch, RickRollEye_64_2.0.xdelta): booted with no
   stage, its front end draws the undeclared tile, which is one note, and runs on through
   its screens; then its Dam plays (a sound of 550 bytes, past the DMA buffer, reads
   straight from the ROM: a note). Each line is a known note, said once, and both runs
   play as the imported hack: no "hack data:" line, the run not ended, the campaign kept.

Then retail Dam, one hidden, silent copy, with an imported hack's fallbacks
(GEVR_TEST_HACK_FALLBACK: GoldenEye and the built-in campaigns stop at these as v0.6.4 did,
test_hack_reports.py f). The test hook "texfmt<fmt>x<bits>[t]" draws a 16x16
rectangle for 10 frames with its own texture in that format (t: the TLUT on), loaded and
drawn by gDPLoadTextureBlock and gSPTextureRectangle through the frame's display list;
"rdppast" loads a TLUT past the palette half of TMEM and 200 vertices into the 128-vertex
buffer, and draws a rectangle with tile 6, which nothing declared.

1. Each odd format/size/TLUT is one note naming it; GoldenEye's own (RGBA16, I8, and the
   RGBA 4/8-bit and IA 32-bit tiles set_tile redraws) none.
2. The TLUT and vertex loads are one "hack data:" line each, the undeclared tile one note.
3. The game plays on and quits cleanly.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from test_boot_straight import prepare
from test_split_playtest import find_build, find_rom
from test_anim_table_play import drive, hack_kept, import_pack

FORMATS = ("RGBA", "YUV", "CI", "IA", "I", "5", "6", "7")
ODD = [(2, 16, True), (2, 32, False), (4, 16, False), (4, 32, False), (1, 16, False), (5, 8, False), (7, 16, False)]
OWN = [(0, 16, False), (4, 8, False), (0, 4, False), (0, 8, False), (0, 4, True), (0, 8, True), (3, 32, False)]
LINE_RX = re.compile(r'hack note: texture format (\w+) at (\d+) bits in tile (\d+) \(TLUT (on|off)\)')
UNSET = "hack note: texture format RGBA at 4 bits in tile 0 (TLUT off), which GoldenEye never draws; " \
        "drawn as the RDP reads it, as I4"
SOUND_RX = re.compile(r'hack note: a sound reads \d+ bytes in one go at ROM offset \d+, past the \d+-byte DMA buffer')


def boot_front(build, rom, folder, pack, secs):
    """the pack's cartridge booted as a player starts it (no stage), secs of its front end, then quit"""
    folder = Path(folder)
    cmd, env, flags = prepare(build, rom, folder, "%d quit\n" % int(secs * 1000))
    env["SDL_AUDIODRIVER"] = "dummy"
    shutil.copytree(pack, folder / "texture-packs/mods" / pack.name)
    (folder / "goldeneye-vr.ini").write_text("[VR]\nFrameRate=60\nCampaign=0\nCampaignMod=%s\n" % pack.name)
    with open(folder / "out.txt", "wb") as out:
        try:
            code = subprocess.run(cmd + ["--no-launcher"], cwd=folder, env=env, stdout=out,
                                  stderr=subprocess.STDOUT, creationflags=flags, timeout=secs + 60).returncode
        except subprocess.TimeoutExpired:
            code = "timeout"
    return code, (folder / "gevr.log").read_text(errors="replace")


def rickroll(build, rom, temp, check):
    if not os.environ.get("GEVR_RICKROLL_PATCH"):
        check("R. RickRollEye 64's zip (GEVR_RICKROLL_PATCH; tools/gevr_run_tests.py sets it)", False)
        return
    r, pack = import_pack(temp / "import", "GEVR_RICKROLL_PATCH", 0)
    check("R. the picker installs RickRollEye 64 2.0", r.returncode == 0 and (pack / "mod.json").is_file(),
          (r.stdout + r.stderr).strip()[-300:])
    if not (pack / "mod.json").is_file():
        return
    # the game's own log alone (gevr.log): the "once" counts
    code, log = boot_front(build, rom, temp / "rick-boot", pack, 40)
    lines = re.findall(r"hack (?:data|note): .*", log)
    menus = re.findall(r"menu-pump: after menu=(-?\d+)", log)
    check("R. its first screen's undeclared tile is one note, drawn as I4, and there are no others",
          lines == [UNSET], "; ".join(lines[:4]))
    check("R. its front end runs on through its screens (menus 0 to 4)",
          all(str(m) in menus for m in range(5)), "menus %s" % sorted(set(menus), key=int))
    check("R. it quits cleanly", code == 0 and "FATAL" not in log, "exit %s" % code)
    check("R. its front end plays as the imported hack: no hack data line, the run not ended, the campaign kept",
          *hack_kept(temp / "rick-boot", pack))

    code, done, _ = drive(build, rom, temp / "rick-dam", 30, lambda log, cheat: False, pack=pack)
    log = (temp / "rick-dam" / "gevr.log").read_text(errors="replace")
    lines = re.findall(r"hack (?:data|note): .*", log)
    known = [l for l in lines if l == UNSET or SOUND_RX.match(l)]
    check("R. its Dam plays; each line is a known note (its tile, its long sound), said once",
          known == lines and len(set(lines)) == len(lines) and "stage: loading: first frame waited" in log,
          "; ".join(lines[:4]))
    check("R. Dam plays on and quits cleanly", code == 0 and "FATAL" not in log, "exit %s" % code)
    check("R. its Dam plays as the imported hack", *hack_kept(temp / "rick-dam", pack))


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom:
        print("FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM; tools/gevr_run_tests.py sets them)")
        return 1
    temp = Path(tempfile.mkdtemp(prefix="gevr-texture-formats-play-"))
    failed = []

    def check(name, ok, detail=""):
        print(("PASS " if ok else "FAIL ") + name + (" (%s)" % detail if detail else ""), flush=True)
        if not ok:
            failed.append(name)

    rickroll(build, rom, temp, check)

    plan = ["invincible"] + ["texfmt%dx%d%s" % (f, b, "t" if t else "") for f, b, t in OWN + ODD] + ["rdppast"]
    state = {"n": 0, "at": None}

    def step(log, cheat):
        # drive calls this only once the game has taken the last cheat file
        if state["n"] < len(plan):
            cheat(plan[state["n"]])
            state["n"] += 1
            return False
        if state["at"] is None and "cheathook: rdppast" in log:
            state["at"] = time.time()
        if state["at"] and time.time() - state["at"] > 5:
            cheat("where")
            return True
        return False

    code, done, _ = drive(build, rom, temp / "dam", 90, step, hack_fallback=True)   # plain GoldenEye stops (v0.6.4)
    log = (temp / "dam" / "gevr.log").read_text(errors="replace")
    queued = len(re.findall(r'cheathook: texfmt \d+ at \d+ bits', log))
    check("0. every rectangle was queued", queued == len(OWN + ODD), "%d of %d" % (queued, len(OWN + ODD)))
    lines = [m for m in LINE_RX.finditer(log)]
    unset = [m for m in lines if m.group(3) == "6"]
    said = [(m.group(1), int(m.group(2)), m.group(4) == "on") for m in lines if m.group(3) != "6"]
    want = [(FORMATS[f], b, t) for f, b, t in ODD]
    check("1. each odd format, size and TLUT is one line naming it",
          sorted(said) == sorted(want), "said %s" % sorted(said))
    check("1. GoldenEye's own formats are no line", not any((FORMATS[f], b, t) in said for f, b, t in OWN))
    tlut = re.findall(r'hack data: a TLUT load of 256 colours at TMEM 384 runs past the palette', log)
    vtx = re.findall(r'hack data: a display list loads 200 vertices at 0; the vertex buffer holds 128', log)
    check("2. the TLUT load past the palette is one line", len(tlut) == 1, str(len(tlut)))
    check("2. the vertex load past the buffer is one line", len(vtx) == 1, str(len(vtx)))
    check("2. the undeclared tile is one line: RGBA at 4 bits, drawn as I4",
          len(unset) == 1 and unset[0].group(1) == "RGBA" and unset[0].group(2) == "4"
          and unset[0].group(4) == "off" and "as I4" in log[unset[0].start():log.find("\n", unset[0].start())],
          "; ".join(m.group(0) for m in unset))
    others = [l for l in re.findall(r'hack (?:data|note): .*', log)
              if not LINE_RX.search(l) and "TLUT load" not in l and "vertices at" not in l]
    check("2. no other hack line of either kind", not others, "; ".join(others[:3]))
    check("3. the game plays on and quits cleanly", done and code == 0 and "FATAL" not in log, "exit %s" % code)

    if failed:
        print("run folder kept: %s" % temp)
    else:
        shutil.rmtree(temp, ignore_errors=True)
    print("FAIL" if failed else "PASS: texture formats and RDP loads GoldenEye never makes are drawn as the RDP "
          "reads them, one line each")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
