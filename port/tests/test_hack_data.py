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

    if failed:
        print("build folder kept: %s" % folder)
    else:
        shutil.rmtree(folder, ignore_errors=True)
    print("FAIL" if failed else "PASS: broken hack data converts with one line each, and every fatal is accounted for")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
