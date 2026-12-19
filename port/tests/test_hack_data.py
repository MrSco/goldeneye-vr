"""A hack's broken data never stops the game, by the port's own converters and by the source.

Hacks now play on with the N64's fallback where their data names what the tables lack, and
log one line with the prefix "hack data: " (system.h sysLogHackData), which the player's
imported-hack notice keys on. test_hack_data_play.py plays the in-game sites; this covers
the rest and the class:

1. hack_data_native.c runs the port's sound-bank converter (preprocess/segaudio.c) on
   cartridge banks with an instrument past the bank's end, an ADPCM book of a bad order or
   predictor count, and an instrument count past the end, and the font converter
   (gevr_romswap.c) on a font segment shorter than its tables: each converts (under
   AddressSanitizer where the compiler has it) with one "hack data:" line, and a
   retail-shaped bank with none.
2. Class guard: every sysFatalError in the game and port sources is either named as the
   hack's by a "hack data:" line just before it (the data has no fallback: no stage without
   its geometry) or listed in FATALS with why it is not ROM data (the host, the heap, the
   port's own invariants). gfx_pc.cpp's texture import has none: every format and size draws.
3. Class guard: every line a hack's data can log (sysLogHackData, sysLogHackNote, or a
   literal "hack data: "/"hack note: ") is in SITES with its kind, reviewed. "data": the port
   stands something in or names the data before a fatal, and the first such line ends an
   imported hack's session (gevr_modpack.h). "note": the port does what the cartridge or the
   RDP does, and the hack plays on. A new site, or one that changes kind, fails until listed.
"""
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

from gevr_testcc import host_libc, sanitize

ROOT = Path(__file__).resolve().parents[2]

# (file, start of the message): why it stays fatal without a hack data line
FATALS = {
    ("port/fast3d/gfx_opengl.cpp", "Could not resolve glFramebufferTextureMultiviewOVR"): "the host's GPU driver",
    ("port/fast3d/gfx_opengl.cpp", "Vertex shader compilation failed"): "the port's own shaders",
    ("port/fast3d/gfx_opengl.cpp", "Fragment shader compilation failed"): "the port's own shaders",
    ("port/fast3d/gfx_opengl.cpp", "Could not load OpenGL"): "the host's GPU driver",
    ("port/fast3d/gfx_sdl2.cpp", "Could not init SDL"): "the host",
    ("port/fast3d/gfx_sdl2.cpp", ""): "the host's window (a message on the next line)",
    ("port/src/crash.c", "Crash!"): "the crash handler itself",
    ("port/src/gevr_audio.c", "out of memory for music bank"): "the heap",
    ("port/src/gevr_model.c", "gevrModelConvert: out of memory"): "the heap",
    ("port/src/gevr_romload.c", "Could not allocate the %u byte game heap"): "the heap",
    ("port/src/gevr_romswap.c", "gevrRomSwapFont: out of memory"): "the heap",
    ("port/src/gevr_romswap.c", "gevrRomSwapAnimationData: out of memory"): "the heap",
    ("port/src/main.c", "Could not alloc %u bytes for memp heap"): "the heap",
    ("src/audi.c", "audio output overflow"): "the port's mixer frame invariant",
    ("src/game/dyn.c", "dyn:"): "the display list budgets: the port's own heap invariants",
    ("src/game/gevr_arena.c", "arena:"): "the port's own arena campaigns, not ROM data",
    ("src/game/ob.c", "rom: no room to load"): "named when the file is the cause; a NULL buffer is the heap",
    ("src/memp.c", "memp:"): "bank and heap corruption",
    ("src/music.c", "music: cannot allocate"): "the heap",
    ("src/music.c", "music: invalid sequence"): "an invariant: every caller checks the track first (gevrMusicPlayableTrack)",
    ("src/music.c", "music: sequence %d outside its bank"): "an invariant: gevrMusicSequencePlayable checks it first",
    ("src/music.c", "music: could not allocate"): "the heap",
}

# (file, the call's first format literal, or its start): (kind, what the port does)
SITES = {
    ('src/audi.c', 'a sound reads %d bytes in one go'): ('note', "the cartridge's decoder reads on past its buffer; the host reads the ROM"),
    ('src/audi.c', 'a sound asks for %d bytes at ROM offset'): ('data', 'bytes outside the ROM: silence stands in'),
    ('src/game/bg.c', 'stage geometry %s has no valid header'): ('data', 'no geometry: just before a fatal'),
    ('src/game/bg.c', 'stage geometry %s is not one the port can read'): ('data', 'just before a fatal'),
    ('src/game/chraction.c', 'guard %d (setup object %d) stands at pad'): ('data', 'the guard is left out'),
    ('src/game/chraction.c', 'guard %d (setup object %d) has body'): ('data', 'a stand-in body'),
    ('src/game/chraction.c', 'guard %d (setup object %d) has head'): ('data', 'a stand-in head'),
    ('src/game/chrai.c', '%s %d jumped to AI list'): ('data', 'the cartridge reads address 0; the AI stops'),
    ('src/game/chrai.c', 'AI list %04x names AI list'): ('note', 'an audit at load: the list may never run (the jump is data)'),
    ('src/game/gevr_footsteps.c', 'global AI list %04x at %08x is not a list'): ('data', 'a list the port cannot read: a jump to it stops that AI'),
    ('src/game/initanitable.c', "the hack's animation tables hold %d and %d records, GoldenEye's %d and %d; %u and %u added, "): ('data', 'the rest have no slot'),
    ('src/game/initanitable.c', "the hack's animation tables hold %d and %d records, GoldenEye's %d and %d; %u and %u added"): ('note', 'every record has a slot'),
    ('src/game/initanitable.c', '%s %d asked for animation %d, which the table does not hold'): ('data', 'the cartridge reads past its table; skipped'),
    ('src/game/language.c', 'text 0x%X (bank %d, entry %d)'): ('data', 'an empty string stands in'),
    ('src/game/ob.c', 'file %s is %u compressed bytes'): ('data', 'just before a fatal'),
    ('src/game/ob.c', 'file %s does not decompress'): ('data', 'just before a fatal'),
    ('src/game/ob.c', 'stage collision file %s is not one'): ('data', 'just before a fatal'),
    ('src/game/ob.c', 'stage setup file %s is not one'): ('data', 'just before a fatal'),
    ('src/game/prop.c', 'setup object %d (type %d) is model %d'): ('data', 'the object is left out'),
    ('src/music.c', 'music bank has %u sequences'): ('data', 'the cartridge reads past the table; the sting stands in'),
    ('src/music.c', 'music sequence %d does not decompress'): ('data', 'silence stands in'),
    ('src/music.c', 'music track %d for stage %d (player %d), which the bank does not hold'): ('note', 'the cartridge plays the short death sting'),
    ('port/src/gevr_audio.c', 'music bank 0x%08X+%u is past the ROM'): ('data', 'just before a fatal'),
    ('port/src/gevr_romcampaign.c', '%s cast table is invalid'): ('data', "GoldenEye's stands in"),
    ('port/src/gevr_romcampaign.c', 'the image detail table at %08X'): ('data', "GoldenEye's stands in"),
    ('port/src/gevr_romcampaign.c', 'header at %08x names skeleton'): ('data', "GoldenEye's stands in"),
    ('port/src/gevr_romcampaign.c', 'character %u (%s) has no usable header'): ('data', "GoldenEye's stands in"),
    ('port/src/gevr_romcampaign.c', 'prop %u (%s) has no usable header'): ('data', "GoldenEye's stands in"),
    ('port/src/gevr_romcampaign.c', 'item %d (%s) has no usable header'): ('data', "GoldenEye's stands in"),
    ('port/src/gevr_romcampaign.c', 'the text bank switch is not at'): ('data', "GoldenEye's stands in"),
    ('port/src/gevr_romcampaign.c', 'text bank switch stages'): ('data', "GoldenEye's stands in"),
    ('port/src/gevr_romcampaign.c', 'head pool %d (%s) is not where'): ('data', "GoldenEye's stands in"),
    ('port/src/gevr_romcampaign.c', 'level table row %u is level %d, not'): ('data', "not a level id: GoldenEye's row stands in"),
    ('port/src/gevr_romcampaign.c', 'level table row %u is level %d where'): ('note', 'a stage finds its row by id, as on the cartridge'),
    ('port/src/gevr_romcampaign.c', 'setup name table row %u'): ('data', "GoldenEye's stands in"),
    ('port/src/gevr_romcampaign.c', 'fog record layout'): ('data', "GoldenEye's stands in"),
    ('port/src/gevr_romcampaign.c', 'fogless table has %u rows'): ('data', 'the rest left out'),
    ('port/src/gevr_romcampaign.c', 'fog table has %u rows'): ('data', 'the rest left out'),
    ('port/src/gevr_romcampaign.c', 'music table does not fit'): ('data', "GoldenEye's stands in"),
    ('port/src/gevr_romcampaign.c', '%s multiplayer characters are not at'): ('data', "GoldenEye's stands in"),
    ('port/src/gevr_romcampaign.c', 'memory string %u unreadable'): ('data', "GoldenEye's stands in"),
    ('port/src/gevr_romcampaign.c', 'the animation table at 0x%08X runs past'): ('data', 'the rest are not bound'),
    ('port/src/gevr_romcampaign.c', '%s data segment did not inflate'): ('data', "GoldenEye's stands in"),
    ('port/src/gevr_romcampaign.c', '%s expansion pieces did not fit'): ('data', "GoldenEye's stands in"),
    ('port/src/gevr_romcampaign.c', '%s tables did not bind'): ('data', "GoldenEye's stands in"),
    ('port/src/gevr_romswap.c', 'font segment is %u bytes'): ('data', 'the rest read as zeros'),
    ('port/src/gevr_romswap.c', 'font char %d pixel offset'): ('data', 'the character draws nothing'),
    ('port/src/mixer.c', "a sound's ADPCM book is %d bytes"): ('data', 'the RSP writes on past its table; the port keeps what fits'),
    ('port/src/preprocess/common.c', 'a sound bank has more than %d items'): ('data', 'just before a fatal'),
    ('port/src/preprocess/segaudio.c', 'a sound bank converts past its'): ('data', 'the rest is left out'),
    ('port/src/preprocess/segaudio.c', "a sound bank's %s at 0x%x runs past"): ('data', 'the item is left out'),
    ('port/src/preprocess/segaudio.c', "a sound bank's ADPCM book at 0x%x"): ('data', 'a zero book stands in'),
    ('port/src/preprocess/segaudio.c', 'a sound bank of %u bytes converts to'): ('data', 'just before a fatal'),
    ('port/fast3d/gfx_pc.cpp', 'texture format %s at %d bits in tile %d'): ('note', 'drawn as the RDP reads TMEM (angrylion fetch_texel)'),
    ('port/fast3d/gfx_pc.cpp', 'a display list loads %u vertices at %u'): ('data', 'the RSP writes on past its buffer; the rest are dropped'),
    ('port/fast3d/gfx_pc.cpp', 'a TLUT load of %u colours at TMEM %u'): ('data', 'the RDP wraps in TMEM; the palette keeps what fits'),
    ('port/fast3d/gfx_pc.cpp', 'hack data: %s'): ('data', "the test hook gevrMaybeHackDataTest's own lines"),
}


def build(folder):
    exe = folder / "hack_data_native.exe"
    cc = shutil.which("gcc") or "gcc"
    args = [cc, "-O1", "-g", "-fms-extensions", "-Wno-builtin-declaration-mismatch", *host_libc(),
            *sanitize("-fsanitize=address,undefined", "-fno-sanitize-recover=all", cc=cc)]
    args += ["-D" + v for v in ("GEVR=1", "PLATFORM_64BIT=1", "_LANGUAGE_C=1", "VERSION=2", "VERSION_US=1", "LANG_US=1")]
    args += ["-I" + str(ROOT / v) for v in (".", "port/include", "include", "include/PR", "src", "src/game", "port/src")]
    args += [str(ROOT / "port/tests/hack_data_native.c"), str(ROOT / "port/src/preprocess/segaudio.c"),
             str(ROOT / "port/src/preprocess/common.c"), str(ROOT / "port/src/gevr_romswap.c"), "-o", str(exe)]
    subprocess.run(args, check=True, cwd=ROOT)
    return exe


def fatal_sites():
    """every sysFatalError call: (file, line, message, named by a hack data line just before)"""
    sites = []
    for base in ("src", "port/src", "port/fast3d"):
        for path in sorted((ROOT / base).rglob("*")):
            if path.suffix not in (".c", ".cpp") or path.name == "system.c":
                continue
            rel = path.relative_to(ROOT).as_posix()
            lines = path.read_text(encoding="utf-8", errors="replace").splitlines()
            for i, line in enumerate(lines):
                m = re.search(r'\bsysFatalError\(\s*("((?:[^"\\]|\\.)*)")?', line)
                if not m or re.match(r'\s*(void|extern|#define)\b', line) or "sysFatalError(const" in line:
                    continue
                named = False
                for l in reversed(lines[max(0, i - 6):i]):   # the hack data line of this fatal, not an earlier one's
                    if "sysFatalError(" in l:
                        break
                    if "sysLogHackData(" in l:
                        named = True
                        break
                sites.append((rel, i + 1, m.group(2) or "", named))
    return sites


def log_sites():
    """every hack line call: (file, line, kind, its first format literal)"""
    sites = []
    for base in ("src", "port/src", "port/fast3d", "port/vr", "port/pc"):
        for path in sorted((ROOT / base).rglob("*")):
            if path.suffix not in (".c", ".cpp", ".h"):
                continue
            rel = path.relative_to(ROOT).as_posix()
            for i, line in enumerate(path.read_text(encoding="utf-8", errors="replace").splitlines()):
                if re.match(r'\s*#\s*define', line):
                    continue
                m = re.search(r'\b(sysLogHackData|sysLogHackNote)\(\s*("((?:[^"\\]|\\.)*)")?', line)
                if m:
                    sites.append((rel, i + 1, "data" if m.group(1) == "sysLogHackData" else "note", m.group(3)))
                    continue
                m = re.search(r'\bsysLogPrintf\([^,]*,\s*"(hack (data|note): (?:[^"\\]|\\.)*)"', line)
                if m:
                    sites.append((rel, i + 1, m.group(2), m.group(1)))
    return sites


def main():
    failed = []

    def check(name, ok, detail=""):
        print(("PASS " if ok else "FAIL ") + name + (" (%s)" % detail if detail else ""), flush=True)
        if not ok:
            failed.append(name)

    folder = Path(tempfile.mkdtemp(prefix="gevr-hack-data-"))
    exe = build(folder)
    r = subprocess.run([str(exe)], capture_output=True, text=True)
    checks = re.findall(r"^check (\S+) (ok|FAIL) (.*)$", r.stdout, re.M)
    for name, state, detail in checks:
        check("1. " + name, state == "ok", detail)
    check("1. the converters ran every case without a fatal or a sanitizer stop",
          r.returncode == 0 and len(checks) == 6 and "fatal" not in r.stdout,
          "exit %d, %d checks%s" % (r.returncode, len(checks), ("; " + r.stderr.strip()[-300:]) if r.returncode else ""))
    for line in re.findall(r"^log hack (.*)$", r.stdout, re.M):
        print("   hack data: " + line)

    sites = fatal_sites()
    unlisted, used = [], set()
    for rel, line, msg, named in sites:
        key = next((k for k in FATALS if k[0] == rel and msg.startswith(k[1])), None)
        if key is not None:
            used.add(key)
        elif not named:
            unlisted.append("%s:%d %r" % (rel, line, msg))
    check("2. every fatal is named as the hack's or listed as not ROM data", not unlisted, "; ".join(unlisted))
    stale = sorted("%s %r" % k for k in FATALS if k not in used)
    check("2. every listed fatal is still in the source", not stale, "; ".join(stale))
    named = [s for s in sites if s[3] and not any(k[0] == s[0] and s[2].startswith(k[1]) for k in FATALS)]
    check("2. the sites with no fallback are named as the hack's", len(named) >= 8,
          "%d named: %s" % (len(named), ", ".join("%s:%d" % s[:2] for s in named)))
    gfx = (ROOT / "port/fast3d/gfx_pc.cpp").read_text(encoding="utf-8", errors="replace")
    check("2. gfx_pc.cpp has no fatal error", "sysFatalError(" not in gfx)

    unlisted, wrong, used = [], [], set()
    for rel, line, kind, fmt in log_sites():
        # the longest listed start: two calls may share a beginning (initanitable.c's tables)
        keys = [k for k in SITES if k[0] == rel and fmt is not None and fmt.startswith(k[1])]
        key = max(keys, key=lambda k: len(k[1])) if keys else None
        if key is None:
            unlisted.append("%s:%d %s %r" % (rel, line, kind, fmt))
            continue
        used.add(key)
        if SITES[key][0] != kind:
            wrong.append("%s:%d is %s, listed %s" % (rel, line, kind, SITES[key][0]))
    check("3. every hack line is listed with its kind", not unlisted, "; ".join(unlisted))
    check("3. each logs the kind it is listed as", not wrong, "; ".join(wrong))
    stale = sorted("%s %r" % k for k in SITES if k not in used)
    check("3. every listed site is still in the source", not stale, "; ".join(stale))
    notes = sorted(k[1] for k, v in SITES.items() if v[0] == "note")
    print("   notes (play on): " + "; ".join(notes))

    if failed:
        print("build folder kept: %s" % folder)
    else:
        shutil.rmtree(folder, ignore_errors=True)
    print("FAIL" if failed else "PASS: broken hack data converts with one line each, and every fatal is accounted for")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
