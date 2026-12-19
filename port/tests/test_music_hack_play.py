# gevr_run_tests: hosts on the game's port
"""A ROM hack's music row with no X track, played in the game (report a82c5c5d, #90).

A player's hack, Store by jan84 (one level in Dam's slot), ended with "FATAL: music:
invalid sequence -1": its music table, which the binder copies over GoldenEye's
(gevr_romcampaign.c installLevelTables), gives Dam an X track of 0xFFFF, and the ending's
music slot (its list 0413: music_xtrack_play(0, 255, 255)) played musicGetXTrackForStage's
-1. The cartridge's players play the short death sting for a sequence outside the music
bank; the port now does too, and says so in one "hack note:" line (system.h): what the
cartridge does is no "hack data:", so an imported hack's run plays on (gevr_modpack.h ends
one at its first "hack data:" line).

S. Store itself (GEVR_STORE_PATCH, the zip as n64vault serves it) through the game's
   picker, its Dam played alone to its own ending: the test hook "objdone" counts the
   objectives done, its background list 1004 turns the camera and sends Bond to 0413.
   The -1 is one "hack note:" line, the ending plays and the mission ends to the front end
   (0.6.4 stopped there with the fatal error), all as the imported hack: no "hack data:"
   line, the run not ended, the campaign still Store.
The class, kept as a guard: GoldenEye's own cartridge with Dam's X track set to 0xFFFF in
its data segment (inflated, edited, deflated back in place), a "rom" pack made by
tools/gevr_romhack.py from a BPS patch. The test hook "tune0" runs a level script's
AI_MusicPlaySlot(0, 30, 60), whose slot counting (reset_all_music_slots) starts the stage's
X track as Dam's own scripts do at its end.
1. The pack binds the hack's music table: Dam's row has no X track.
2. The X track's -1 is one "hack note:" line naming track -1 and stage 33, the sting
   plays, and the game plays on 10 s as the imported hack and quits cleanly.
3. Retail Dam, the same hook: its X track plays, and no "hack" line of either kind.
4. Out-of-range music slots from a script (tune7) are one "music:" line each (the
   cartridge wrote past its four; a retail script could ask, so it says no "hack") and
   change nothing.
Windows hidden and silent.
"""
import os
import re
import shutil
import struct
import sys
import tempfile
import time
import zlib
from pathlib import Path

from test_split_playtest import find_build, find_rom
from test_anim_table_play import drive, hack_kept, import_pack

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import gevr_romhack as rh  # noqa: E402

MUSIC_AT = 0x8004EB10   # music_0D2720.c music_setup_entries: {stage, main, bg, xtrack} s16 rows
DAM = 33
PACK = "music-no-xtrack"


def hack_rom(base):
    """GoldenEye with Dam's X track 0xFFFF in its music table, the data segment deflated back in place"""
    data = bytearray(rh.inflate_data_segment(base))
    at = MUSIC_AT - rh.DATA_VRAM
    for row in range(64):
        stage = struct.unpack_from(">h", data, at + 8 * row)[0]
        assert stage != 0, "no Dam row in GoldenEye's music table"
        if stage == DAM:
            struct.pack_into(">h", data, at + 8 * row + 6, -1)
            break
    codec = zlib.compressobj(9, zlib.DEFLATED, -15)
    packed = codec.compress(bytes(data)) + codec.flush()
    room = rh.DATA_END - rh.DATA_ROM - 2
    assert len(packed) <= room, "the edited data segment does not fit back (%d > %d)" % (len(packed), room)
    rom = bytearray(base)
    rom[rh.DATA_ROM + 2:rh.DATA_END] = packed + bytes(room - len(packed))
    return bytes(rom)


def make_pack(base, work):
    files, rep = rh.build_pack(base, rh.make_bps(base, hack_rom(base)), "patch.bps",
                               {"id": PACK, "title": "No X track", "by": "test", "version": "1.0"})
    pack = work / PACK
    for path, body in files.items():
        (pack / path).parent.mkdir(parents=True, exist_ok=True)
        (pack / path).write_bytes(body)
    return pack, rep


def play(build, rom, folder, pack=None):
    """Dam alone: once playing, a music slot from out of range, then slot 0, then 10 s"""
    state = {"n": 0, "at": None}
    plan = ["invincible", "tune7", "tune0"]

    def step(log, cheat):
        # drive calls this only once the game has taken the last cheat file
        if state["n"] < len(plan):
            cheat(plan[state["n"]])
            state["n"] += 1
            return False
        if state["at"] is None and "cheathook: tune 0" in log:
            state["at"] = time.time()
        if state["at"] and time.time() - state["at"] > 10:
            cheat("where")
            return True
        return False

    return drive(build, rom, folder, 75, step, pack=pack, stage=str(DAM))


def store_ending(build, rom, folder, pack):
    """Store's Dam alone: its objectives counted done, its own ending, back to the front end"""
    state = {"n": 0, "at": None}
    plan = ["invincible", "objdone"]

    def step(log, cheat):
        if state["n"] < len(plan):
            cheat(plan[state["n"]])
            state["n"] += 1
            return False
        return "stage: switching to 90" in log

    return drive(build, rom, folder, 90, step, pack=pack, stage=str(DAM))


def game_log(folder):
    """the game's own log alone (drive's text adds its output, which repeats each line)"""
    path = Path(folder) / "gevr.log"
    return path.read_text(errors="replace") if path.exists() else ""


def main():
    build, rom = find_build(), find_rom()
    if not build or not rom or not os.environ.get("GEVR_GE_ROM"):
        print("FAIL: needs a PC build and the ROM (GEVR_PC_BUILD, GEVR_GE_ROM; tools/gevr_run_tests.py sets them)")
        return 1
    temp = Path(tempfile.mkdtemp(prefix="gevr-music-hack-play-"))
    failed = []

    def check(name, ok, detail=""):
        print(("PASS " if ok else "FAIL ") + name + (" (%s)" % detail if detail else ""), flush=True)
        if not ok:
            failed.append(name)

    # S. Store, as its players get it
    if not os.environ.get("GEVR_STORE_PATCH"):
        check("S. Store's zip (GEVR_STORE_PATCH; tools/gevr_run_tests.py sets it)", False)
    else:
        r, store = import_pack(temp / "import", "GEVR_STORE_PATCH")
        check("S. the picker installs Store", r.returncode == 0 and (store / "mod.json").is_file(),
              (r.stdout + r.stderr).strip()[-300:])
        code, done, log = store_ending(build, rom, temp / "store", store)
        own = game_log(temp / "store")
        lines = re.findall(r"hack (?:data|note): .*", own)
        check("S. Store's objectives done, its ending plays (the ending camera)",
              "cheathook: objectives count as complete" in own and re.search(r"intro-mode: \d+ -> 7 ", own))
        check("S. its X track's -1 is one note naming track -1 and stage 33, and there are no others",
              len(lines) == 1 and lines[0].startswith("hack note: music track -1 for stage 33"), "; ".join(lines))
        check("S. the mission ends to the front end and the game quits cleanly",
              done and "stage: switching to 90" in own and code == 0 and "FATAL" not in log, "exit %s" % code)
        check("S. it plays as the imported hack throughout: no hack data line, the run not ended, the campaign kept",
              *hack_kept(temp / "store", store))

    base, _ = rh.normalise_rom_order(Path(os.environ["GEVR_GE_ROM"]).read_bytes())
    pack, rep = make_pack(base, temp)
    check("0. the edited cartridge makes a pack", (pack / "mod.json").is_file(), rep.get("tier", ""))

    # 1.-2. the hack: Dam's X track is -1
    code, done, log = play(build, rom, temp / "hack", pack)
    check("1. the pack plays, its music table bound",
          "mods: built %s's cartridge" % PACK in log and "music and target times from the hack" in log)
    own = game_log(temp / "hack")
    lines = re.findall(r"hack (?:data|note): .*", own)
    check("2. the X track's -1 is one note naming track -1 and stage 33, and there are no others",
          len(lines) == 1 and lines[0].startswith("hack note: music track -1 for stage 33"), "; ".join(lines))
    check("2. the game plays on 10 s after it and quits cleanly", done and code == 0 and "FATAL" not in log,
          "exit %s" % code)
    check("2. it plays as the imported hack throughout", *hack_kept(temp / "hack", pack))
    slot = re.findall(r"music: slot \d+ .*", own)
    check("4. a script's music slot 7 is one line", len(slot) == 1 and slot[0].startswith("music: slot 7 "),
          "; ".join(slot))

    # 3. retail Dam: the same hook plays its X track
    code, done, log = play(build, rom, temp / "retail")
    own = game_log(temp / "retail")
    lines = re.findall(r"hack (?:data|note): .*", own)
    check("3. retail Dam's X track plays: no hack line of either kind", not lines, "; ".join(lines))
    check("3. its script's slot 7 is one music line, which says no hack",
          len(re.findall(r"music: slot 7 ", own)) == 1)
    check("3. it plays on and quits cleanly", done and code == 0 and "FATAL" not in log, "exit %s" % code)

    if failed:
        print("run folder kept: %s" % temp)
    else:
        shutil.rmtree(temp, ignore_errors=True)
    print("FAIL" if failed else "PASS: a hack's music row with no X track plays the sting, as the cartridge does")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
